// Kochi Rush (Unity prototype) - the HUD, drawn with IMGUI and a few generated textures:
// speedometer, boost, skill chain, rotating minimap, pursuit meters, race info and messages.
using System;
using System.Collections.Generic;
using UnityEngine;

namespace KochiRush
{
    public class KRHud : MonoBehaviour
    {
        public KRGame Game;

        Texture2D _white, _disc, _tri, _star;
        readonly Dictionary<int, GUIStyle> _styles = new Dictionary<int, GUIStyle>();
        readonly List<(Vector2[] pts, float w, bool closed)> _roads = new List<(Vector2[], float, bool)>();
        float _fps = 60f;

        void Start()
        {
            _white = Texture2D.whiteTexture;
            _disc = MaskTex(64, (x, y) => (x - 0.5f) * (x - 0.5f) + (y - 0.5f) * (y - 0.5f) < 0.25f);
            var tri = new[] { new Vector2(0.5f, 0.02f), new Vector2(0.95f, 0.98f), new Vector2(0.05f, 0.98f) };
            _tri = MaskTex(64, (x, y) => InPoly(tri, x, y));
            var star = new Vector2[10];
            for (int k = 0; k < 10; k++)
            {
                float a = -Mathf.PI / 2f + k * Mathf.PI / 5f;
                float rr = k % 2 == 0 ? 0.5f : 0.22f;
                star[k] = new Vector2(0.5f + Mathf.Cos(a) * rr, 0.53f + Mathf.Sin(a) * rr);
            }
            _star = MaskTex(64, (x, y) => InPoly(star, x, y));
            // minimap lines stay in the file's frame (x east, z south) so screen y points south
            foreach (var m in Game.Data.minimap)
            {
                var pts = new Vector2[m.pts.Length / 3];
                for (int k = 0; k < pts.Length; k++) pts[k] = new Vector2(m.pts[k * 3], m.pts[k * 3 + 2]);
                _roads.Add((pts, m.w, m.closed));
            }
        }

        static bool InPoly(Vector2[] p, float x, float y)
        {
            bool inside = false;
            for (int i = 0, j = p.Length - 1; i < p.Length; j = i++)
                if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x)
                    inside = !inside;
            return inside;
        }

        static Texture2D MaskTex(int n, Func<float, float, bool> inside)
        {
            var tex = new Texture2D(n, n, TextureFormat.RGBA32, false) { wrapMode = TextureWrapMode.Clamp, filterMode = FilterMode.Bilinear };
            var px = new Color32[n * n];
            for (int y = 0; y < n; y++)
                for (int x = 0; x < n; x++)
                {
                    int hits = 0;
                    for (int sy = 0; sy < 4; sy++)
                        for (int sx = 0; sx < 4; sx++)
                            if (inside((x + (sx + 0.5f) / 4f) / n, (y + (sy + 0.5f) / 4f) / n)) hits++;
                    // texture rows go bottom-up; GUI draws them top-down
                    px[(n - 1 - y) * n + x] = new Color32(255, 255, 255, (byte)(hits * 255 / 16));
                }
            tex.SetPixels32(px);
            tex.Apply();
            return tex;
        }

        void Update()
        {
            if (Time.unscaledDeltaTime > 0f) _fps = Mathf.Lerp(_fps, 1f / Time.unscaledDeltaTime, 0.05f);
        }

        // ---- drawing helpers (GUI space: origin top-left, y down) ----

        GUIStyle Style(int size)
        {
            if (!_styles.TryGetValue(size, out var s))
            {
                s = new GUIStyle(GUI.skin.label) { fontSize = size, fontStyle = FontStyle.Bold, wordWrap = false, clipping = TextClipping.Overflow };
                s.normal.textColor = Color.white;
                _styles[size] = s;
            }
            return s;
        }

        /// <summary>Text with an outline; pos is the baseline start (as in the Godot HUD).</summary>
        void Text(Vector2 pos, string s, float size, Color col, bool center = false, float width = 0f)
        {
            int fs = Mathf.Max(8, Mathf.RoundToInt(size));
            var st = Style(fs);
            st.alignment = center ? TextAnchor.UpperCenter : TextAnchor.UpperLeft;
            var r = new Rect(pos.x, pos.y - fs * 1.08f, center ? width : 2000f, fs * 1.6f);
            var content = new GUIContent(s);
            float o = Mathf.Max(1f, fs / 16f);
            GUI.color = new Color(0f, 0f, 0f, 0.75f * col.a);
            for (int k = 0; k < 8; k++)
            {
                float a = k * Mathf.PI / 4f;
                GUI.Label(new Rect(r.x + Mathf.Cos(a) * o, r.y + Mathf.Sin(a) * o, r.width, r.height), content, st);
            }
            GUI.color = col;
            GUI.Label(r, content, st);
        }

        void Box(Rect r, Color c)
        {
            GUI.color = c;
            GUI.DrawTexture(r, _white);
        }

        void Circle(Vector2 c, float r, Color col)
        {
            GUI.color = col;
            GUI.DrawTexture(new Rect(c.x - r, c.y - r, r * 2f, r * 2f), _disc);
        }

        void Line(Vector2 a, Vector2 b, float w, Color col)
        {
            var d = b - a;
            float len = d.magnitude;
            if (len < 0.5f) return;
            var m = GUI.matrix;
            GUIUtility.RotateAroundPivot(Mathf.Atan2(d.y, d.x) * Mathf.Rad2Deg, a);
            GUI.color = col;
            GUI.DrawTexture(new Rect(a.x, a.y - w * 0.5f, len, w), _white);
            GUI.matrix = m;
        }

        void Frame(Rect r, Color c, float w)
        {
            Box(new Rect(r.x, r.y, r.width, w), c);
            Box(new Rect(r.x, r.yMax - w, r.width, w), c);
            Box(new Rect(r.x, r.y, w, r.height), c);
            Box(new Rect(r.xMax - w, r.y, w, r.height), c);
        }

        public static string Fmt(int n)
        {
            return n.ToString("N0", System.Globalization.CultureInfo.InvariantCulture);
        }

        static string FmtTime(float t) => string.Format(System.Globalization.CultureInfo.InvariantCulture, "{0}:{1:00.00}", (int)(t / 60f), t % 60f);

        void OnGUI()
        {
            if (Event.current.type != EventType.Repaint || Game == null || Game.Player == null) return;
            var sz = new Vector2(Screen.width, Screen.height);
            if (sz.y < 100f) return;
            float sc = sz.y / 900f;
            var car = Game.Player;
            DrawSpeedo(new Vector2(sz.x - 170f * sc, sz.y - 150f * sc), sc, car);
            DrawChain(sc, sz);
            DrawMinimap(new Vector2(sz.x - 250f * sc, 24f * sc), 226f * sc, car);
            DrawPursuit(new Vector2(sz.x - 250f * sc, 262f * sc), sc);
            DrawRace(sc, sz);
            DrawMessages(sc, sz);
            if (Game.HelpVisible) DrawHelp(sc);
            Text(new Vector2(12f * sc, sz.y - 10f * sc), $"{Mathf.RoundToInt(_fps)} FPS   H: help", 13f * sc, new Color(1f, 1f, 1f, 0.55f));
            GUI.color = Color.white;
        }

        void DrawSpeedo(Vector2 c, float sc, KRCar car)
        {
            float r = 105f * sc;
            Circle(c, r + 8f * sc, new Color(0.04f, 0.03f, 0.03f, 0.55f));
            float a0 = 135f * Mathf.Deg2Rad, a1 = 405f * Mathf.Deg2Rad;
            float kmh = car.Kmh;
            float t = Mathf.Clamp01(kmh / 320f);
            var col = Color.Lerp(new Color(1f, 0.55f, 0.15f), new Color(1f, 0.2f, 0.15f), t);
            const int N = 110;
            for (int k = 0; k <= N; k++)
            {
                float f = k / (float)N;
                float a = Mathf.Lerp(a0, a1, f);
                var p = c + new Vector2(Mathf.Cos(a), Mathf.Sin(a)) * r;
                Circle(p, 4f * sc, f <= t ? col : new Color(1f, 1f, 1f, 0.16f));
            }
            for (int k = 0; k < 9; k++)
            {
                float a = a0 + (a1 - a0) * k / 8f;
                var d = new Vector2(Mathf.Cos(a), Mathf.Sin(a));
                Line(c + d * (r - 16f * sc), c + d * (r - 7f * sc), 2f * sc, new Color(1f, 1f, 1f, 0.6f));
            }
            Text(c + new Vector2(-80f * sc, 12f * sc), ((int)kmh).ToString(), 52f * sc, Color.white, true, 160f * sc);
            Text(c + new Vector2(-80f * sc, 36f * sc), "KM/H", 14f * sc, new Color(1f, 1f, 1f, 0.7f), true, 160f * sc);
            string gear = car.FwdSpeed < -1f ? "R" : (Game.Audio != null ? Game.Audio.Gear.ToString() : "1");
            Text(c + new Vector2(-80f * sc, -30f * sc), gear, 22f * sc, new Color(1f, 0.8f, 0.4f), true, 160f * sc);
            float bw = 190f * sc;
            var bp = c + new Vector2(-bw * 0.5f, r + 22f * sc);
            Box(new Rect(bp.x, bp.y, bw, 12f * sc), new Color(0f, 0f, 0f, 0.55f));
            Box(new Rect(bp.x, bp.y, bw * car.Boost, 12f * sc), car.Boosting ? new Color(0.6f, 0.9f, 1f) : new Color(0.3f, 0.7f, 1f));
            Text(bp + new Vector2(0f, -4f * sc), "BOOST", 12f * sc, new Color(0.6f, 0.85f, 1f));
        }

        void DrawChain(float sc, Vector2 sz)
        {
            var p = new Vector2(24f * sc, 44f * sc);
            Text(p, "SCORE  " + Fmt(Game.Score), 26f * sc, Color.white);
            if (Game.ChainCount > 0)
            {
                Text(p + new Vector2(0f, 38f * sc), Fmt((int)Game.ChainPts) + "  x" + Game.ChainMult.ToString("0.00", System.Globalization.CultureInfo.InvariantCulture), 30f * sc, new Color(1f, 0.8f, 0.3f));
                Box(new Rect(p.x, p.y + 48f * sc, 220f * sc, 5f * sc), new Color(0f, 0f, 0f, 0.5f));
                Box(new Rect(p.x, p.y + 48f * sc, 220f * sc * Mathf.Clamp01(Game.ChainTimer / 4f), 5f * sc), new Color(1f, 0.8f, 0.3f));
            }
            float y = 92f;
            foreach (var pop in Game.Popups)
            {
                var c = pop.Col;
                c.a = Mathf.Clamp01(pop.T / 0.5f);
                Text(p + new Vector2(0f, y * sc), pop.Text, 20f * sc, c);
                y += 26f;
            }
            if (Game.Player.Drifting && Game.DriftAcc > 5f)
                Text(new Vector2(sz.x * 0.5f - 150f * sc, sz.y - 130f * sc), "DRIFT  " + (int)Game.DriftAcc, 28f * sc, new Color(1f, 0.6f, 0.2f), true, 300f * sc);
        }

        /// <summary>Liang-Barsky segment clipping to a rectangle; false if it is outside.</summary>
        static bool Clip(ref Vector2 a, ref Vector2 b, Vector2 lo, Vector2 hi)
        {
            float t0 = 0f, t1 = 1f;
            var d = b - a;
            float[] p = { -d.x, d.x, -d.y, d.y };
            float[] q = { a.x - lo.x, hi.x - a.x, a.y - lo.y, hi.y - a.y };
            for (int i = 0; i < 4; i++)
            {
                if (Mathf.Abs(p[i]) < 1e-9f)
                {
                    if (q[i] < 0f) return false;
                }
                else
                {
                    float t = q[i] / p[i];
                    if (p[i] < 0f) t0 = Mathf.Max(t0, t);
                    else t1 = Mathf.Min(t1, t);
                }
            }
            if (t0 > t1) return false;
            var a0 = a;
            a = a0 + d * t0;
            b = a0 + d * t1;
            return true;
        }

        void DrawMinimap(Vector2 o, float w, KRCar car)
        {
            var lo = o;
            var hi = o + new Vector2(w, w);
            var rect = new Rect(o.x, o.y, w, w);
            var centre = o + new Vector2(w, w) * 0.5f;
            Box(new Rect(o.x - 4f, o.y - 4f, w + 8f, w + 8f), new Color(0.02f, 0.02f, 0.03f, 0.6f));
            float msc = w / 420f;               // 420 m shown across the map
            var pp = car.transform.position;
            float ppx = pp.x, ppz = -pp.z;      // file frame
            var f = car.transform.forward;
            float yaw = Mathf.Atan2(f.x, f.z);  // compass heading
            float rot = -yaw, cr = Mathf.Cos(rot), sr = Mathf.Sin(rot);
            Vector2 ToMap(float x, float z)
            {
                float dx = (x - ppx) * msc, dz = (z - ppz) * msc;
                return centre + new Vector2(dx * cr - dz * sr, dx * sr + dz * cr);
            }
            var roadCol = new Color(0.75f, 0.75f, 0.8f, 0.8f);
            foreach (var rl in _roads)
            {
                float lw = Mathf.Max(2f, rl.w * msc);
                int n = rl.pts.Length;
                int segs = rl.closed ? n : n - 1;
                for (int k = 0; k < segs; k++)
                {
                    var a = ToMap(rl.pts[k].x, rl.pts[k].y);
                    var b = ToMap(rl.pts[(k + 1) % n].x, rl.pts[(k + 1) % n].y);
                    if (Clip(ref a, ref b, lo, hi)) Line(a, b, lw, roadCol);
                }
            }
            bool blink = (int)(Time.unscaledTime * 4f) % 2 == 0;
            foreach (var ev in Game.Data.events)
            {
                var m = ToMap(ev.start.p[0], ev.start.p[2]);
                if (rect.Contains(m)) Circle(m, 6f, new Color(1f, 0.55f, 0.15f));
            }
            foreach (var t in Game.Data.traps)
            {
                var m = ToMap(t.p[0], t.p[2]);
                if (rect.Contains(m)) Circle(m, 4f, new Color(0.3f, 0.7f, 1f));
            }
            foreach (var cop in Game.Cops)
            {
                var cp = cop.transform.position;
                var m = ToMap(cp.x, -cp.z);
                if (rect.Contains(m))
                    Circle(m, 5f, Game.Heat > 0 ? (blink ? new Color(1f, 0.15f, 0.1f) : new Color(0.2f, 0.4f, 1f)) : new Color(0.6f, 0.6f, 1f));
            }
            foreach (var rv in Game.Rivals)
            {
                var rp = rv.transform.position;
                var m = ToMap(rp.x, -rp.z);
                if (rect.Contains(m)) Circle(m, 5f, new Color(1f, 0.85f, 0.1f));
            }
            if (Game.Mode == KRGame.GameMode.Race || Game.Mode == KRGame.GameMode.Countdown)
            {
                if (Game.NextCheckpointPos(out var cpos))
                {
                    var a = centre;
                    var b = ToMap(cpos.x, -cpos.z);
                    if (Clip(ref a, ref b, lo, hi)) Circle(b, 7f, new Color(1f, 0.55f, 0.15f));
                }
            }
            // player arrow (the map turns with the car, so it always points up)
            GUI.color = new Color(1f, 0.25f, 0.15f);
            GUI.DrawTexture(new Rect(centre.x - 7f, centre.y - 9f, 14f, 17f), _tri);
            Frame(rect, new Color(1f, 1f, 1f, 0.35f), 1.5f);
        }

        void DrawPursuit(Vector2 o, float sc)
        {
            if (Game.Heat <= 0) return;
            bool blink = (int)(Time.unscaledTime * 3.3f) % 2 == 0;
            Text(o + new Vector2(0f, 18f * sc), "PURSUIT", 20f * sc, blink ? new Color(1f, 0.25f, 0.2f) : new Color(0.35f, 0.55f, 1f));
            for (int k = 0; k < 3; k++)
            {
                GUI.color = k < Game.Heat ? new Color(1f, 0.8f, 0.2f) : new Color(1f, 1f, 1f, 0.25f);
                float s = 22f * sc;
                GUI.DrawTexture(new Rect(o.x + 140f * sc + k * 28f * sc - s * 0.5f, o.y + 10f * sc - s * 0.5f, s, s), _star);
            }
            Text(o + new Vector2(0f, 44f * sc), "BOUNTY  " + Fmt((int)Game.Bounty), 16f * sc, Color.white);
            float bw = 226f * sc;
            Box(new Rect(o.x, o.y + 54f * sc, bw, 8f * sc), new Color(0f, 0f, 0f, 0.5f));
            Box(new Rect(o.x, o.y + 54f * sc, bw * Game.EscapeMeter, 8f * sc), new Color(0.3f, 0.9f, 0.4f));
            Text(o + new Vector2(0f, 76f * sc), "EVADE", 12f * sc, new Color(0.6f, 1f, 0.6f));
            if (Game.BustMeter > 0.01f)
            {
                Box(new Rect(o.x, o.y + 82f * sc, bw, 8f * sc), new Color(0f, 0f, 0f, 0.5f));
                Box(new Rect(o.x, o.y + 82f * sc, bw * Game.BustMeter, 8f * sc), new Color(1f, 0.2f, 0.15f));
                Text(o + new Vector2(0f, 104f * sc), "BUSTED", 12f * sc, new Color(1f, 0.5f, 0.4f));
            }
        }

        void DrawRace(float sc, Vector2 sz)
        {
            if (!string.IsNullOrEmpty(Game.Prompt))
                Text(new Vector2(sz.x * 0.5f - 300f * sc, sz.y - 70f * sc), Game.Prompt, 24f * sc, new Color(1f, 0.85f, 0.5f), true, 600f * sc);
            if (Game.Mode == KRGame.GameMode.Free || Game.Event == null || Game.Racers.Count == 0) return;
            var ev = Game.Event;
            var p = new Vector2(24f * sc, sz.y - 150f * sc);
            Box(new Rect(p.x - 10f * sc, p.y - 34f * sc, 300f * sc, 140f * sc), new Color(0f, 0f, 0f, 0.45f));
            Text(p, ev.name.ToUpperInvariant(), 20f * sc, new Color(1f, 0.6f, 0.2f));
            var me = Game.Racers[0];
            Text(p + new Vector2(0f, 40f * sc), $"POS  {Game.PlayerPosition()} / {Game.Racers.Count}", 30f * sc, Color.white);
            if (ev.kind == "circuit")
                Text(p + new Vector2(0f, 72f * sc), $"LAP  {Mathf.Min(me.Lap + 1, ev.laps)} / {ev.laps}", 22f * sc, Color.white);
            Text(p + new Vector2(0f, 98f * sc), "TIME  " + FmtTime(Game.RaceTime), 20f * sc, new Color(1f, 1f, 1f, 0.85f));
            if (Game.Mode == KRGame.GameMode.Countdown)
            {
                int n = Mathf.CeilToInt(Game.Countdown);
                Text(new Vector2(0f, sz.y * 0.42f), n > 0 ? n.ToString() : "GO!", 110f * sc, new Color(1f, 0.75f, 0.3f), true, sz.x);
            }
            if (Game.Mode == KRGame.GameMode.Results)
            {
                var r = new Rect(sz.x * 0.5f - 260f * sc, sz.y * 0.25f, 520f * sc, (60f + 44f * Game.Results.Count) * sc);
                Box(r, new Color(0.05f, 0.03f, 0.02f, 0.82f));
                Text(r.position + new Vector2(0f, 44f * sc), "RESULTS", 34f * sc, new Color(1f, 0.6f, 0.2f), true, r.width);
                float y = 92f;
                for (int k = 0; k < Game.Results.Count; k++)
                {
                    var row = Game.Results[k];
                    var col = row.Name == "YOU" ? new Color(1f, 0.85f, 0.3f) : Color.white;
                    Text(r.position + new Vector2(40f * sc, y * sc), $"{k + 1}.  {row.Name}", 24f * sc, col);
                    Text(r.position + new Vector2(300f * sc, y * sc), row.Time > 0f ? FmtTime(row.Time) : "--", 24f * sc, col);
                    y += 44f;
                }
            }
        }

        void DrawMessages(float sc, Vector2 sz)
        {
            if (Game.MessageT > 0f && !string.IsNullOrEmpty(Game.Message))
            {
                float a = Mathf.Clamp01(Game.MessageT / 0.4f);
                var c = Game.MessageCol;
                c.a = a;
                Text(new Vector2(0f, sz.y * 0.22f), Game.Message, 54f * sc, c, true, sz.x);
                if (!string.IsNullOrEmpty(Game.SubMessage))
                    Text(new Vector2(0f, sz.y * 0.22f + 44f * sc), Game.SubMessage, 24f * sc, new Color(1f, 1f, 1f, a), true, sz.x);
            }
        }

        static readonly string[] HelpLines =
        {
            "KOCHI RUSH  -  Unity 6 (URP) prototype",
            "W / Up  accelerate      S / Down  brake, reverse",
            "A D / Left Right  steer      SPACE  handbrake (drift)",
            "SHIFT  boost      C  camera      R  reset car",
            "ENTER  start an event at an orange marker",
            "P  pause      H  hide this help",
            "Drift, near-miss traffic, jump and smash for boost.",
            "Speed past the police to start a pursuit.",
        };

        void DrawHelp(float sc)
        {
            var r = new Rect(24f * sc, 210f * sc, 470f * sc, (30f + HelpLines.Length * 26f) * sc);
            Box(r, new Color(0.03f, 0.02f, 0.02f, 0.6f));
            float y = 34f;
            for (int k = 0; k < HelpLines.Length; k++)
            {
                Text(r.position + new Vector2(14f, y) * sc, HelpLines[k], (k == 0 ? 20f : 15f) * sc, k == 0 ? new Color(1f, 0.7f, 0.35f) : Color.white);
                y += 26f;
            }
        }
    }
}
