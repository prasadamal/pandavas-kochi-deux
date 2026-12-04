// Kochi Rush (Unity prototype) - civilian traffic: rigidbodies steered along lane loops by
// setting their velocity; a hard hit turns one into a free physics wreck that respawns later.
using System;
using System.Collections.Generic;
using UnityEngine;

namespace KochiRush
{
    public class KRTrafficCar
    {
        public Rigidbody Rb;
        public BoxCollider Col;
        public Vector3[] Pts;
        public int I;
        public float Speed, V, Respawn, Blocked, Len, R, Spin;
        public bool Wrecked;
        public List<Transform> Wheels = new List<Transform>();
    }

    /// <summary>Tag on traffic bodies so collisions can find their record.</summary>
    public class KRTrafficTag : MonoBehaviour { public KRTrafficCar Car; }

    public class KRTraffic : MonoBehaviour
    {
        public event Action<Rigidbody, KRCar, float> Takedown;
        public readonly List<KRTrafficCar> Cars = new List<KRTrafficCar>();
        public KRCar Player;
        public Camera Cam;
        readonly List<Color> _paints = new List<Color>();

        public void Setup(KRData d)
        {
            for (int k = 0; k < d.paints.traffic.Length; k += 3)
                _paints.Add(new Color(d.paints.traffic[k], d.paints.traffic[k + 1], d.paints.traffic[k + 2]));
            var specs = new Dictionary<string, KRCarSpec>();
            foreach (var c in d.cars) specs[c.id] = c;
            var rng = new System.Random(7);
            foreach (var path in d.paths)
            {
                if (path.kind != "traffic") continue;
                var pts = KRWorld.Points(path.pts);
                float length = 0f;
                for (int k = 0; k < pts.Length; k++) length += Vector3.Distance(pts[k], pts[(k + 1) % pts.Length]);
                bool ring = path.name.StartsWith("ring");
                int count = (int)(length / (ring ? 95f : 120f));
                for (int n = 0; n < count; n++)
                {
                    string model = "hatch";
                    double r = rng.NextDouble();
                    if (ring && r < 0.14) model = "bus";
                    else if (ring && r < 0.26) model = "truck";
                    else if (r < 0.55) model = "auto";
                    int start = ((int)((float)n / count * pts.Length) + rng.Next(0, 4)) % pts.Length;
                    Spawn(specs[model], pts, start, path.speed * (0.85f + 0.25f * (float)rng.NextDouble()));
                }
            }
        }

        void Spawn(KRCarSpec spec, Vector3[] pts, int start, float speed)
        {
            var go = new GameObject("Traffic_" + spec.id);
            go.layer = KRWorld.LayerTraffic;
            go.transform.SetParent(transform, false);
            var rb = go.AddComponent<Rigidbody>();
            rb.mass = spec.mass;
            rb.interpolation = RigidbodyInterpolation.Interpolate;
            rb.constraints = RigidbodyConstraints.FreezeRotationX | RigidbodyConstraints.FreezeRotationZ;
            var paint = new Material(KRWorld.Mats["paint"]);
            var col = _paints[UnityEngine.Random.Range(0, _paints.Count)];
            if (spec.id == "auto") col = new Color(0.95f, 0.75f, 0.1f);
            else if (spec.id == "bus") col = new[] { new Color(0.85f, 0.2f, 0.1f), new Color(0.1f, 0.45f, 0.3f), new Color(0.9f, 0.9f, 0.85f) }[UnityEngine.Random.Range(0, 3)];
            paint.SetColor("_BaseColor", col);
            paint.SetFloat("_Metallic", 0.2f);
            KRWorld.MakeRenderer("Body", spec.parts, go.transform, new Dictionary<string, Material> { { "paint", paint } });
            // collider reaches down to the ground (traffic has no suspension)
            var s = new Vector3(spec.collider.s[0], spec.collider.s[1], spec.collider.s[2]);
            var p = KRWorld.V(spec.collider.p);
            float bottom = p.y - s.y * 0.5f;
            var cgo = new GameObject("Collider");
            cgo.layer = KRWorld.LayerTraffic;
            cgo.transform.SetParent(go.transform, false);
            cgo.transform.localPosition = new Vector3(p.x, (p.y + s.y * 0.5f + 0.05f) * 0.5f, p.z);
            var bc = cgo.AddComponent<BoxCollider>();
            bc.size = new Vector3(s.x, s.y + bottom - 0.05f, s.z);
            bc.sharedMaterial = KRCompat.PhysMat(0f, 0.05f);
            var rec = new KRTrafficCar { Rb = rb, Col = bc, Pts = pts, Speed = speed, V = speed, Len = s.z, R = spec.wheels[0].r };
            var wm = KRWorld.WheelMesh();
            var wmats = KRWorld.WheelMaterials();
            foreach (var w in spec.wheels)
            {
                var wgo = new GameObject("Wheel");
                wgo.transform.SetParent(go.transform, false);
                wgo.transform.localPosition = KRWorld.V(w.p);
                wgo.transform.localScale = new Vector3(w.w, w.r, w.r);
                wgo.AddComponent<MeshFilter>().sharedMesh = wm;
                wgo.AddComponent<MeshRenderer>().sharedMaterials = wmats;
                rec.Wheels.Add(wgo.transform);
            }
            go.AddComponent<KRTrafficTag>().Car = rec;
            Place(rec, start);
            Cars.Add(rec);
        }

        void Place(KRTrafficCar c, int i)
        {
            var a = c.Pts[i];
            var b = c.Pts[(i + 1) % c.Pts.Length];
            var dir = (b - a).normalized;
            c.Rb.position = a + Vector3.up * 0.05f;
            c.Rb.rotation = Quaternion.LookRotation(dir);
            c.Rb.transform.SetPositionAndRotation(c.Rb.position, c.Rb.rotation);
            c.Rb.SetVel(dir * c.Speed);
            c.Rb.angularVelocity = Vector3.zero;
            c.I = (i + 1) % c.Pts.Length;
            c.V = c.Speed;
            c.Wrecked = false;
            c.Blocked = 0f;
            c.Rb.constraints = RigidbodyConstraints.FreezeRotationX | RigidbodyConstraints.FreezeRotationZ;
            KRCompat.SetFriction(c.Col, 0f);
        }

        public void Wreck(Rigidbody body, KRCar by, float rel, Vector3 impulse)
        {
            var tag = body.GetComponent<KRTrafficTag>();
            if (tag == null || tag.Car.Wrecked) return;
            var c = tag.Car;
            c.Wrecked = true;
            c.Respawn = 9f;
            body.constraints = RigidbodyConstraints.None;
            KRCompat.SetFriction(c.Col, 0.7f);
            body.AddForce(impulse, ForceMode.Impulse);
            body.AddTorque(new Vector3(UnityEngine.Random.Range(-1f, 1f), UnityEngine.Random.Range(-0.5f, 0.5f), UnityEngine.Random.Range(-1f, 1f)) * body.mass * 1.5f, ForceMode.Impulse);
            Takedown?.Invoke(body, by, rel);
        }

        void FixedUpdate()
        {
            float dt = Time.fixedDeltaTime;
            var ppos = Player != null ? Player.transform.position : Vector3.zero;
            foreach (var c in Cars)
            {
                var body = c.Rb;
                if (c.Wrecked)
                {
                    c.Respawn -= dt;
                    if (c.Respawn <= 0f && Vector3.Distance(body.position, ppos) > 90f && !Visible(body.position)) RespawnFar(c, ppos);
                    continue;
                }
                int n = c.Pts.Length;
                var pos = body.position;
                for (int k = 0; k < 4; k++)
                {
                    var q = c.Pts[c.I];
                    if (new Vector2(q.x - pos.x, q.z - pos.z).magnitude < 5f) c.I = (c.I + 1) % n;
                }
                var dir = c.Pts[(c.I + 1) % n] - pos;
                dir.y = 0f;
                dir.Normalize();
                var fwd = body.transform.forward;
                var from = pos + Vector3.up * 0.9f + fwd * (c.Len * 0.5f + 0.3f);
                bool blocked = Physics.Raycast(from, fwd, 13f, KRWorld.MaskCars | KRWorld.MaskTraffic, QueryTriggerInteraction.Ignore);
                float want = c.Speed;
                if (blocked) { c.Blocked += dt; want = c.Blocked < 5f ? 0f : 3f; }
                else c.Blocked = 0f;
                c.V = Mathf.MoveTowards(c.V, want, (want < c.V ? 9f : 3.5f) * dt);
                var lv = body.Vel();
                body.SetVel(new Vector3(dir.x * c.V, Mathf.Min(lv.y, 2f), dir.z * c.V));
                float ang = Vector3.SignedAngle(fwd, dir, Vector3.up) * Mathf.Deg2Rad;
                body.angularVelocity = new Vector3(0f, ang * 5f, 0f);
                if (pos.y < -2f || Vector3.Distance(pos, c.Pts[c.I]) > 30f) RespawnFar(c, ppos);
                c.Spin += c.V * dt / c.R * Mathf.Rad2Deg;
                foreach (var w in c.Wheels) w.localRotation = Quaternion.Euler(c.Spin, 0f, 0f);
            }
        }

        bool Visible(Vector3 p)
        {
            if (Cam == null) return false;
            var vp = Cam.WorldToViewportPoint(p);
            return vp.z > 0f && vp.z < 260f && vp.x > -0.1f && vp.x < 1.1f;
        }

        void RespawnFar(KRTrafficCar c, Vector3 ppos)
        {
            for (int t = 0; t < 12; t++)
            {
                int i = UnityEngine.Random.Range(0, c.Pts.Length);
                if (Vector3.Distance(c.Pts[i], ppos) > 110f && !Visible(c.Pts[i])) { Place(c, i); return; }
            }
        }

        public IEnumerable<KRTrafficCar> Nearby(Vector3 p, float radius)
        {
            foreach (var c in Cars)
                if (!c.Wrecked && (c.Rb.position - p).sqrMagnitude < radius * radius) yield return c;
        }
    }
}
