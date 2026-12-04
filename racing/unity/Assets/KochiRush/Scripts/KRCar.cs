// Kochi Rush (Unity prototype) - arcade car: ray-cast suspension on four wheels plus arcade
// handling applied to the rigidbody's velocity (grip, yaw-rate steering, drift, boost).
// Same algorithm and the same tuning numbers as the Godot and Unreal versions.
using System;
using System.Collections.Generic;
using UnityEngine;

namespace KochiRush
{
    [RequireComponent(typeof(Rigidbody))]
    public class KRCar : MonoBehaviour
    {
        public event Action<KRCar, Collider, float> Hit;
        public event Action<KRCar, float> Crashed;
        public event Action<KRCar, float> Landed;

        public KRCarSpec Spec;
        public KRTuning T;
        public string Role = "player";
        public Rigidbody Rb;

        // inputs
        public float Throttle, Brake, Steer;
        public bool Handbrake, BoostInput;
        public bool ControlsEnabled = true;

        // state
        public float Boost = 0.35f;
        public bool Boosting, Drifting, Grounded, Disabled, SirenOn;
        public float DriftDir, DriftTime, SlipDeg, AirTime, FwdSpeed, SpeedMult = 1f, Damage;

        class Wheel { public Transform Pivot, Mesh; public Vector3 Pos; public float R, Comp, Spin; public bool Steer, Contact; }
        readonly List<Wheel> _wheels = new List<Wheel>();
        readonly List<GameObject> _flames = new List<GameObject>();
        readonly List<ParticleSystem> _smoke = new List<ParticleSystem>();
        Material _tail, _sirenR, _sirenB;
        Color _tailEmit, _sirenREmit, _sirenBEmit;
        Vector3 _prevVel;
        float _t, _visSteer;
        bool _pendingTeleport;
        Vector3 _tpPos;
        Quaternion _tpRot;

        public float Kmh => Mathf.Abs(FwdSpeed) * 3.6f;

        public void Setup(KRCarSpec spec, KRTuning tuning, Color paint, string role)
        {
            Spec = spec;
            T = tuning;
            Role = role;
            Rb = GetComponent<Rigidbody>();
            Rb.mass = spec.mass;
            Rb.interpolation = RigidbodyInterpolation.Interpolate;
            Rb.collisionDetectionMode = CollisionDetectionMode.ContinuousDynamic;
            Rb.SetDamping(0f, 0.6f);
            gameObject.layer = KRWorld.LayerCars;

            var paintMat = new Material(KRWorld.Mats["paint"]);
            paintMat.SetColor("_BaseColor", paint);
            _tail = new Material(KRWorld.Mats["taillight"]);
            _tailEmit = KRWorld.C(Find("taillight").emit);
            var ov = new Dictionary<string, Material> { { "paint", paintMat }, { "taillight", _tail } };
            if (role == "police")
            {
                _sirenR = new Material(KRWorld.Mats["siren_red"]);
                _sirenB = new Material(KRWorld.Mats["siren_blue"]);
                _sirenREmit = KRWorld.C(Find("siren_red").emit);
                _sirenBEmit = KRWorld.C(Find("siren_blue").emit);
                ov["siren_red"] = _sirenR;
                ov["siren_blue"] = _sirenB;
            }
            KRWorld.MakeRenderer("Body", spec.parts, transform, ov);

            var col = new GameObject("Collider");
            col.layer = KRWorld.LayerCars;
            col.transform.SetParent(transform, false);
            col.transform.localPosition = KRWorld.V(spec.collider.p);
            var bc = col.AddComponent<BoxCollider>();
            bc.size = new Vector3(spec.collider.s[0], spec.collider.s[1], spec.collider.s[2]);
            bc.sharedMaterial = KRCompat.PhysMat(0.15f, 0.05f);
            Rb.centerOfMass = new Vector3(0f, 0.45f, 0f);

            var wm = KRWorld.WheelMesh();
            var wmats = KRWorld.WheelMaterials();
            foreach (var w in spec.wheels)
            {
                var pivot = new GameObject("Wheel").transform;
                pivot.SetParent(transform, false);
                pivot.localPosition = KRWorld.V(w.p);
                var mgo = new GameObject("Mesh");
                mgo.transform.SetParent(pivot, false);
                mgo.transform.localScale = new Vector3(w.w, w.r, w.r);
                mgo.AddComponent<MeshFilter>().sharedMesh = wm;
                mgo.AddComponent<MeshRenderer>().sharedMaterials = wmats;
                _wheels.Add(new Wheel { Pivot = pivot, Mesh = mgo.transform, Pos = KRWorld.V(w.p), R = w.r, Steer = w.steer });
            }
            MakeEffects();
        }

        static KRMaterial Find(string id)
        {
            foreach (var m in KRWorld.Data.materials) if (m.id == id) return m;
            return null;
        }

        void MakeEffects()
        {
            var flameMat = KRWorld.NewMaterial(new Color(0.4f, 0.7f, 1f), 0.5f, 0f, new Color(0.35f, 0.6f, 1f), 6f, false);
            float rearZ = -(Spec.collider.p[2] + Spec.collider.s[2] * 0.5f);   // Unity +z is forward
            foreach (float s in new[] { -0.45f, 0.45f })
            {
                var f = GameObject.CreatePrimitive(PrimitiveType.Capsule);
                DestroyImmediate(f.GetComponent<Collider>());
                f.transform.SetParent(transform, false);
                f.transform.localPosition = new Vector3(s, 0.36f, rearZ - 0.4f);
                f.transform.localRotation = Quaternion.Euler(90f, 0f, 0f);
                f.transform.localScale = new Vector3(0.18f, 0.4f, 0.18f);
                var r = f.GetComponent<MeshRenderer>();
                r.sharedMaterial = flameMat;
                r.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
                f.SetActive(false);
                _flames.Add(f);
            }
            var smokeMat = KRSmoke.Material();
            foreach (var w in _wheels)
            {
                if (w.Steer) continue;
                _smoke.Add(KRSmoke.Create(transform, w.Pos + new Vector3(0f, -w.R * 0.6f, 0f), smokeMat));
            }
        }

        public void Teleport(Vector3 pos, Quaternion rot)
        {
            _pendingTeleport = true;
            _tpPos = pos;
            _tpRot = rot;
            Drifting = false;
            AirTime = 0f;
        }

        public void AddBoost(float a) => Boost = Mathf.Clamp01(Boost + a);

        void FixedUpdate()
        {
            if (Rb == null || T == null) return;
            if (_pendingTeleport)
            {
                _pendingTeleport = false;
                Rb.position = _tpPos;
                Rb.rotation = _tpRot;
                transform.SetPositionAndRotation(_tpPos, _tpRot);
                Rb.SetVel(Vector3.zero);
                Rb.angularVelocity = Vector3.zero;
                _prevVel = Vector3.zero;
                return;
            }
            float dt = Time.fixedDeltaTime;
            var up = transform.up;
            var fwd = transform.forward;
            var right = transform.right;
            var lv = Rb.Vel();
            var av = Rb.angularVelocity;

            var dv = lv - _prevVel;
            dv.y = 0f;
            if (dv.magnitude > 9f) Crashed?.Invoke(this, dv.magnitude);

            // --- suspension ---
            float rest = T.suspensionRest;
            float mscale = Rb.mass / T.mass;
            float k = T.springK * mscale, c = T.damperC * mscale;
            int contacts = 0;
            var nsum = Vector3.zero;
            foreach (var w in _wheels)
            {
                var origin = transform.TransformPoint(w.Pos + new Vector3(0f, rest, 0f));
                float length = rest + w.R;
                if (Physics.Raycast(origin, -up, out var hit, length, KRWorld.MaskWorld, QueryTriggerInteraction.Ignore))
                {
                    float comp = length - hit.distance;
                    var pv = Rb.GetPointVelocity(hit.point);
                    float compVel = -Vector3.Dot(pv, up);
                    float force = Mathf.Clamp(k * comp + c * compVel, 0f, Rb.mass * 9.81f * 3f);
                    Rb.AddForceAtPosition(up * force, hit.point);
                    w.Comp = comp;
                    w.Contact = true;
                    contacts++;
                    nsum += hit.normal;
                }
                else
                {
                    w.Comp = 0f;
                    w.Contact = false;
                }
            }
            bool wasGrounded = Grounded;
            Grounded = contacts >= 2;

            // --- handling ---
            var gn = contacts > 0 ? (nsum / contacts).normalized : Vector3.up;
            var f2 = (fwd - gn * Vector3.Dot(fwd, gn)).normalized;
            var r2 = (right - gn * Vector3.Dot(right, gn)).normalized;
            float vf = Vector3.Dot(lv, f2), vr = Vector3.Dot(lv, r2);
            FwdSpeed = vf;
            float hspeed = new Vector2(vf, vr).magnitude;
            SlipDeg = hspeed > 4f ? Mathf.Atan2(vr, Mathf.Abs(vf)) * Mathf.Rad2Deg : 0f;

            bool on = ControlsEnabled && !Disabled;
            float thr = on ? Throttle : 0f, brk = on ? Brake : 0f, st = on ? Steer : 0f;
            bool hb = Handbrake || !on;

            Boosting = on && BoostInput && Boost > 0.01f && thr > 0.1f;
            if (Boosting) Boost = Mathf.Max(0f, Boost - T.boostDrain * dt);
            float top = (Boosting ? T.boostMaxSpeed : T.maxSpeed) * SpeedMult;

            UpdateDrift(dt, st, vf);

            if (Grounded)
            {
                float acc = 0f;
                if (thr > 0f && vf > -1f)
                {
                    float t = Mathf.Clamp01(vf / top);
                    acc += thr * (T.accel + (Boosting ? T.boostAccel : 0f)) * (1f - t * t);
                }
                else if (thr > 0f) acc += thr * T.brake;
                if (vf > top) acc -= (vf - top) * 0.8f;
                if (brk > 0f)
                {
                    if (vf > 0.5f) acc -= brk * T.brake;
                    else acc -= brk * 9f * (1f - Mathf.Clamp01(-vf / T.reverseSpeed));
                }
                if (thr == 0f && brk == 0f) acc -= Mathf.Sign(vf) * Mathf.Min(Mathf.Abs(vf) / dt, T.coastDecel);
                if (hb) acc -= Mathf.Sign(vf) * Mathf.Min(Mathf.Abs(vf) / dt, 5f);

                float g = T.grip;
                if (Drifting) g = T.driftGrip * (Handbrake ? 1f : 1.8f);
                else if (hb) g *= 0.35f;
                float kill = Mathf.Clamp01(g * dt);
                float dvr = -vr * kill;
                float dvf = acc * dt;
                if (Drifting) dvf += Mathf.Abs(dvr) * 0.55f * Mathf.Sign(vf);
                lv += f2 * dvf + r2 * dvr;
                lv -= lv * (T.dragQuad * lv.magnitude * dt);
                Rb.AddForce(-gn * T.downforce * vf * vf * mscale);

                // steering by yaw rate (Unity: positive yaw = turn right)
                float speedAbs = Mathf.Abs(vf);
                float yawMax = Mathf.Min(T.yawRateLow, T.latAccel / Mathf.Max(speedAbs, 1f));
                float low = Mathf.Clamp01(speedAbs / 5f);
                float dir = vf >= -0.5f ? 1f : -1f;
                float target = st * yawMax * low * dir;
                if (Drifting)
                {
                    target = st * T.driftYawRate * 0.8f + DriftDir * 0.55f;
                    float over = Mathf.Clamp01((Mathf.Abs(SlipDeg) - 38f) / 25f);
                    target += Mathf.Sign(vr) * over * 2.6f;   // turn towards the slide so it never becomes a spin
                }
                float cur = Vector3.Dot(av, gn);
                av += gn * (target - cur) * Mathf.Clamp01(T.yawResponse * dt);
                if (!wasGrounded && AirTime > 0f)
                {
                    Landed?.Invoke(this, AirTime);
                    AirTime = 0f;
                }
            }
            else
            {
                AirTime += dt;
                Rb.AddForce(Vector3.down * T.airGravity, ForceMode.Acceleration);
                var tilt = Vector3.Cross(up, Vector3.up);
                av += tilt * 2.5f * dt;
                var yawPart = up * Vector3.Dot(av, up);
                av = yawPart + (av - yawPart) * (1f - 1.5f * dt);
            }
            Rb.SetVel(lv);
            Rb.angularVelocity = av;
            _prevVel = lv;
        }

        void UpdateDrift(float dt, float st, float vf)
        {
            if (!Grounded) return;
            if (!Drifting)
            {
                bool byBrake = Handbrake && Mathf.Abs(st) > 0.25f && vf > 12f;
                bool bySlip = Mathf.Abs(SlipDeg) > 22f && vf > 15f;
                if (byBrake || bySlip)
                {
                    Drifting = true;
                    DriftTime = 0f;
                    DriftDir = Mathf.Abs(st) > 0.1f ? Mathf.Sign(st) : -Mathf.Sign(SlipDeg);
                }
            }
            else
            {
                DriftTime += dt;
                if (DriftTime > 0.35f && !Handbrake && (Mathf.Abs(SlipDeg) < 9f || vf < 7f)) Drifting = false;
                else if (vf < 4f) Drifting = false;
            }
        }

        void Update()
        {
            if (T == null) return;
            float delta = Time.deltaTime;
            _t += delta;
            float want = Steer * 30f * (1f - Mathf.Clamp(Mathf.Abs(FwdSpeed) / 80f, 0f, 0.6f));
            _visSteer = Mathf.Lerp(_visSteer, want, 1f - Mathf.Exp(-12f * delta));
            float rest = T.suspensionRest;
            foreach (var w in _wheels)
            {
                float y = w.Contact ? w.Pos.y + w.Comp : w.Pos.y - rest * 0.3f;
                var lp = w.Pivot.localPosition;
                lp.y = Mathf.Lerp(lp.y, y, 1f - Mathf.Exp(-25f * delta));
                w.Pivot.localPosition = lp;
                w.Spin += FwdSpeed * delta / w.R * Mathf.Rad2Deg;
                w.Pivot.localRotation = Quaternion.Euler(0f, w.Steer ? _visSteer : 0f, 0f);
                w.Mesh.localRotation = Quaternion.Euler(w.Spin, 0f, 0f);
            }
            bool braking = (Brake > 0.1f && FwdSpeed > 1f) || Handbrake;
            KRWorld.SetEmission(_tail, _tailEmit, braking ? 5f : 1.4f);
            foreach (var f in _flames)
            {
                f.SetActive(Boosting);
                if (Boosting) f.transform.localScale = new Vector3(0.18f, 0.4f, 0.18f) * (0.8f + 0.4f * Mathf.Sin(_t * 60f));
            }
            bool smokeOn = Grounded && Mathf.Abs(FwdSpeed) > 5f && (Drifting || Handbrake);
            foreach (var p in _smoke)
            {
                var em = p.emission;
                em.enabled = smokeOn;
            }
            if (_sirenR != null)
            {
                bool phase = ((int)(_t * 6f)) % 2 == 0;
                KRWorld.SetEmission(_sirenR, _sirenREmit, SirenOn ? (phase ? 9f : 0.3f) : 0f);
                KRWorld.SetEmission(_sirenB, _sirenBEmit, SirenOn ? (phase ? 0.3f : 9f) : 0f);
            }
        }

        void OnCollisionEnter(Collision c)
        {
            Hit?.Invoke(this, c.collider, c.relativeVelocity.magnitude);
        }
    }

    /// <summary>Tyre smoke particle systems, built in code.</summary>
    public static class KRSmoke
    {
        static Material _mat;

        public static Material Material()
        {
            if (_mat != null) return _mat;
            var sh = Shader.Find("Universal Render Pipeline/Particles/Unlit");
            if (sh == null) sh = Shader.Find("Particles/Standard Unlit");
            var saved = Resources.Load<Material>("KR_Smoke");
            _mat = saved != null ? new Material(saved) : new Material(sh);
            var tex = new Texture2D(64, 64, TextureFormat.RGBA32, false);
            for (int y = 0; y < 64; y++)
                for (int x = 0; x < 64; x++)
                {
                    float d = new Vector2(x - 31.5f, y - 31.5f).magnitude / 32f;
                    tex.SetPixel(x, y, new Color(1f, 1f, 1f, Mathf.Clamp01(1f - d) * Mathf.Clamp01(1f - d)));
                }
            tex.Apply();
            _mat.SetTexture("_BaseMap", tex);
            _mat.SetTexture("_MainTex", tex);
            _mat.SetFloat("_Surface", 1f);     // transparent
            _mat.SetFloat("_Blend", 0f);       // alpha blend
            _mat.SetFloat("_ZWrite", 0f);
            _mat.SetFloat("_SrcBlend", (float)UnityEngine.Rendering.BlendMode.SrcAlpha);
            _mat.SetFloat("_DstBlend", (float)UnityEngine.Rendering.BlendMode.OneMinusSrcAlpha);
            _mat.EnableKeyword("_SURFACE_TYPE_TRANSPARENT");
            _mat.renderQueue = (int)UnityEngine.Rendering.RenderQueue.Transparent;
            return _mat;
        }

        public static ParticleSystem Create(Transform parent, Vector3 localPos, Material mat)
        {
            var go = new GameObject("Smoke");
            go.transform.SetParent(parent, false);
            go.transform.localPosition = localPos;
            var ps = go.AddComponent<ParticleSystem>();
            ps.Stop(true, ParticleSystemStopBehavior.StopEmittingAndClear);
            var main = ps.main;
            main.duration = 1f;
            main.loop = true;
            main.startLifetime = 1.4f;
            main.startSpeed = new ParticleSystem.MinMaxCurve(0.6f, 1.6f);
            main.startSize = new ParticleSystem.MinMaxCurve(1.0f, 2.4f);
            main.startColor = new Color(0.85f, 0.85f, 0.85f, 0.45f);
            main.simulationSpace = ParticleSystemSimulationSpace.World;
            main.gravityModifier = -0.04f;
            main.maxParticles = 60;
            var em = ps.emission;
            em.rateOverTime = 30f;
            em.enabled = false;
            var shape = ps.shape;
            shape.shapeType = ParticleSystemShapeType.Sphere;
            shape.radius = 0.2f;
            var col = ps.colorOverLifetime;
            col.enabled = true;
            var grad = new Gradient();
            grad.SetKeys(new[] { new GradientColorKey(Color.white, 0f), new GradientColorKey(Color.white, 1f) },
                         new[] { new GradientAlphaKey(0.45f, 0f), new GradientAlphaKey(0f, 1f) });
            col.color = grad;
            var r = go.GetComponent<ParticleSystemRenderer>();
            r.sharedMaterial = mat;
            r.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
            ps.Play();
            return ps;
        }
    }
}
