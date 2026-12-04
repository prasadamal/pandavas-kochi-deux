// Kochi Rush (Unity prototype) - road graph (A*) and the AI driver used by rivals and police.
using System.Collections.Generic;
using UnityEngine;

namespace KochiRush
{
    public class KRRoadGraph
    {
        public Vector3[] Nodes;
        public List<int>[] Adj;

        public KRRoadGraph(KRGraph g)
        {
            Nodes = KRWorld.Points(g.nodes);
            Adj = new List<int>[Nodes.Length];
            for (int k = 0; k < Nodes.Length; k++) Adj[k] = new List<int>();
            for (int k = 0; k < g.edges.Length; k += 2)
            {
                Adj[g.edges[k]].Add(g.edges[k + 1]);
                Adj[g.edges[k + 1]].Add(g.edges[k]);
            }
        }

        public int Nearest(Vector3 p)
        {
            int best = 0;
            float bd = float.MaxValue;
            for (int k = 0; k < Nodes.Length; k++)
            {
                float dx = Nodes[k].x - p.x, dz = Nodes[k].z - p.z;
                float d = dx * dx + dz * dz;
                if (d < bd) { bd = d; best = k; }
            }
            return best;
        }

        /// <summary>A* over the road network.</summary>
        public List<Vector3> Path(Vector3 from, Vector3 to)
        {
            int s = Nearest(from), goal = Nearest(to);
            var g = new Dictionary<int, float> { [s] = 0f };
            var came = new Dictionary<int, int>();
            var open = new List<int> { s };
            var closed = new HashSet<int>();
            while (open.Count > 0)
            {
                int bi = 0;
                float bf = float.MaxValue;
                for (int k = 0; k < open.Count; k++)
                {
                    float f = g[open[k]] + Vector3.Distance(Nodes[open[k]], Nodes[goal]);
                    if (f < bf) { bf = f; bi = k; }
                }
                int cur = open[bi];
                open.RemoveAt(bi);
                if (cur == goal) break;
                closed.Add(cur);
                foreach (int n in Adj[cur])
                {
                    if (closed.Contains(n)) continue;
                    float ng = g[cur] + Vector3.Distance(Nodes[cur], Nodes[n]);
                    if (!g.TryGetValue(n, out float old) || ng < old)
                    {
                        g[n] = ng;
                        came[n] = cur;
                        if (!open.Contains(n)) open.Add(n);
                    }
                }
            }
            var path = new List<Vector3>();
            int c = goal;
            path.Add(Nodes[c]);
            while (came.TryGetValue(c, out int prev)) { c = prev; path.Add(Nodes[c]); }
            path.Reverse();
            return path;
        }

        public void RoadPoseNear(Vector3 p, out Vector3 pos, out Quaternion rot)
        {
            int k = Nearest(p);
            var dir = Vector3.forward;
            if (Adj[k].Count > 0)
            {
                dir = Nodes[Adj[k][0]] - Nodes[k];
                dir.y = 0f;
                dir.Normalize();
            }
            pos = Nodes[k] + Vector3.up * 0.6f;
            rot = Quaternion.LookRotation(dir);
        }

        public int SpawnNode(Vector3 p, float dmin, float dmax, Vector3 preferDir)
        {
            int best = -1;
            float bs = float.MinValue;
            for (int k = 0; k < Nodes.Length; k++)
            {
                float d = Vector3.Distance(Nodes[k], p);
                if (d < dmin || d > dmax) continue;
                float score = Vector3.Dot((Nodes[k] - p).normalized, preferDir) + Random.value * 0.5f;
                if (score > bs) { bs = score; best = k; }
            }
            return best >= 0 ? best : Nearest(p);
        }
    }

    public class KRAIDriver
    {
        public KRCar Car;
        public string Mode = "path";       // path / chase / idle
        public Vector3[] Pts = new Vector3[0];
        public bool Closed = true;
        public int Idx;
        public float LaneOffset, Cruise = 30f, CornerSpeed = 15f;
        public KRCar Target;
        public KRRoadGraph Graph;

        Vector3[] _chasePts = new Vector3[0];
        int _chaseIdx;
        float _repath, _stuck, _reverse;
        int _stuckCount;

        public void SetPath(Vector3[] pts, bool closed)
        {
            Pts = pts;
            Closed = closed;
            Idx = NearestIndex(pts, Car.transform.position);
        }

        static int NearestIndex(Vector3[] p, Vector3 pos)
        {
            int best = 0;
            float bd = float.MaxValue;
            for (int k = 0; k < p.Length; k++)
            {
                float d = (p[k] - pos).sqrMagnitude;
                if (d < bd) { bd = d; best = k; }
            }
            return best;
        }

        public void Step(float dt)
        {
            if (Car == null || Car.Disabled) return;
            Car.AddBoost(0.05f * dt);
            if (!Car.ControlsEnabled) { _stuck = 0f; _reverse = 0f; return; }
            if (Mode == "idle") { Car.Throttle = 0f; Car.Brake = 1f; Car.Steer = 0f; return; }
            if (_reverse > 0f)
            {
                _reverse -= dt;
                Car.Throttle = 0f; Car.Brake = 1f; Car.Handbrake = false; Car.BoostInput = false;
                return;
            }
            Vector3 goal;
            float desired;
            if (Mode == "chase" && Target != null)
            {
                var tp = Target.transform.position;
                float d = Vector3.Distance(Car.transform.position, tp);
                bool direct = d < 70f && LineOfSight(tp);
                if (direct)
                {
                    float lead = Mathf.Clamp(d / 35f, 0.15f, 1.2f);
                    goal = tp + Target.Rb.Vel() * lead;
                    desired = 95f;
                }
                else
                {
                    _repath -= dt;
                    if (_repath <= 0f || _chasePts.Length < 2)
                    {
                        var path = Graph.Path(Car.transform.position, tp);
                        path.Add(tp);
                        _chasePts = path.ToArray();
                        _chaseIdx = 0;
                        _repath = 0.7f;
                    }
                    Follow(_chasePts, false, ref _chaseIdx, 55f, out goal, out desired);
                }
            }
            else
            {
                Follow(Pts, Closed, ref Idx, Cruise, out goal, out desired);
            }
            DriveTo(goal, desired, dt);
        }

        int Next(int i, int n, bool closed) => closed ? (i + 1) % n : Mathf.Min(i + 1, n - 1);
        int Ahead(int i, int s, int n, bool closed) => closed ? (i + s) % n : Mathf.Min(i + s, n - 1);

        void Follow(Vector3[] p, bool closed, ref int i, float top, out Vector3 goal, out float desired)
        {
            int n = p.Length;
            var pos = Car.transform.position;
            if (n == 0) { goal = pos; desired = 0f; return; }
            for (int k = 0; k < 12; k++)
            {
                int nxt = Next(i, n, closed);
                if (nxt == i) break;
                if ((pos - p[nxt]).sqrMagnitude < (pos - p[i]).sqrMagnitude || Vector3.Distance(pos, p[i]) < 6f) i = nxt;
                else break;
            }
            float spacing = Mathf.Max(1f, Vector3.Distance(p[0], p[Mathf.Min(1, n - 1)]));
            float look = 9f + Mathf.Abs(Car.FwdSpeed) * 0.45f;
            int gi = Ahead(i, Mathf.CeilToInt(look / spacing), n, closed);
            goal = p[gi];
            if (LaneOffset != 0f)
            {
                int nb = Next(gi, n, closed);
                var d = nb != gi ? p[nb] - p[gi] : p[gi] - p[Mathf.Max(gi - 1, 0)];
                d.y = 0f;
                if (d.magnitude > 0.01f) goal += Vector3.Cross(Vector3.up, d.normalized) * LaneOffset;
            }
            float turn = 0f;
            var d0 = p[Next(i, n, closed)] - p[i];
            d0.y = 0f;
            if (d0.magnitude > 0.01f)
            {
                d0.Normalize();
                int steps = Mathf.CeilToInt((20f + Mathf.Abs(Car.FwdSpeed) * 1.6f) / spacing);
                for (int s = 2; s < steps; s += 2)
                {
                    int a = Ahead(i, s, n, closed), b = Next(a, n, closed);
                    if (a == b) break;
                    var d1 = p[b] - p[a];
                    d1.y = 0f;
                    if (d1.magnitude < 0.01f) continue;
                    turn = Mathf.Max(turn, Mathf.Acos(Mathf.Clamp(Vector3.Dot(d0, d1.normalized), -1f, 1f)));
                }
            }
            desired = Mathf.Lerp(top, CornerSpeed, Mathf.Clamp01(turn / 1.3f));
            if (!closed && gi == n - 1 && Mode != "chase") desired = Mathf.Min(desired, Vector3.Distance(pos, goal) * 0.6f);
        }

        void DriveTo(Vector3 goal, float desired, float dt)
        {
            goal += AvoidOffset();
            var local = Car.transform.InverseTransformPoint(goal);
            float ang = Mathf.Atan2(local.x, local.z);   // + = goal is to the right
            float v = Car.FwdSpeed;
            Car.Steer = Mathf.Clamp(ang * 2f, -1f, 1f);
            Car.Handbrake = false;
            if (Mathf.Abs(ang) > 2f && v < 8f)
            {
                Car.Throttle = 0f; Car.Brake = 1f; Car.Steer = -Mathf.Sign(ang);
                return;
            }
            if (v < desired - 1f) { Car.Throttle = 1f; Car.Brake = 0f; }
            else if (v > desired + 3f) { Car.Throttle = 0f; Car.Brake = Mathf.Clamp((v - desired) / 12f, 0.15f, 1f); }
            else { Car.Throttle = 0.35f; Car.Brake = 0f; }
            if (Mathf.Abs(ang) > 0.9f && v > 18f)
            {
                Car.Throttle = 0.2f;
                Car.Handbrake = Mode == "chase";
            }
            Car.BoostInput = Mathf.Abs(ang) < 0.12f && v > 20f && Car.Boost > 0.25f && desired > v + 4f;
            if (Car.Throttle > 0.5f && Mathf.Abs(v) < 1.5f)
            {
                _stuck += dt;
                if (_stuck > 1.3f) { _stuck = 0f; _stuckCount++; _reverse = 1.1f; }
            }
            else
            {
                _stuck = Mathf.Max(0f, _stuck - dt);
                if (Mathf.Abs(v) > 8f) _stuckCount = 0;
            }
        }

        /// <summary>Sideways nudge to steer around traffic and other cars (overtake on the right).</summary>
        Vector3 AvoidOffset()
        {
            var t = Car.transform;
            float reach = Mathf.Clamp(Mathf.Abs(Car.FwdSpeed) * 1.3f, 12f, 45f);
            bool ignoreTarget = Mode == "chase" && Target != null && Vector3.Distance(Target.transform.position, t.position) < 45f;
            float bestD = float.MaxValue, side = 0f;
            foreach (float lat in new[] { 0f, -0.9f, 0.9f })
            {
                var from = t.position + Vector3.up * 0.8f + t.forward * 2.6f + t.right * lat;
                if (Physics.Raycast(from, t.forward, out var hit, reach, KRWorld.MaskCars | KRWorld.MaskTraffic, QueryTriggerInteraction.Ignore))
                {
                    var rb = hit.collider.attachedRigidbody;
                    if (rb == Car.Rb) continue;
                    if (ignoreTarget && rb == Target.Rb) continue;
                    if (hit.distance < bestD)
                    {
                        bestD = hit.distance;
                        float hx = Vector3.Dot((rb != null ? rb.position : hit.point) - t.position, t.right);
                        side = Mathf.Abs(hx) > 0.4f ? -Mathf.Sign(hx) : 1f;
                    }
                }
            }
            if (bestD == float.MaxValue) return Vector3.zero;
            float strength = Mathf.Clamp(1.3f - bestD / reach, 0.3f, 1f);
            return t.right * side * 5f * strength;
        }

        public bool StuckTooLong => _stuckCount >= 3;
        public void ClearStuck() { _stuckCount = 0; _reverse = 0f; }

        bool LineOfSight(Vector3 tp)
        {
            var a = Car.transform.position + Vector3.up * 1.2f;
            var b = tp + Vector3.up * 1.2f;
            return !Physics.Linecast(a, b, KRWorld.MaskWorld, QueryTriggerInteraction.Ignore);
        }
    }
}
