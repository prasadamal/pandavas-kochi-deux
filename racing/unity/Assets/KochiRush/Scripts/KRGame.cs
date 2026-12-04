// Kochi Rush (Unity prototype) - game loop: builds the world from world.json, spawns the cars
// and runs free roam, skill chains, police pursuits, speed traps and the two race events.
// Put this component on an empty GameObject in an empty scene (the editor setup does that).
using System.Collections.Generic;
using UnityEngine;

namespace KochiRush
{
    [DefaultExecutionOrder(-50)]   // inputs and AI are set before the cars run their physics
    public class KRGame : MonoBehaviour
    {
        public enum GameMode { Free, Countdown, Race, Results }

        public class Popup { public string Text; public float T; public Color Col; }
        public class Racer { public KRCar Car; public int Cp, Lap; public bool Done; public float Time; public string Name; }
        public class ResultRow { public string Name; public float Time, Prog; }
        class CopInfo { public Vector3[] PatrolPath; public float PatrolSpeed; public bool Extra; public float DisabledAt; }

        const float ChainTime = 4f;

        public KRData Data;
        public KRTuning T;
        public KRRoadGraph Graph;
        public KRCar Player;
        public KRChaseCam Cam;
        public KREngineAudio Audio;
        public KRTraffic Traffic;
        public readonly List<KRCar> Cops = new List<KRCar>();
        public readonly List<KRCar> Rivals = new List<KRCar>();
        readonly Dictionary<KRCar, KRAIDriver> _ai = new Dictionary<KRCar, KRAIDriver>();
        readonly Dictionary<KRCar, CopInfo> _copInfo = new Dictionary<KRCar, CopInfo>();
        readonly Dictionary<string, KRCarSpec> _specs = new Dictionary<string, KRCarSpec>();
        GameObject _gate;
        Color _eventEmit = Color.white;

        // score and skill chain
        public int Score;
        public float ChainPts, ChainMult = 1f, ChainTimer, DriftAcc;
        public int ChainCount;
        public readonly List<Popup> Popups = new List<Popup>();
        float _speedStreak;
        public string Message = "", SubMessage = "", Prompt = "";
        public float MessageT;
        public Color MessageCol = Color.white;
        public bool HelpVisible = true;

        // pursuit
        public int Heat;
        public float PursuitTime, Bounty, EscapeMeter, BustMeter;

        // events
        public GameMode Mode = GameMode.Free;
        public KREvent Event;
        public readonly List<Racer> Racers = new List<Racer>();
        public float RaceTime, Countdown;
        public readonly List<ResultRow> Results = new List<ResultRow>();
        float _resultsT;
        readonly Dictionary<string, float> _trapBest = new Dictionary<string, float>();
        readonly Dictionary<string, float> _trapPrev = new Dictionary<string, float>();
        readonly Dictionary<Rigidbody, float[]> _nearPending = new Dictionary<Rigidbody, float[]>();
        readonly Dictionary<Rigidbody, float> _nearCd = new Dictionary<Rigidbody, float>();
        readonly Dictionary<Object, float> _lastHitT = new Dictionary<Object, float>();
        readonly HashSet<Rigidbody> _smashed = new HashSet<Rigidbody>();
        float _waterT, _flipT, _steerS, _clock, _lastTakedown = -10f;
        bool _paused;

        // ------------------------------------------------------------------
        // setup
        // ------------------------------------------------------------------

        void Start()
        {
            Time.fixedDeltaTime = 1f / 60f;
            Data = KRWorld.Load();
            if (Data == null) { enabled = false; return; }
            T = Data.tuning;
            foreach (var c in Data.cars) _specs[c.id] = c;
            foreach (var m in Data.materials) if (m.id == "event") _eventEmit = KRWorld.C(m.emit);
            KRWorld.BuildMaterials(Data);
            KRWorld.BuildEnvironment(Data);
            KRWorld.BuildWorld(transform, Data);
            Graph = new KRRoadGraph(Data.graph);
            SpawnProps();

            var sp = Data.spawn;
            Player = MakeCar("coupe", KRWorld.C(Data.paints.player), "player", KRWorld.V(sp.p) + Vector3.up * 0.6f, KRWorld.Rot(sp.yaw));
            AddHeadlights(Player);

            var camGo = new GameObject("Main Camera") { tag = "MainCamera" };
            camGo.AddComponent<Camera>();
            camGo.AddComponent<AudioListener>();
            Cam = camGo.AddComponent<KRChaseCam>();
            Cam.Target = Player;
            KRPostFX.Setup(Cam.Cam);

            var trGo = new GameObject("Traffic");
            trGo.transform.SetParent(transform, false);
            Traffic = trGo.AddComponent<KRTraffic>();
            Traffic.Player = Player;
            Traffic.Cam = Cam.Cam;
            Traffic.Setup(Data);
            Traffic.Takedown += OnTakedown;

            foreach (var path in Data.paths)
                if (path.kind == "patrol") SpawnCopOnPath(path);

            _gate = KRWorld.MakeGate();
            _gate.SetActive(false);

            var auGo = new GameObject("EngineAudio");
            auGo.AddComponent<AudioSource>();
            Audio = auGo.AddComponent<KREngineAudio>();
            Audio.Car = Player;

            gameObject.AddComponent<KRHud>().Game = this;
            Flash("KOCHI RUSH", new Color(1f, 0.6f, 0.2f), 4f, "Sunset in Fort Kochi. Find an orange marker to race.");
        }

        KRCar MakeCar(string model, Color paint, string role, Vector3 pos, Quaternion rot)
        {
            var go = new GameObject(role == "player" ? "Player" : role == "police" ? "Police" : "Rival");
            go.transform.SetPositionAndRotation(pos, rot);
            go.AddComponent<Rigidbody>();
            var car = go.AddComponent<KRCar>();
            car.Setup(_specs[model], T, paint, role);
            car.Hit += OnCarHit;
            car.Crashed += OnCrash;
            car.Landed += OnLanded;
            return car;
        }

        void AddHeadlights(KRCar c)
        {
            var h = c.Spec.head;
            for (int k = 0; k + 2 < h.Length; k += 3)
            {
                var go = new GameObject("Headlight");
                go.transform.SetParent(c.transform, false);
                go.transform.localPosition = KRWorld.V(h, k);
                go.transform.localRotation = Quaternion.Euler(4f, 0f, 0f);
                var l = go.AddComponent<Light>();
                l.type = LightType.Spot;
                l.range = 45f;
                l.spotAngle = 56f;
                l.intensity = 14f;
                l.color = new Color(1f, 0.95f, 0.85f);
                l.shadows = LightShadows.None;
            }
        }

        void SpawnProps()
        {
            var kinds = new Dictionary<string, KRPropType>();
            foreach (var pt in Data.propTypes) kinds[pt.type] = pt;
            var root = new GameObject("Props").transform;
            root.SetParent(transform, false);
            var pm = KRCompat.PhysMat(0.5f, 0.1f);
            foreach (var p in Data.props)
            {
                var k = kinds[p.type];
                var go = new GameObject(p.type) { layer = KRWorld.LayerProps };
                go.transform.SetParent(root, false);
                go.transform.SetPositionAndRotation(KRWorld.V(p.p), KRWorld.Rot(p.yaw));
                KRWorld.MakeRenderer("Mesh", k.parts, go.transform);
                var bc = go.AddComponent<BoxCollider>();
                bc.size = new Vector3(k.s[0], k.s[1], k.s[2]);
                bc.sharedMaterial = pm;
                var rb = go.AddComponent<Rigidbody>();
                rb.mass = k.mass;
                rb.interpolation = RigidbodyInterpolation.Interpolate;
                rb.Sleep();
            }
        }

        void SpawnCopOnPath(KRPath path)
        {
            var pts = KRWorld.Points(path.pts);
            int i = Random.Range(0, pts.Length);
            var dir = (pts[(i + 1) % pts.Length] - pts[i]).normalized;
            var cop = MakeCar("police", KRWorld.C(Data.paints.police), "police", pts[i] + Vector3.up * 0.6f, Quaternion.LookRotation(dir));
            var ai = new KRAIDriver { Car = cop, Graph = Graph, Cruise = path.speed, CornerSpeed = 9f };
            ai.SetPath(pts, true);
            Cops.Add(cop);
            _ai[cop] = ai;
            _copInfo[cop] = new CopInfo { PatrolPath = pts, PatrolSpeed = path.speed };
        }

        void SpawnChasingCop()
        {
            var pp = Player.transform.position;
            int node = Graph.SpawnNode(pp, 130f, 240f, -Player.transform.forward);
            var p = Graph.Nodes[node];
            var dir = pp - p;
            dir.y = 0f;
            var cop = MakeCar("police", KRWorld.C(Data.paints.police), "police", p + Vector3.up * 0.6f, Quaternion.LookRotation(dir.normalized));
            cop.SirenOn = true;
            Cops.Add(cop);
            _ai[cop] = new KRAIDriver { Car = cop, Graph = Graph, Mode = "chase", Target = Player };
            _copInfo[cop] = new CopInfo { Extra = true };
        }

        // ------------------------------------------------------------------
        // main loop
        // ------------------------------------------------------------------

        void Update()
        {
            if (Data == null) return;
            KRInput.Poll();
            if (KRInput.PausePressed)
            {
                _paused = !_paused;
                Time.timeScale = _paused ? 0f : 1f;
                AudioListener.pause = _paused;
                Flash(_paused ? "PAUSED" : "", Color.white, _paused ? 99999f : 0f);
            }
            if (!_paused)
            {
                if (KRInput.CameraPressed) Cam.Cycle();
                if (KRInput.HelpPressed) HelpVisible = !HelpVisible;
                if (KRInput.ResetPressed) ResetPlayer();
                if (KRInput.StartPressed) OnStartPressed();
            }
            float dt = Time.unscaledDeltaTime;
            if (MessageT > 0f && MessageT < 9999f) MessageT -= dt;
            foreach (var p in Popups) p.T -= dt;
            Popups.RemoveAll(p => p.T <= 0f);
            KRWorld.SetEmission(KRWorld.Mats["event"], _eventEmit, 3f + 2f * Mathf.Sin(_clock * 4f));
            if (_clock > 14f && HelpVisible) HelpVisible = false;
        }

        void FixedUpdate()
        {
            if (Data == null || _paused) return;
            float dt = Time.fixedDeltaTime;
            _clock += dt;
            PlayerInput(dt);
            foreach (var c in Cops) _ai[c].Step(dt);
            foreach (var c in Rivals) _ai[c].Step(dt);
            UpdateSkills(dt);
            UpdateHazards(dt);
            switch (Mode)
            {
                case GameMode.Free: UpdateFree(); break;
                case GameMode.Countdown: UpdateCountdown(dt); break;
                case GameMode.Race: UpdateRace(dt); break;
                case GameMode.Results:
                    _resultsT -= dt;
                    if (_resultsT <= 0f) EndEvent();
                    break;
            }
            UpdatePursuit(dt);
        }

        void PlayerInput(float dt)
        {
            float target = KRInput.Steer;
            float rate = Mathf.Abs(target) > Mathf.Abs(_steerS) ? 6f : 9f;
            _steerS = Mathf.MoveTowards(_steerS, target, rate * dt);
            Player.Steer = _steerS;
            Player.Throttle = KRInput.Throttle;
            Player.Brake = KRInput.Brake;
            Player.Handbrake = KRInput.Handbrake;
            Player.BoostInput = KRInput.Boost;
        }

        // ------------------------------------------------------------------
        // skills
        // ------------------------------------------------------------------

        public void Flash(string text, Color col, float time = 2f, string sub = "")
        {
            Message = text;
            SubMessage = sub;
            MessageCol = col;
            MessageT = time;
        }

        void PushPopup(string text, float t, Color col)
        {
            Popups.Insert(0, new Popup { Text = text, T = t, Col = col });
            if (Popups.Count > 6) Popups.RemoveRange(6, Popups.Count - 6);
        }

        public void AddSkill(string name, float pts) => AddSkill(name, pts, new Color(1f, 0.85f, 0.4f));

        public void AddSkill(string name, float pts, Color col)
        {
            ChainPts += pts;
            ChainCount++;
            ChainMult = Mathf.Min(1f + ChainCount * 0.25f, 5f);
            ChainTimer = ChainTime;
            PushPopup($"{name}  +{(int)pts}", 2.4f, col);
        }

        void BankChain()
        {
            if (ChainCount == 0) return;
            int total = (int)(ChainPts * ChainMult);
            Score += total;
            PushPopup("BANKED  " + KRHud.Fmt(total), 2.6f, new Color(0.5f, 1f, 0.5f));
            ChainPts = 0f; ChainCount = 0; ChainMult = 1f;
        }

        void BreakChain(string reason)
        {
            if (ChainCount == 0) return;
            PushPopup(reason + " - CHAIN LOST", 2.6f, new Color(1f, 0.35f, 0.3f));
            ChainPts = 0f; ChainCount = 0; ChainMult = 1f;
        }

        void UpdateSkills(float dt)
        {
            if (ChainCount > 0)
            {
                if (Player.Drifting) ChainTimer = Mathf.Max(ChainTimer, 1.5f);
                ChainTimer -= dt;
                if (ChainTimer <= 0f) BankChain();
            }
            if (Player.Drifting)
            {
                DriftAcc += Mathf.Abs(Player.FwdSpeed) * Mathf.Abs(Player.SlipDeg) * dt * 0.12f;
                Player.AddBoost(T.driftFill * dt);
            }
            else if (DriftAcc > 0f)
            {
                if (DriftAcc > 30f) AddSkill("DRIFT", DriftAcc);
                DriftAcc = 0f;
            }
            if (Player.Kmh > 200f)
            {
                _speedStreak += dt;
                if (_speedStreak > 3f) { _speedStreak = 0f; AddSkill("SPEED", 150); }
            }
            else _speedStreak = 0f;
            if (!Player.Grounded) Player.AddBoost(T.airFill * dt);

            // near misses: pass close to traffic at speed without touching it
            foreach (var key in new List<Rigidbody>(_nearCd.Keys))
            {
                _nearCd[key] -= dt;
                if (_nearCd[key] <= 0f) _nearCd.Remove(key);
            }
            if (Player.Kmh > 60f)
            {
                foreach (var c in Traffic.Nearby(Player.transform.position, 6f))
                {
                    var b = c.Rb;
                    if (_nearCd.ContainsKey(b) || _nearPending.ContainsKey(b)) continue;
                    var local = Player.transform.InverseTransformPoint(b.position);
                    float rel = (Player.Rb.Vel() - b.Vel()).magnitude;
                    if (Mathf.Abs(local.x) < 3.6f && Mathf.Abs(local.z) < 3f && rel > 14f) _nearPending[b] = new[] { 0.35f, rel };
                }
            }
            foreach (var b in new List<Rigidbody>(_nearPending.Keys))
            {
                var np = _nearPending[b];
                np[0] -= dt;
                if (np[0] > 0f) continue;
                bool touched = _lastHitT.TryGetValue(b, out float ht) && _clock - ht < 0.6f;
                var tag = b.GetComponent<KRTrafficTag>();
                if (!touched && tag != null && !tag.Car.Wrecked)
                {
                    AddSkill("NEAR MISS", 100 + (int)np[1] * 2);
                    Player.AddBoost(T.nearMissFill);
                }
                _nearCd[b] = 3f;
                _nearPending.Remove(b);
            }
        }

        void OnLanded(KRCar car, float t)
        {
            if (car != Player) return;
            if (t > 0.7f) AddSkill(t > 1.6f ? "BIG AIR" : "AIR", t * 180f);
        }

        void OnCrash(KRCar car, float impact)
        {
            if (car == Player)
            {
                Cam.Shake = Mathf.Clamp(impact / 25f, 0.15f, 1f);
                if (impact > 15f && _clock - _lastTakedown > 0.4f) BreakChain("CRASH");
            }
            else if (car.Role == "police" && impact > 12f) DamageCop(car, impact * 2f);
        }

        void OnCarHit(KRCar car, Collider other, float rel)
        {
            var rb = other.attachedRigidbody;
            _lastHitT[rb != null ? (Object)rb : other] = _clock;
            if (rb == null) return;
            var tag = rb.GetComponent<KRTrafficTag>();
            if (tag != null)
            {
                if (rel > 12f && (car == Player || car.Role == "police"))
                {
                    var imp = car.Rb.Vel() * rb.mass * 0.45f + Vector3.up * rb.mass * 3f;
                    Traffic.Wreck(rb, car, rel, imp);
                }
                return;
            }
            if (rb.gameObject.layer == KRWorld.LayerProps)
            {
                if (car == Player && rel > 6f && _smashed.Add(rb)) AddSkill("SMASH", 40);
                return;
            }
            var oc = rb.GetComponent<KRCar>();
            if (oc == null || car != Player) return;
            if (oc.Role == "police")
            {
                DamageCop(oc, rel * 2.2f);
                if (Heat == 0 && Mode == GameMode.Free && rel > 6f) StartPursuit("RAMMED A POLICE CAR");
            }
            else if (oc.Role == "rival" && rel > 14f) AddSkill("SLAM", 150);
        }

        void OnTakedown(Rigidbody body, KRCar by, float rel)
        {
            if (by != Player) return;
            _lastTakedown = _clock;
            AddSkill("TAKEDOWN", 250 + rel * 6f, new Color(1f, 0.45f, 0.3f));
            Player.AddBoost(T.takedownFill);
            Cam.Shake = 0.6f;
            if (Heat > 0) Bounty += 300;
        }

        void DamageCop(KRCar cop, float amount)
        {
            if (cop.Disabled) return;
            cop.Damage += amount;
            if (cop.Damage > 110f)
            {
                cop.Disabled = true;
                cop.SirenOn = false;
                if (_copInfo.TryGetValue(cop, out var info)) info.DisabledAt = _clock;
                if (Heat > 0)
                {
                    Bounty += 2500;
                    AddSkill("COP TAKEDOWN", 1000, new Color(0.5f, 0.7f, 1f));
                    Flash("COP TAKEDOWN", new Color(0.5f, 0.7f, 1f), 1.6f);
                }
            }
        }

        // ------------------------------------------------------------------
        // free roam: event markers and speed traps
        // ------------------------------------------------------------------

        static float FlatDist(Vector3 a, Vector3 b) => new Vector2(a.x - b.x, a.z - b.z).magnitude;

        void UpdateFree()
        {
            Prompt = "";
            var pp = Player.transform.position;
            foreach (var ev in Data.events)
                if (FlatDist(KRWorld.V(ev.start.p), pp) < 10f)
                    Prompt = Heat == 0 ? "ENTER  -  start " + ev.name : "Lose the police before racing";
            foreach (var t in Data.traps)
            {
                var c = KRWorld.V(t.p);
                float yr = t.yaw * Mathf.Deg2Rad;
                var f = new Vector3(Mathf.Sin(yr), 0f, Mathf.Cos(yr));
                var r = new Vector3(f.z, 0f, -f.x);
                var rel = pp - c;
                float along = Vector3.Dot(rel, f), side = Vector3.Dot(rel, r);
                float prev = _trapPrev.TryGetValue(t.name, out float pv) ? pv : along;
                _trapPrev[t.name] = along;
                if (Mathf.Sign(prev) != Mathf.Sign(along) && Mathf.Abs(side) < t.w * 0.5f + 1.5f && Mathf.Abs(prev - along) < 10f)
                {
                    float kmh = Player.Kmh;
                    _trapBest.TryGetValue(t.name, out float best);
                    bool nb = kmh > best;
                    if (nb) _trapBest[t.name] = kmh;
                    Flash($"SPEED TRAP  {(int)kmh} KM/H", new Color(0.4f, 0.8f, 1f), 2f, t.name + (nb ? "  -  new best" : $"  -  best {(int)best}"));
                    AddSkill("SPEED TRAP", kmh * 2f, new Color(0.4f, 0.8f, 1f));
                }
            }
        }

        void OnStartPressed()
        {
            if (Mode == GameMode.Results) { EndEvent(); return; }
            if (Mode != GameMode.Free || Heat > 0) return;
            foreach (var ev in Data.events)
                if (FlatDist(KRWorld.V(ev.start.p), Player.transform.position) < 10f) { StartEvent(ev); return; }
        }

        void StartEvent(KREvent ev)
        {
            Event = ev;
            Mode = GameMode.Countdown;
            Countdown = 3.5f;
            RaceTime = 0f;
            Prompt = "";
            BankChain();
            var grid = ev.grid;
            var line = KRWorld.Points(ev.line);
            Player.Teleport(KRWorld.V(grid[0].p) + Vector3.up * 0.5f, KRWorld.Rot(grid[0].yaw));
            Player.ControlsEnabled = false;
            Player.Boost = 0.5f;
            Cam.Snap();
            Racers.Clear();
            Racers.Add(new Racer { Car = Player, Name = "YOU" });
            var rp = Data.paints.rival;
            string[] names = { "Bheeman", "Kuttan", "Tintu" };
            float[] lanes = { -2.5f, 2.5f, 0f };
            for (int k = 1; k < Mathf.Min(4, grid.Length); k++)
            {
                var col = new Color(rp[(k - 1) * 3], rp[(k - 1) * 3 + 1], rp[(k - 1) * 3 + 2]);
                var rc = MakeCar("coupe", col, "rival", KRWorld.V(grid[k].p) + Vector3.up * 0.5f, KRWorld.Rot(grid[k].yaw));
                rc.ControlsEnabled = false;
                var ai = new KRAIDriver { Car = rc, Graph = Graph, LaneOffset = lanes[k - 1], Cruise = T.maxSpeed, CornerSpeed = 19f };
                ai.SetPath(line, ev.closed);
                ai.Idx = 0;
                Rivals.Add(rc);
                _ai[rc] = ai;
                Racers.Add(new Racer { Car = rc, Name = names[k - 1] });
            }
            PlaceGate();
        }

        void UpdateCountdown(float dt)
        {
            Countdown -= dt;
            if (Countdown > 0f) return;
            Mode = GameMode.Race;
            foreach (var r in Racers) r.Car.ControlsEnabled = true;
            Flash("GO!", new Color(1f, 0.75f, 0.3f), 0.8f);
        }

        float Progress(Racer r)
        {
            var cps = Event.checkpoints;
            int n = cps.Length;
            var nxt = KRWorld.V(cps[Mathf.Min(r.Cp, n - 1)].p);
            var prev = r.Cp > 0 ? KRWorld.V(cps[r.Cp - 1].p) : KRWorld.V(Event.grid[0].p);
            float seg = Mathf.Max(1f, Vector3.Distance(prev, nxt));
            float d = Vector3.Distance(r.Car.transform.position, nxt);
            return r.Lap * n + r.Cp + (1f - Mathf.Clamp01(d / seg)) + (r.Done ? 1000f : 0f);
        }

        public int PlayerPosition()
        {
            if (Racers.Count == 0) return 1;
            var me = Racers[0];
            float mine = Progress(me);
            int pos = 1;
            for (int k = 1; k < Racers.Count; k++)
            {
                var r = Racers[k];
                if (r.Done && !me.Done) pos++;
                else if (r.Done && me.Done && r.Time < me.Time) pos++;
                else if (!r.Done && Progress(r) > mine) pos++;
            }
            return pos;
        }

        public bool NextCheckpointPos(out Vector3 p)
        {
            p = Vector3.zero;
            if (Racers.Count == 0 || Event == null) return false;
            var cps = Event.checkpoints;
            p = KRWorld.V(cps[Mathf.Min(Racers[0].Cp, cps.Length - 1)].p);
            return true;
        }

        void UpdateRace(float dt)
        {
            RaceTime += dt;
            var cps = Event.checkpoints;
            float mine = Progress(Racers[0]);
            foreach (var r in Racers)
            {
                if (r.Done) continue;
                var car = r.Car;
                var cp = cps[r.Cp];
                if (FlatDist(KRWorld.V(cp.p), car.transform.position) < cp.w * 0.5f + 3f)
                {
                    r.Cp++;
                    if (r.Cp >= cps.Length)
                    {
                        r.Cp = 0;
                        r.Lap++;
                        if (Event.kind != "circuit" || r.Lap >= Event.laps)
                        {
                            r.Done = true;
                            r.Time = RaceTime;
                            r.Cp = cps.Length - 1;
                            if (car == Player) { FinishRace(); return; }
                        }
                        else if (car == Player)
                        {
                            Flash(r.Lap == Event.laps - 1 ? "FINAL LAP" : $"LAP {r.Lap + 1}", new Color(1f, 0.75f, 0.3f), 1.5f);
                        }
                    }
                    if (car == Player) PlaceGate();
                }
                if (car != Player)
                {
                    // rubber band so the race stays close
                    float diff = mine - Progress(r);
                    car.SpeedMult = Mathf.Clamp(1f + diff * 0.05f, 0.88f, 1.2f);
                    var ai = _ai[car];
                    if (ai.StuckTooLong || car.transform.position.y < -1f)
                    {
                        ai.ClearStuck();
                        var back = cps[Mathf.Max(r.Cp - 1, 0)];
                        car.Teleport(KRWorld.V(back.p) + Vector3.up * 0.6f, KRWorld.Rot(back.yaw));
                    }
                }
            }
        }

        void PlaceGate()
        {
            var cps = Event.checkpoints;
            var cp = cps[Mathf.Min(Racers[0].Cp, cps.Length - 1)];
            _gate.SetActive(true);
            _gate.transform.SetPositionAndRotation(KRWorld.V(cp.p), KRWorld.Rot(cp.yaw));
            KRWorld.SizeGate(_gate, cp.w);
        }

        void FinishRace()
        {
            Mode = GameMode.Results;
            _resultsT = 8f;
            _gate.SetActive(false);
            Player.ControlsEnabled = false;
            Results.Clear();
            foreach (var r in Racers) Results.Add(new ResultRow { Name = r.Name, Time = r.Done ? r.Time : 0f, Prog = Progress(r) });
            Results.Sort((a, b) =>
            {
                if (a.Time > 0f && b.Time > 0f) return a.Time.CompareTo(b.Time);
                if (a.Time > 0f || b.Time > 0f) return a.Time > 0f ? -1 : 1;
                return b.Prog.CompareTo(a.Prog);
            });
            int place = Results.FindIndex(r => r.Name == "YOU") + 1;
            int reward = new[] { 5000, 2500, 1000, 250 }[place - 1];
            Score += reward;
            Flash(new[] { "1ST", "2ND", "3RD", "4TH" }[place - 1] + " PLACE", new Color(1f, 0.8f, 0.3f), 3f, "+" + KRHud.Fmt(reward));
        }

        void EndEvent()
        {
            Mode = GameMode.Free;
            Results.Clear();
            _gate.SetActive(false);
            Player.ControlsEnabled = true;
            foreach (var rc in Rivals) { _ai.Remove(rc); Destroy(rc.gameObject); }
            Rivals.Clear();
            Racers.Clear();
            Event = null;
        }

        // ------------------------------------------------------------------
        // police
        // ------------------------------------------------------------------

        void StartPursuit(string reason)
        {
            Heat = 1;
            PursuitTime = 0f;
            Bounty = 500f;
            EscapeMeter = 0f;
            BustMeter = 0f;
            Flash("PURSUIT", new Color(1f, 0.3f, 0.25f), 2.5f, reason);
            foreach (var c in Cops)
            {
                if (c.Disabled) continue;
                var ai = _ai[c];
                ai.Mode = "chase";
                ai.Target = Player;
                c.SirenOn = true;
            }
        }

        void UpdatePursuit(float dt)
        {
            var pp = Player.transform.position;
            // clear away knocked-out police cars once nobody is looking
            foreach (var c in new List<KRCar>(Cops))
                if (c.Disabled && _clock - _copInfo[c].DisabledAt > 6f && !Seen(c.transform.position)) RemoveCop(c);
            float nearest = float.MaxValue;
            foreach (var c in Cops) if (!c.Disabled) nearest = Mathf.Min(nearest, Vector3.Distance(c.transform.position, pp));
            Audio.SirenLevel = Heat > 0 ? Mathf.Clamp01(1f - nearest / 160f) : 0f;
            if (Heat == 0)
            {
                if (Mode != GameMode.Free) return;
                foreach (var c in Cops)
                {
                    if (c.Disabled) continue;
                    float d = Vector3.Distance(c.transform.position, pp);
                    if (d < 45f && Player.Kmh > 125f && Los(c.transform.position, pp))
                    {
                        StartPursuit($"SPEEDING  {(int)Player.Kmh} KM/H");
                        return;
                    }
                }
                // keep two patrol cars around
                if (Cops.Count < 2)
                    foreach (var path in Data.paths)
                        if (path.kind == "patrol" && Cops.Count < 2) SpawnCopOnPath(path);
                return;
            }
            PursuitTime += dt;
            Bounty += Heat * 30f * dt;
            if (Heat < 3 && PursuitTime > Heat * 45f)
            {
                Heat++;
                Flash("HEAT LEVEL " + Heat, new Color(1f, 0.4f, 0.3f), 1.8f);
            }
            int active = 0;
            foreach (var c in Cops) if (!c.Disabled) active++;
            if (active < Heat + 1) SpawnChasingCop();
            bool seen = false, close = false;
            foreach (var c in Cops)
            {
                if (c.Disabled) continue;
                float d = Vector3.Distance(c.transform.position, pp);
                if (d < 75f || (d < 170f && Los(c.transform.position, pp))) seen = true;
                if (d < 10f) close = true;
                var ai = _ai[c];
                if ((d > 320f || ai.StuckTooLong) && !Seen(c.transform.position))
                {
                    ai.ClearStuck();
                    int node = Graph.SpawnNode(pp, 130f, 220f, -Player.transform.forward);
                    var p = Graph.Nodes[node];
                    var dir = pp - p;
                    dir.y = 0f;
                    c.Teleport(p + Vector3.up * 0.6f, Quaternion.LookRotation(dir.normalized));
                }
            }
            if (close && Player.Kmh < 15f) BustMeter += dt / 2.5f;
            else BustMeter = Mathf.Max(0f, BustMeter - dt * 0.8f);
            EscapeMeter = Mathf.Clamp01(EscapeMeter + (!seen ? dt / 9f : -dt * 0.6f));
            if (BustMeter >= 1f) Busted();
            else if (EscapeMeter >= 1f) Escaped();
        }

        void Busted()
        {
            Flash("BUSTED", new Color(1f, 0.25f, 0.2f), 3.5f, "Bounty lost");
            BreakChain("BUSTED");
            EndPursuit();
            var sp = Data.spawn;
            Player.Teleport(KRWorld.V(sp.p) + Vector3.up * 0.6f, KRWorld.Rot(sp.yaw));
            Cam.Snap();
        }

        void Escaped()
        {
            int b = (int)Bounty;
            Score += b;
            Flash("ESCAPED", new Color(0.4f, 1f, 0.5f), 3f, "Bounty +" + KRHud.Fmt(b));
            EndPursuit();
        }

        void EndPursuit()
        {
            Heat = 0;
            BustMeter = 0f;
            EscapeMeter = 0f;
            Bounty = 0f;
            foreach (var c in new List<KRCar>(Cops))
            {
                var info = _copInfo[c];
                if (info.Extra) { RemoveCop(c); continue; }
                c.SirenOn = false;
                var ai = _ai[c];
                ai.Mode = "path";
                ai.SetPath(info.PatrolPath, true);
            }
        }

        void RemoveCop(KRCar c)
        {
            Cops.Remove(c);
            _ai.Remove(c);
            _copInfo.Remove(c);
            Destroy(c.gameObject);
        }

        static bool Los(Vector3 a, Vector3 b) =>
            !Physics.Linecast(a + Vector3.up * 1.3f, b + Vector3.up * 1.3f, KRWorld.MaskWorld, QueryTriggerInteraction.Ignore);

        bool Seen(Vector3 p) => !Cam.IsBehind(p) && Vector3.Distance(Cam.transform.position, p) < 200f;

        // ------------------------------------------------------------------
        // water, flips, resets
        // ------------------------------------------------------------------

        void UpdateHazards(float dt)
        {
            if (Player.transform.position.y < -0.9f)
            {
                _waterT += dt;
                if (_waterT > 0.8f)
                {
                    _waterT = 0f;
                    Flash("SPLASH!", new Color(0.4f, 0.8f, 1f), 1.5f);
                    BreakChain("SPLASH");
                    ResetPlayer();
                }
            }
            else _waterT = 0f;
            if (Player.transform.up.y < 0.3f && Mathf.Abs(Player.FwdSpeed) < 3f)
            {
                _flipT += dt;
                if (_flipT > 1.6f) { _flipT = 0f; ResetPlayer(); }
            }
            else _flipT = 0f;
        }

        void ResetPlayer()
        {
            if (Mode == GameMode.Race && Racers.Count > 0)
            {
                var cps = Event.checkpoints;
                var r = Racers[0];
                if (r.Cp > 0) Player.Teleport(KRWorld.V(cps[r.Cp - 1].p) + Vector3.up * 0.6f, KRWorld.Rot(cps[r.Cp - 1].yaw));
                else Player.Teleport(KRWorld.V(Event.grid[0].p) + Vector3.up * 0.6f, KRWorld.Rot(Event.grid[0].yaw));
            }
            else
            {
                Graph.RoadPoseNear(Player.transform.position, out var p, out var rot);
                Player.Teleport(p, rot);
            }
            Cam.Snap();
        }
    }
}
