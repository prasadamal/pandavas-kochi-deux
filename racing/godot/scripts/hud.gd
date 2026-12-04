class_name Hud
extends Control
## Everything on screen is drawn here with _draw(): speedometer, boost, skill chain,
## minimap, pursuit meters, race info and messages.

var game  # main.gd

var _font: Font
var _road_lines: Array = []    # [PackedVector2Array, width, closed]


func _ready() -> void:
	set_anchors_preset(Control.PRESET_FULL_RECT)
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	_font = ThemeDB.fallback_font
	for m in game.data.minimap:
		var pv: Array = m.pts
		var pts := PackedVector2Array()
		for k in range(0, pv.size(), 3):
			pts.append(Vector2(pv[k], pv[k + 2]))
		_road_lines.append([pts, float(m.w), bool(m.closed)])


func _process(_d: float) -> void:
	queue_redraw()


func _text(pos: Vector2, s: String, size: int, col: Color, align := HORIZONTAL_ALIGNMENT_LEFT, width := -1.0) -> void:
	draw_string_outline(_font, pos, s, align, width, size, maxi(3, size / 6), Color(0, 0, 0, 0.75 * col.a))
	draw_string(_font, pos, s, align, width, size, col)


func _draw() -> void:
	var sz := get_viewport_rect().size
	if game == null or game.player == null or sz.y < 100.0:
		return
	var sc := sz.y / 900.0
	var car: Car = game.player
	_draw_speedo(Vector2(sz.x - 170 * sc, sz.y - 150 * sc), sc, car)
	_draw_chain(sc)
	_draw_minimap(Vector2(sz.x - 250 * sc, 24 * sc), 226 * sc, car)
	_draw_pursuit(Vector2(sz.x - 250 * sc, 262 * sc), sc)
	_draw_race(sc)
	_draw_messages(sc)
	if game.help_visible:
		_draw_help(sc)
	_text(Vector2(12 * sc, sz.y - 10 * sc), "%d FPS   H: help" % Engine.get_frames_per_second(), int(13 * sc), Color(1, 1, 1, 0.55))


func _draw_speedo(c: Vector2, sc: float, car: Car) -> void:
	var r := 105.0 * sc
	draw_circle(c, r + 8 * sc, Color(0.04, 0.03, 0.03, 0.55))
	var a0 := deg_to_rad(135.0)
	var a1 := deg_to_rad(405.0)
	draw_arc(c, r, a0, a1, 64, Color(1, 1, 1, 0.18), 8 * sc, true)
	var kmh: float = car.kmh()
	var t := clampf(kmh / 320.0, 0.0, 1.0)
	var col := Color(1.0, 0.55, 0.15).lerp(Color(1.0, 0.2, 0.15), t)
	draw_arc(c, r, a0, a0 + (a1 - a0) * t, 64, col, 8 * sc, true)
	for k in 9:
		var a := a0 + (a1 - a0) * k / 8.0
		var d := Vector2(cos(a), sin(a))
		draw_line(c + d * (r - 14 * sc), c + d * (r - 4 * sc), Color(1, 1, 1, 0.6), 2 * sc)
	_text(c + Vector2(-80 * sc, 12 * sc), "%d" % int(kmh), int(52 * sc), Color.WHITE, HORIZONTAL_ALIGNMENT_CENTER, 160 * sc)
	_text(c + Vector2(-80 * sc, 36 * sc), "KM/H", int(14 * sc), Color(1, 1, 1, 0.7), HORIZONTAL_ALIGNMENT_CENTER, 160 * sc)
	var gear := "R" if car.fwd_speed < -1.0 else str(game.audio.gear) if game.audio else "1"
	_text(c + Vector2(-80 * sc, -30 * sc), gear, int(22 * sc), Color(1, 0.8, 0.4), HORIZONTAL_ALIGNMENT_CENTER, 160 * sc)
	# boost bar
	var bw := 190.0 * sc
	var bp := c + Vector2(-bw * 0.5, r + 22 * sc)
	draw_rect(Rect2(bp, Vector2(bw, 12 * sc)), Color(0, 0, 0, 0.55))
	var bc := Color(0.3, 0.7, 1.0) if not car.boosting else Color(0.6, 0.9, 1.0)
	draw_rect(Rect2(bp, Vector2(bw * car.boost, 12 * sc)), bc)
	_text(bp + Vector2(0, -4 * sc), "BOOST", int(12 * sc), Color(0.6, 0.85, 1.0))


func _draw_chain(sc: float) -> void:
	var p := Vector2(24 * sc, 44 * sc)
	_text(p, "SCORE  %s" % _fmt(game.score), int(26 * sc), Color.WHITE)
	if game.chain_count > 0:
		var s := "%s  x%.2f" % [_fmt(int(game.chain_pts)), game.chain_mult]
		_text(p + Vector2(0, 38 * sc), s, int(30 * sc), Color(1.0, 0.8, 0.3))
		draw_rect(Rect2(p + Vector2(0, 48 * sc), Vector2(220 * sc, 5 * sc)), Color(0, 0, 0, 0.5))
		draw_rect(Rect2(p + Vector2(0, 48 * sc), Vector2(220 * sc * clampf(game.chain_timer / 4.0, 0, 1), 5 * sc)), Color(1.0, 0.8, 0.3))
	var y := 92.0
	for pop in game.popups:
		var a := clampf(pop.t / 0.5, 0.0, 1.0)
		var c: Color = pop.col
		c.a = a
		_text(p + Vector2(0, y * sc), pop.text, int(20 * sc), c)
		y += 26.0
	if game.player.drifting and game.drift_acc > 5.0:
		var vs := get_viewport_rect().size
		_text(Vector2(vs.x * 0.5 - 150 * sc, vs.y - 130 * sc), "DRIFT  %d" % int(game.drift_acc), int(28 * sc),
			Color(1.0, 0.6, 0.2), HORIZONTAL_ALIGNMENT_CENTER, 300 * sc)


func _fmt(n: int) -> String:
	var s := str(absi(n))
	var out := ""
	while s.length() > 3:
		out = "," + s.substr(s.length() - 3) + out
		s = s.substr(0, s.length() - 3)
	return ("-" if n < 0 else "") + s + out


func _clip(a: Vector2, b: Vector2, lo: Vector2, hi: Vector2) -> Array:
	# Liang-Barsky segment clipping to a rectangle; returns [] if outside.
	var t0 := 0.0
	var t1 := 1.0
	var d := b - a
	var p := [-d.x, d.x, -d.y, d.y]
	var q := [a.x - lo.x, hi.x - a.x, a.y - lo.y, hi.y - a.y]
	for i in 4:
		if absf(p[i]) < 1e-9:
			if q[i] < 0:
				return []
		else:
			var t: float = q[i] / p[i]
			if p[i] < 0:
				t0 = maxf(t0, t)
			else:
				t1 = minf(t1, t)
	if t0 > t1:
		return []
	return [a + d * t0, a + d * t1]


func _draw_minimap(o: Vector2, w: float, car: Car) -> void:
	var lo := o
	var hi := o + Vector2(w, w)
	var centre := o + Vector2(w, w) * 0.5
	draw_rect(Rect2(o - Vector2(4, 4), Vector2(w + 8, w + 8)), Color(0.02, 0.02, 0.03, 0.6))
	var msc := w / 420.0               # 420 m shown across the map
	var pp := car.global_position
	var f := -car.global_transform.basis.z
	var yaw := atan2(f.x, -f.z)        # compass heading of the car
	var rot := -yaw
	var cr := cos(rot)
	var sr := sin(rot)
	var to_map := func(x: float, z: float) -> Vector2:
		var dx := (x - pp.x) * msc
		var dz := (z - pp.z) * msc
		return centre + Vector2(dx * cr - dz * sr, dx * sr + dz * cr)
	for rl in _road_lines:
		var pts: PackedVector2Array = rl[0]
		var lw := maxf(2.0, rl[1] * msc)
		var n := pts.size()
		var segs := n if rl[2] else n - 1
		for k in segs:
			var a: Vector2 = to_map.call(pts[k].x, pts[k].y)
			var b: Vector2 = to_map.call(pts[(k + 1) % n].x, pts[(k + 1) % n].y)
			var cl := _clip(a, b, lo, hi)
			if cl.size() == 2:
				draw_line(cl[0], cl[1], Color(0.75, 0.75, 0.8, 0.8), lw)
	var blink := int(Time.get_ticks_msec() / 250) % 2 == 0
	for ev in game.data.events:
		var m: Vector2 = to_map.call(ev.start.p[0], ev.start.p[2])
		if Rect2(lo, hi - lo).has_point(m):
			draw_circle(m, 6, Color(1.0, 0.55, 0.15))
	for t in game.data.traps:
		var m2: Vector2 = to_map.call(t.p[0], t.p[2])
		if Rect2(lo, hi - lo).has_point(m2):
			draw_circle(m2, 4, Color(0.3, 0.7, 1.0))
	for cop in game.cops:
		var m3: Vector2 = to_map.call(cop.global_position.x, cop.global_position.z)
		if Rect2(lo, hi - lo).has_point(m3):
			draw_circle(m3, 5, (Color(1, 0.15, 0.1) if blink else Color(0.2, 0.4, 1.0)) if game.heat > 0 else Color(0.6, 0.6, 1.0))
	for r in game.rivals:
		var m4: Vector2 = to_map.call(r.global_position.x, r.global_position.z)
		if Rect2(lo, hi - lo).has_point(m4):
			draw_circle(m4, 5, Color(1.0, 0.85, 0.1))
	if game.mode == game.Mode.RACE or game.mode == game.Mode.COUNTDOWN:
		var cp = game.next_checkpoint_pos()
		if cp != null:
			var m5: Vector2 = to_map.call(cp.x, cp.z)
			var cl2 := _clip(centre, m5, lo, hi)
			if cl2.size() == 2:
				draw_circle(cl2[1], 7, Color(1.0, 0.55, 0.15))
	# player arrow (map rotates with the car, so it always points up)
	var arrow := PackedVector2Array([centre + Vector2(0, -9), centre + Vector2(6, 7), centre + Vector2(-6, 7)])
	draw_colored_polygon(arrow, Color(1, 0.25, 0.15))
	draw_rect(Rect2(o, Vector2(w, w)), Color(1, 1, 1, 0.35), false, 1.5)
	_text(Vector2(centre.x - 4, o.y + 14), "N" if absf(rot) < 0.4 else "", 12, Color.WHITE)


func _draw_pursuit(o: Vector2, sc: float) -> void:
	if game.heat <= 0:
		return
	var blink := int(Time.get_ticks_msec() / 300) % 2 == 0
	_text(o + Vector2(0, 18 * sc), "PURSUIT", int(20 * sc), Color(1, 0.25, 0.2) if blink else Color(0.35, 0.55, 1.0))
	for k in 3:
		var c := Color(1, 0.8, 0.2) if k < game.heat else Color(1, 1, 1, 0.25)
		_star(o + Vector2(140 * sc + k * 28 * sc, 10 * sc), 10 * sc, c)
	_text(o + Vector2(0, 44 * sc), "BOUNTY  %s" % _fmt(int(game.bounty)), int(16 * sc), Color.WHITE)
	var bw := 226.0 * sc
	draw_rect(Rect2(o + Vector2(0, 54 * sc), Vector2(bw, 8 * sc)), Color(0, 0, 0, 0.5))
	draw_rect(Rect2(o + Vector2(0, 54 * sc), Vector2(bw * game.escape_meter, 8 * sc)), Color(0.3, 0.9, 0.4))
	_text(o + Vector2(0, 76 * sc), "EVADE", int(12 * sc), Color(0.6, 1.0, 0.6))
	if game.bust_meter > 0.01:
		draw_rect(Rect2(o + Vector2(0, 82 * sc), Vector2(bw, 8 * sc)), Color(0, 0, 0, 0.5))
		draw_rect(Rect2(o + Vector2(0, 82 * sc), Vector2(bw * game.bust_meter, 8 * sc)), Color(1, 0.2, 0.15))
		_text(o + Vector2(0, 104 * sc), "BUSTED", int(12 * sc), Color(1, 0.5, 0.4))


func _star(c: Vector2, r: float, col: Color) -> void:
	var pts := PackedVector2Array()
	for k in 10:
		var a := -PI / 2 + k * PI / 5
		var rr := r if k % 2 == 0 else r * 0.45
		pts.append(c + Vector2(cos(a), sin(a)) * rr)
	draw_colored_polygon(pts, col)


func _draw_race(sc: float) -> void:
	var sz := get_viewport_rect().size
	if game.prompt != "":
		_text(Vector2(sz.x * 0.5 - 300 * sc, sz.y - 70 * sc), game.prompt, int(24 * sc), Color(1, 0.85, 0.5), HORIZONTAL_ALIGNMENT_CENTER, 600 * sc)
	if game.mode == game.Mode.FREE:
		return
	var ev: Dictionary = game.event
	var p := Vector2(24 * sc, sz.y - 150 * sc)
	draw_rect(Rect2(p - Vector2(10, 34) * sc, Vector2(300, 140) * sc), Color(0, 0, 0, 0.45))
	_text(p, String(ev.name).to_upper(), int(20 * sc), Color(1, 0.6, 0.2))
	var me: Dictionary = game.racers[0]
	_text(p + Vector2(0, 40 * sc), "POS  %d / %d" % [game.player_position(), game.racers.size()], int(30 * sc), Color.WHITE)
	if ev.kind == "circuit":
		_text(p + Vector2(0, 72 * sc), "LAP  %d / %d" % [mini(me.lap + 1, int(ev.laps)), int(ev.laps)], int(22 * sc), Color.WHITE)
	_text(p + Vector2(0, 98 * sc), "TIME  %s" % _time(game.race_time), int(20 * sc), Color(1, 1, 1, 0.85))
	if game.mode == game.Mode.COUNTDOWN:
		var n := int(ceil(game.countdown))
		var s := str(n) if n > 0 else "GO!"
		_text(Vector2(0, sz.y * 0.42), s, int(110 * sc), Color(1, 0.75, 0.3), HORIZONTAL_ALIGNMENT_CENTER, sz.x)
	if game.mode == game.Mode.RESULTS:
		var r := Rect2(Vector2(sz.x * 0.5 - 260 * sc, sz.y * 0.25), Vector2(520, 60 + 44 * game.results.size()) * sc)
		draw_rect(r, Color(0.05, 0.03, 0.02, 0.82))
		_text(r.position + Vector2(0, 44 * sc), "RESULTS", int(34 * sc), Color(1, 0.6, 0.2), HORIZONTAL_ALIGNMENT_CENTER, r.size.x)
		var y := 92.0
		for k in game.results.size():
			var row: Dictionary = game.results[k]
			var col := Color(1, 0.85, 0.3) if row.name == "YOU" else Color.WHITE
			_text(r.position + Vector2(40 * sc, y * sc), "%d.  %s" % [k + 1, row.name], int(24 * sc), col)
			_text(r.position + Vector2(300 * sc, y * sc), _time(row.time) if row.time > 0 else "--", int(24 * sc), col)
			y += 44.0


func _time(t: float) -> String:
	return "%d:%05.2f" % [int(t / 60.0), fmod(t, 60.0)]


func _draw_messages(sc: float) -> void:
	var vs := get_viewport_rect().size
	if game.message_t > 0.0 and game.message != "":
		var a := clampf(game.message_t / 0.4, 0.0, 1.0)
		var c: Color = game.message_col
		c.a = a
		_text(Vector2(0, vs.y * 0.22), game.message, int(54 * sc), c, HORIZONTAL_ALIGNMENT_CENTER, vs.x)
		if game.sub_message != "":
			_text(Vector2(0, vs.y * 0.22 + 44 * sc), game.sub_message, int(24 * sc), Color(1, 1, 1, a), HORIZONTAL_ALIGNMENT_CENTER, vs.x)


func _draw_help(sc: float) -> void:
	var lines := [
		"KOCHI RUSH  -  Godot 4 prototype",
		"W / Up  accelerate      S / Down  brake, reverse",
		"A D / Left Right  steer      SPACE  handbrake (drift)",
		"SHIFT  boost      C  camera      R  reset car",
		"ENTER  start an event at an orange marker",
		"P  pause      H  hide this help",
		"Drift, near-miss traffic, jump and smash for boost.",
		"Speed past the police to start a pursuit.",
	]
	var r := Rect2(Vector2(24, 210) * sc, Vector2(470, 30 + lines.size() * 26) * sc)
	draw_rect(r, Color(0.03, 0.02, 0.02, 0.6))
	var y := 34.0
	for k in lines.size():
		_text(r.position + Vector2(14, y) * sc, lines[k], int((20 if k == 0 else 15) * sc), Color(1, 0.7, 0.35) if k == 0 else Color.WHITE)
		y += 26.0
