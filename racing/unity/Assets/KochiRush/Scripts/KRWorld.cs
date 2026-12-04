// Kochi Rush (Unity prototype) - turns world.json into GameObjects: meshes, colliders, lights, sky, water.
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;
#if UNITY_6000_0_OR_NEWER
using KRPhysicsMaterial = UnityEngine.PhysicsMaterial;
#else
using KRPhysicsMaterial = UnityEngine.PhysicMaterial;
#endif

namespace KochiRush
{
    /// <summary>Small helpers that hide API renames between Unity 2022 and Unity 6.</summary>
    public static class KRCompat
    {
        public static Vector3 Vel(this Rigidbody rb)
        {
#if UNITY_6000_0_OR_NEWER
            return rb.linearVelocity;
#else
            return rb.velocity;
#endif
        }

        public static void SetVel(this Rigidbody rb, Vector3 v)
        {
#if UNITY_6000_0_OR_NEWER
            rb.linearVelocity = v;
#else
            rb.velocity = v;
#endif
        }

        public static void SetDamping(this Rigidbody rb, float linear, float angular)
        {
#if UNITY_6000_0_OR_NEWER
            rb.linearDamping = linear;
            rb.angularDamping = angular;
#else
            rb.drag = linear;
            rb.angularDrag = angular;
#endif
        }

        public static KRPhysicsMaterial PhysMat(float friction, float bounce)
        {
            var m = new KRPhysicsMaterial("kr");
            m.dynamicFriction = friction;
            m.staticFriction = friction;
            m.bounciness = bounce;
            return m;
        }

        public static void SetFriction(Collider c, float friction)
        {
            var m = c.sharedMaterial;
            if (m == null) return;
            m.dynamicFriction = friction;
            m.staticFriction = friction;
        }
    }

    public static class KRWorld
    {
        // Layers: world = Default (0); the others are unnamed user layers, used by index.
        public const int LayerWorld = 0, LayerCars = 8, LayerProps = 9, LayerTraffic = 10;
        public const int MaskWorld = 1 << LayerWorld, MaskCars = 1 << LayerCars, MaskProps = 1 << LayerProps, MaskTraffic = 1 << LayerTraffic;

        public static KRData Data;
        public static readonly Dictionary<string, Material> Mats = new Dictionary<string, Material>();
        static Mesh _wheelMesh;
        static Material _baseLit;

        // ---- frame conversion: world.json is x east, y up, z south; Unity is z north ----
        public static Vector3 V(float[] a) => new Vector3(a[0], a[1], -a[2]);
        public static Vector3 V(float[] a, int k) => new Vector3(a[k], a[k + 1], -a[k + 2]);
        public static Color C(float[] a) => new Color(a[0], a[1], a[2]);
        /// <summary>Compass heading (0 = north) and front-up pitch, in degrees.</summary>
        public static Quaternion Rot(float yaw, float pitch = 0f) => Quaternion.Euler(-pitch, yaw, 0f);

        public static Vector3[] Points(float[] flat)
        {
            var pts = new Vector3[flat.Length / 3];
            for (int k = 0; k < pts.Length; k++) pts[k] = V(flat, k * 3);
            return pts;
        }

        public static KRData Load()
        {
            var ta = Resources.Load<TextAsset>("world");
            if (ta == null)
            {
                Debug.LogError("Kochi Rush: Resources/world.json is missing.");
                return null;
            }
            Data = JsonUtility.FromJson<KRData>(ta.text);
            return Data;
        }

        // ---- materials ----

        static Material BaseLit()
        {
            if (_baseLit != null) return _baseLit;
            // The setup script saves this material so builds keep the URP Lit shader.
            _baseLit = Resources.Load<Material>("KR_Lit");
            if (_baseLit == null)
            {
                var sh = Shader.Find("Universal Render Pipeline/Lit");
                if (sh == null) sh = Shader.Find("Standard");
                _baseLit = new Material(sh);
            }
            return _baseLit;
        }

        public static Material NewMaterial(Color color, float rough, float metal, Color emit, float emitStrength, bool twoSided)
        {
            var m = new Material(BaseLit());
            m.SetColor("_BaseColor", color);
            m.SetColor("_Color", color);
            m.SetFloat("_Smoothness", 1f - rough);
            m.SetFloat("_Glossiness", 1f - rough);
            m.SetFloat("_Metallic", metal);
            if (emitStrength > 0f)
            {
                m.EnableKeyword("_EMISSION");
                m.SetColor("_EmissionColor", emit * emitStrength);
                m.globalIlluminationFlags = MaterialGlobalIlluminationFlags.RealtimeEmissive;
            }
            if (twoSided) m.SetFloat("_Cull", (float)CullMode.Off);
            m.enableInstancing = true;
            return m;
        }

        public static void SetEmission(Material m, Color emit, float strength)
        {
            m.EnableKeyword("_EMISSION");
            m.SetColor("_EmissionColor", emit * strength);
        }

        public static void BuildMaterials(KRData d)
        {
            Mats.Clear();
            foreach (var m in d.materials)
            {
                bool siren = m.id.StartsWith("siren");
                Mats[m.id] = NewMaterial(C(m.color), m.rough, m.metal, C(m.emit), siren ? 0.0001f : m.emitStrength, m.twoSided);
            }
            Mats["water"].SetFloat("_Smoothness", 0.96f);
        }

        // ---- meshes ----

        /// <summary>One Mesh with a sub-mesh per part, plus the material ids in order.</summary>
        public static Mesh BuildMesh(KRPart[] parts, out string[] matIds)
        {
            var verts = new List<Vector3>();
            var subs = new List<int[]>();
            matIds = new string[parts.Length];
            for (int p = 0; p < parts.Length; p++)
            {
                var part = parts[p];
                int b = verts.Count;
                for (int k = 0; k < part.v.Length; k += 3) verts.Add(new Vector3(part.v[k], part.v[k + 1], -part.v[k + 2]));
                var tri = new int[part.i.Length];
                for (int j = 0; j < tri.Length; j++) tri[j] = part.i[j] + b;
                subs.Add(tri);
                matIds[p] = part.mat;
            }
            var mesh = new Mesh { indexFormat = IndexFormat.UInt32 };
            mesh.SetVertices(verts);
            mesh.subMeshCount = subs.Count;
            for (int s = 0; s < subs.Count; s++) mesh.SetTriangles(subs[s], s);
            mesh.RecalculateNormals();
            mesh.RecalculateBounds();
            return mesh;
        }

        public static GameObject MakeRenderer(string name, KRPart[] parts, Transform parent, Dictionary<string, Material> overrides = null)
        {
            var go = new GameObject(name);
            go.transform.SetParent(parent, false);
            var mesh = BuildMesh(parts, out var ids);
            go.AddComponent<MeshFilter>().sharedMesh = mesh;
            var mr = go.AddComponent<MeshRenderer>();
            var mats = new Material[ids.Length];
            for (int k = 0; k < ids.Length; k++)
            {
                Material m = null;
                if (overrides != null) overrides.TryGetValue(ids[k], out m);
                if (m == null) Mats.TryGetValue(ids[k], out m);
                mats[k] = m;
            }
            mr.sharedMaterials = mats;
            return go;
        }

        public static Mesh WheelMesh()
        {
            if (_wheelMesh == null) _wheelMesh = BuildMesh(Data.wheel, out _);
            return _wheelMesh;
        }

        public static Material[] WheelMaterials()
        {
            BuildMesh(Data.wheel, out var ids);
            var mats = new Material[ids.Length];
            for (int k = 0; k < ids.Length; k++) mats[k] = Mats[ids[k]];
            return mats;
        }

        // ---- world ----

        public static Transform BuildWorld(Transform root, KRData d)
        {
            var world = new GameObject("World").transform;
            world.SetParent(root, false);
            foreach (var ch in d.chunks)
            {
                var go = MakeRenderer("Chunk_" + ch.name, ch.parts, world);
                go.isStatic = true;
            }

            var cols = new GameObject("Colliders").transform;
            cols.SetParent(world, false);
            var pm = KRCompat.PhysMat(0.6f, 0f);
            foreach (var c in d.colliders)
            {
                var go = new GameObject("c");
                go.layer = LayerWorld;
                go.transform.SetParent(cols, false);
                go.transform.SetPositionAndRotation(V(c.p), Rot(c.yaw, c.pitch));
                var bc = go.AddComponent<BoxCollider>();
                bc.size = new Vector3(c.s[0], c.s[1], c.s[2]);
                bc.sharedMaterial = pm;
                go.isStatic = true;
            }

            foreach (var l in d.lights)
            {
                var go = new GameObject("Lamp");
                go.transform.SetParent(world, false);
                go.transform.position = V(l.p);
                var light = go.AddComponent<Light>();
                light.type = LightType.Point;
                light.color = C(l.c);
                light.range = l.range;
                light.intensity = l.energy * 3.5f;
                light.shadows = LightShadows.None;
            }

            var water = GameObject.CreatePrimitive(PrimitiveType.Plane);
            water.name = "Water";
            Object.DestroyImmediate(water.GetComponent<Collider>());
            water.transform.SetParent(world, false);
            water.transform.position = new Vector3(0, d.water.y, 0);
            water.transform.localScale = new Vector3(d.water.size / 10f, 1f, d.water.size / 10f);
            var wr = water.GetComponent<MeshRenderer>();
            wr.sharedMaterial = Mats["water"];
            wr.shadowCastingMode = ShadowCastingMode.Off;
            return world;
        }

        public static Light BuildEnvironment(KRData d)
        {
            var sky = Resources.Load<Material>("KR_Sky");
            sky = sky != null ? new Material(sky) : new Material(Shader.Find("Skybox/Procedural"));
            sky.SetFloat("_SunSize", 0.05f);
            sky.SetFloat("_SunSizeConvergence", 4f);
            sky.SetFloat("_AtmosphereThickness", 1.45f);
            sky.SetColor("_SkyTint", new Color(0.62f, 0.62f, 0.75f));
            sky.SetColor("_GroundColor", C(d.sky.ground));
            sky.SetFloat("_Exposure", 1.25f);
            RenderSettings.skybox = sky;

            RenderSettings.ambientMode = AmbientMode.Trilight;
            RenderSettings.ambientSkyColor = C(d.sky.top) * 1.1f;
            RenderSettings.ambientEquatorColor = C(d.sky.horizon) * 0.75f;
            RenderSettings.ambientGroundColor = C(d.sky.ground);
            RenderSettings.fog = true;
            RenderSettings.fogMode = FogMode.Exponential;
            RenderSettings.fogDensity = 0.0008f;
            RenderSettings.fogColor = C(d.sky.fog);
            RenderSettings.defaultReflectionMode = DefaultReflectionMode.Skybox;

            var sunGo = new GameObject("Sun");
            var sun = sunGo.AddComponent<Light>();
            sun.type = LightType.Directional;
            float h = d.sun.heading * Mathf.Deg2Rad, e = d.sun.elevation * Mathf.Deg2Rad;
            var toSun = new Vector3(Mathf.Sin(h) * Mathf.Cos(e), Mathf.Sin(e), Mathf.Cos(h) * Mathf.Cos(e));
            sunGo.transform.rotation = Quaternion.LookRotation(-toSun);
            sun.color = C(d.sun.color);
            sun.intensity = d.sun.energy * 1.7f;
            sun.shadows = LightShadows.Soft;
            sun.shadowBias = 0.08f;
            sun.shadowNormalBias = 0.6f;
            RenderSettings.sun = sun;
            DynamicGI.UpdateEnvironment();
            return sun;
        }

        static Material _gateMat;

        public static GameObject MakeGate()
        {
            if (_gateMat == null) _gateMat = NewMaterial(new Color(1f, 0.55f, 0.15f), 0.5f, 0f, new Color(1f, 0.5f, 0.1f), 5f, false);
            var g = new GameObject("Gate");
            for (int s = -1; s <= 1; s += 2)
            {
                var post = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
                Object.DestroyImmediate(post.GetComponent<Collider>());
                post.name = s < 0 ? "PostL" : "PostR";
                post.transform.SetParent(g.transform, false);
                post.transform.localScale = new Vector3(0.5f, 3.5f, 0.5f);
                post.GetComponent<MeshRenderer>().sharedMaterial = _gateMat;
            }
            var bar = GameObject.CreatePrimitive(PrimitiveType.Cube);
            Object.DestroyImmediate(bar.GetComponent<Collider>());
            bar.name = "Bar";
            bar.transform.SetParent(g.transform, false);
            bar.GetComponent<MeshRenderer>().sharedMaterial = _gateMat;
            return g;
        }

        public static void SizeGate(GameObject g, float w)
        {
            g.transform.Find("PostL").localPosition = new Vector3(-w * 0.5f, 3.5f, 0f);
            g.transform.Find("PostR").localPosition = new Vector3(w * 0.5f, 3.5f, 0f);
            var bar = g.transform.Find("Bar");
            bar.localPosition = new Vector3(0f, 7f, 0f);
            bar.localScale = new Vector3(w, 0.5f, 0.5f);
        }
    }
}
