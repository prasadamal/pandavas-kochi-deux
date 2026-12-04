extends Node3D
## Kochi Rush game loop: builds the world, spawns the cars and runs free roam,
## skill chains, police pursuits, speed traps and the two race events.

enum Mode { FREE, COUNTDOWN, RACE, RESULTS }

const CHAIN_TIME := 4.0

var data: Dictionary
var T: Dictionary
var specs := {}
var graph := RoadGraph.new()
var player: Car
var cam: ChaseCam
var hud: Hud
var audio: EngineAudio
var traffic: Traffic
var cops: Array = []
var cop_ai := {}          # Car -> AIDriver
var rivals: Array = []
var rival_ai := {}
var gate: Node3D

# score and skill chain
var score := 0
var chain_pts := 0.0
var chain_mult := 1.0
var chain_count := 0
var chain_timer := 0.0
var popups: Array = []
var drift_acc := 0.0
var speed_streak := 0.0
var message := ""
var sub_message := ""
var message_t := 0.0
var message_col := Color.WHITE
var prompt := ""
var help_visible := true

# pursuit
var heat := 0
var pursuit_time := 0.0
var bounty := 0.0
var escape_meter := 0.0
var bust_meter := 0.0

# events
var mode := Mode.FREE
var event: Dictionary
var racers: Array = []
var race_time := 0.0
var countdown := 0.0
var results: Array = []
var results_t := 0.0
var trap_best := {}
var _trap_prev := {}
var _near_pending := {}   # traffic body -> [time left, rel speed]
var _near_cd := {}
var _last_hit_t := {}
var _water_t := 0.0
var _flip_t := 0.0
var _steer_s := 0.0
var _clock := 0.0
var _last_takedown := -10.0

# --autotest support (used to check the build without a person at the keyboard)
var _autotest := ""
var _auto_ai: AIDriver
var _auto_t := 0.0


func _ready() -> void:
	# The game node keeps running while paused (to read the unpause key);
	# cars, traffic and the camera are pausable.
	process_mode = Node.PROCESS_MODE_ALWAYS
	_setup_input()
	data = WorldBuilder.load_data("res://data/world.json")
	T = data.tuning
	for c in data.cars:
		specs[c.id] = c
	WorldBuilder.build_materials(data)
	WorldBuilder.build_environment(self, data)
	WorldBuilder.build_world(self, data)
	graph.setup(data.graph)
	_spawn_props()

	var sp: Dictionary = data.spawn
	player = _make_car("coupe", WorldBuilder.col(data.paints.player), "player",
		Transform3D(WorldBuilder.basis_from(sp.yaw), WorldBuilder.v3(sp.p) + Vector3(0, 0.6, 0)))
	_add_headlights(player)

	cam = ChaseCam.new()
	cam.process_mode = Node.PROCESS_MODE_PAUSABLE
	add_child(cam)
	cam.target = player

	traffic = Traffic.new()
	traffic.process_mode = Node.PROCESS_MODE_PAUSABLE
	add_child(traffic)
	traffic.player = player
	traffic.camera = cam
	traffic.setup(data)
	traffic.takedown.connect(_on_takedown)

	for path in data.paths:
		if path.kind == "patrol":
			_spawn_cop_on_path(path)

	gate = WorldBuilder.make_gate(20.0)
	gate.visible = false
	add_child(gate)

	audio = EngineAudio.new()
	audio.car = player
	add_child(audio)

	var layer := CanvasLayer.new()
	add_child(layer)
	hud = Hud.new()
	hud.game = self
	layer.add_child(hud)

	flash("KOCHI RUSH", Color(1, 0.6, 0.2), 4.0, "Sunset in Fort Kochi. Find an orange marker to race.")
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--autotest"):
			_autotest = a.get_slice("=", 1) if "=" in a else "drive"
	if _autotest != "":
		_start_autotest()


func _setup_input() -> void:
	_bind("accelerate", [KEY_W, KEY_UP], [], [[JOY_AXIS_TRIGGER_RIGHT, 1.0]])
	_bind("brake", [KEY_S, KEY_DOWN], [], [[JOY_AXIS_TRIGGER_LEFT, 1.0]])
	_bind("steer_left", [KEY_A, KEY_LEFT], [], [[JOY_AXIS_LEFT_X, -1.0]])
	_bind("steer_right", [KEY_D, KEY_RIGHT], [], [[JOY_AXIS_LEFT_X, 1.0]])
	_bind("handbrake", [KEY_SPACE], [JOY_BUTTON_A], [])
	_bind("boost", [KEY_SHIFT], [JOY_BUTTON_X, JOY_BUTTON_RIGHT_SHOULDER], [])
	_bind("camera", [KEY_C], [JOY_BUTTON_Y], [])
	_bind("reset", [KEY_R], [JOY_BUTTON_BACK], [])
	_bind("start_event", [KEY_ENTER, KEY_E], [JOY_BUTTON_B], [])
	_bind("pause", [KEY_P, KEY_ESCAPE], [JOY_BUTTON_START], [])
	_bind("help", [KEY_H], [], [])


func _bind(action: String, keys: Array, joy_buttons: Array, joy_axes: Array) -> void:
	if not InputMap.has_action(action):
		InputMap.add_action(action, 0.2)
	for k in keys:
		var e := InputEventKey.new()
		e.physical_keycode = k
		InputMap.action_add_event(action, e)
	for b in joy_buttons:
		var jb := InputEventJoypadButton.new()
		jb.button_index = b
		InputMap.action_add_event(action, jb)
	for ax in joy_axes:
		var jm := InputEventJoypadMotion.new()
		jm.axis = ax[0]
		jm.axis_value = ax[1]
		InputMap.action_add_event(action, jm)


func _make_car(model: String, paint: Color, role: String, xf: Transform3D) -> Car:
	var c := Car.new()
	c.setup(specs[model], T, paint, role)
	c.name = role.capitalize()
	c.process_mode = Node.PROCESS_MODE_PAUSABLE
	add_child(c)
	c.global_transform = xf
	c.hit_something.connect(_on_car_hit)
	c.crashed.connect(_on_crash)
	c.landed.connect(_on_landed)
	return c


func _add_headlights(c: Car) -> void:
	var h: Array = c.spec.head
	for k in range(0, h.size(), 3):
		var sl := SpotLight3D.new()
		sl.position = Vector3(h[k], h[k + 1], h[k + 2])
		sl.spot_range = 45.0
		sl.spot_angle = 28.0
		sl.light_energy = 6.0
		sl.light_color = Color(1.0, 0.95, 0.85)
		sl.rotation_degrees = Vector3(-4, 0, 0)
		c.add_child(sl)


func _spawn_props() -> void:
	var kinds := {}
	for pt in data.propTypes:
		kinds[pt.type] = pt
	for p in data.props:
		var k: Dictionary = kinds[p.type]
		var b := RigidBody3D.new()
		b.mass = float(k.mass)
		b.collision_layer = WorldBuilder.LAYER_PROPS
		b.collision_mask = WorldBuilder.LAYER_WORLD | WorldBuilder.LAYER_CARS | WorldBuilder.LAYER_PROPS | WorldBuilder.LAYER_TRAFFIC
		b.set_meta("prop", true)
		var mi := MeshInstance3D.new()
		mi.mesh = WorldBuilder.build_parts(k.parts)
		b.add_child(mi)
		var cs := CollisionShape3D.new()
		var sh := BoxShape3D.new()
		sh.size = WorldBuilder.v3(k.s)
		cs.shape = sh
		b.add_child(cs)
		add_child(b)
		b.global_transform = Transform3D(WorldBuilder.basis_from(p.yaw), WorldBuilder.v3(p.p))
		b.sleeping = true


func _path_points(path: Dictionary) -> PackedVector3Array:
	var pv: Array = path.pts
	var pts := PackedVector3Array()
	for k in range(0, pv.size(), 3):
		pts.append(Vector3(pv[k], pv[k + 1], pv[k + 2]))
	return pts


func _spawn_cop_on_path(path: Dictionary) -> void:
	var pts := _path_points(path)
	var i := randi() % pts.size()
	var dir := (pts[(i + 1) % pts.size()] - pts[i]).normalized()
	var cop := _make_car("police", WorldBuilder.col(data.paints.police), "police",
		Transform3D(Basis.looking_at(dir, Vector3.UP), pts[i] + Vector3(0, 0.6, 0)))
	var ai := AIDriver.new()
	ai.car = cop
	ai.graph = graph
	ai.set_path(pts, true)
	ai.cruise = float(path.speed)
	ai.corner_speed = 9.0
	cop.set_meta("patrol_path", pts)
	cop.set_meta("patrol_speed", float(path.speed))
	cops.append(cop)
	cop_ai[cop] = ai


func _spawn_chasing_cop() -> void:
	var behind := player.global_transform.basis.z
	var node := graph.spawn_node(player.global_position, 130.0, 240.0, behind)
	var p := graph.nodes[node]
	var dir := (player.global_position - p)
	dir.y = 0.0
	var cop := _make_car("police", WorldBuilder.col(data.paints.police), "police",
		Transform3D(Basis.looking_at(dir.normalized(), Vector3.UP), p + Vector3(0, 0.6, 0)))
	var ai := AIDriver.new()
	ai.car = cop
	ai.graph = graph
	ai.mode = "chase"
	ai.target = player
	cop.siren_on = true
	cop.set_meta("extra", true)
	cops.append(cop)
	cop_ai[cop] = ai


# ---------------------------------------------------------------------------
# main loop
# ---------------------------------------------------------------------------

func _unhandled_input(e: InputEvent) -> void:
	if e.is_action_pressed("pause"):
		get_tree().paused = not get_tree().paused
		flash("PAUSED" if get_tree().paused else "", Color.WHITE, 99999.0 if get_tree().paused else 0.0)
	elif e.is_action_pressed("camera"):
		cam.cycle()
	elif e.is_action_pressed("help"):
		help_visible = not help_visible
	elif e.is_action_pressed("reset"):
		_reset_player()
	elif e.is_action_pressed("start_event"):
		_on_start_pressed()


func _physics_process(dt: float) -> void:
	if get_tree().paused:
		return
	_clock += dt
	var space := get_world_3d().direct_space_state
	_player_input(dt)
	for c in cop_ai:
		cop_ai[c].step(dt, space)
	for c in rival_ai:
		rival_ai[c].step(dt, space)
	_update_skills(dt)
	_update_hazards(dt)
	match mode:
		Mode.FREE:
			_update_free(dt, space)
		Mode.COUNTDOWN:
			_update_countdown(dt)
		Mode.RACE:
			_update_race(dt)
		Mode.RESULTS:
			results_t -= dt
			if results_t <= 0.0:
				_end_event()
	_update_pursuit(dt, space)
	if _autotest != "":
		_update_autotest(dt)


func _process(dt: float) -> void:
	if message_t > 0.0 and message_t < 9999.0:
		message_t -= dt
	for p in popups:
		p.t -= dt
	popups = popups.filter(func(p): return p.t > 0.0)
	var mat: StandardMaterial3D = WorldBuilder.mats["event"]
	mat.emission_energy_multiplier = 3.0 + 2.0 * sin(_clock * 4.0)
	if _clock > 14.0 and help_visible and _autotest == "":
		help_visible = false


func _player_input(dt: float) -> void:
	if _auto_ai != null:
		_auto_ai.step(dt, get_world_3d().direct_space_state)
		return
	var target := Input.get_axis("steer_left", "steer_right")
	var rate := 6.0 if absf(target) > absf(_steer_s) else 9.0
	_steer_s = move_toward(_steer_s, target, rate * dt)
	player.steer = _steer_s
	player.throttle = Input.get_action_strength("accelerate")
	player.brake = Input.get_action_strength("brake")
	player.handbrake = Input.is_action_pressed("handbrake")
	player.boost_input = Input.is_action_pressed("boost")


# ---------------------------------------------------------------------------
# skills
# ---------------------------------------------------------------------------

func flash(text: String, col: Color = Color.WHITE, time: float = 2.0, sub: String = "") -> void:
	message = text
	sub_message = sub
	message_col = col
	message_t = time


func add_skill(name: String, pts: float, col: Color = Color(1, 0.85, 0.4)) -> void:
	chain_pts += pts
	chain_count += 1
	chain_mult = minf(1.0 + chain_count * 0.25, 5.0)
	chain_timer = CHAIN_TIME
	popups.push_front({"text": "%s  +%d" % [name, int(pts)], "t": 2.4, "col": col})
	if popups.size() > 6:
		popups.resize(6)


func _bank_chain() -> void:
	if chain_count == 0:
		return
	var total := int(chain_pts * chain_mult)
	score += total
	popups.push_front({"text": "BANKED  %s" % hud._fmt(total), "t": 2.6, "col": Color(0.5, 1.0, 0.5)})
	chain_pts = 0.0
	chain_count = 0
	chain_mult = 1.0


func _break_chain(reason: String) -> void:
	if chain_count == 0:
		return
	popups.push_front({"text": "%s - CHAIN LOST" % reason, "t": 2.6, "col": Color(1, 0.35, 0.3)})
	chain_pts = 0.0
	chain_count = 0
	chain_mult = 1.0


func _update_skills(dt: float) -> void:
	if chain_count > 0:
		if player.drifting:
			chain_timer = maxf(chain_timer, 1.5)
		chain_timer -= dt
		if chain_timer <= 0.0:
			_bank_chain()
	# drift
	if player.drifting:
		drift_acc += absf(player.fwd_speed) * absf(player.slip_deg) * dt * 0.12
		player.add_boost(float(T.driftFill) * dt)
	elif drift_acc > 0.0:
		if drift_acc > 30.0:
			add_skill("DRIFT", drift_acc)
		drift_acc = 0.0
	# speed streak
	if player.kmh() > 200.0:
		speed_streak += dt
		if speed_streak > 3.0:
			speed_streak = 0.0
			add_skill("SPEED", 150)
	else:
		speed_streak = 0.0
	if not player.grounded:
		player.add_boost(float(T.airFill) * dt)
	# near misses: pass close to traffic at speed without touching it
	for key in _near_cd.keys():
		_near_cd[key] -= dt
		if _near_cd[key] <= 0.0:
			_near_cd.erase(key)
	var near_ok := player.kmh() > 60.0
	for c in (traffic.nearby(player.global_position, 6.0) if near_ok else []):
		var b: RigidBody3D = c.body
		if _near_cd.has(b) or _near_pending.has(b):
			continue
		var local := player.global_transform.affine_inverse() * b.global_position
		var rel := (player.linear_velocity - b.linear_velocity).length()
		if absf(local.x) < 3.6 and absf(local.z) < 3.0 and rel > 14.0:
			_near_pending[b] = [0.35, rel]
	for b in _near_pending.keys():
		_near_pending[b][0] -= dt
		if _near_pending[b][0] <= 0.0:
			var touched: bool = _last_hit_t.has(b) and _clock - float(_last_hit_t[b]) < 0.6
			if not touched and not (b.get_meta("traffic_rec").wrecked):
				add_skill("NEAR MISS", 100 + int(_near_pending[b][1]) * 2)
				player.add_boost(float(T.nearMissFill))
			_near_cd[b] = 3.0
			_near_pending.erase(b)


func _on_landed(car: Car, t: float) -> void:
	if car != player:
		return
	if t > 0.7:
		add_skill("BIG AIR" if t > 1.6 else "AIR", t * 180.0)


func _on_crash(car: Car, impact: float) -> void:
	if car == player:
		cam.shake = clampf(impact / 25.0, 0.15, 1.0)
		if impact > 15.0 and _clock - _last_takedown > 0.4:
			_break_chain("CRASH")
	elif car.role == "police" and impact > 12.0:
		_damage_cop(car, impact * 2.0)


func _on_car_hit(car: Car, other: Node, rel: float) -> void:
	_last_hit_t[other] = _clock
	if other.has_meta("traffic"):
		if rel > 12.0 and (car == player or car.role == "police"):
			var b := other as RigidBody3D
			var imp := car.linear_velocity * b.mass * 0.45 + Vector3.UP * b.mass * 3.0
			traffic.wreck(b, car, rel, imp)
	elif other.has_meta("prop"):
		if car == player and not other.has_meta("smashed") and rel > 6.0:
			other.set_meta("smashed", true)
			add_skill("SMASH", 40)
	elif other is Car:
		var oc := other as Car
		if car == player and oc.role == "police":
			_damage_cop(oc, rel * 2.2)
			if heat == 0 and mode == Mode.FREE and rel > 6.0:
				_start_pursuit("RAMMED A POLICE CAR")
		elif car == player and oc.role == "rival" and rel > 14.0:
			add_skill("SLAM", 150)


func _on_takedown(body: RigidBody3D, by: Car, rel: float) -> void:
	if by == player:
		_last_takedown = _clock
		add_skill("TAKEDOWN", 250 + rel * 6.0, Color(1, 0.45, 0.3))
		player.add_boost(float(T.takedownFill))
		cam.shake = 0.6
		if heat > 0:
			bounty += 300


func _damage_cop(cop: Car, amount: float) -> void:
	if cop.disabled:
		return
	cop.damage += amount
	if cop.damage > 110.0:
		cop.disabled = true
		cop.siren_on = false
		cop.set_meta("disabled_at", _clock)
		if heat > 0:
			bounty += 2500
			add_skill("COP TAKEDOWN", 1000, Color(0.5, 0.7, 1.0))
			flash("COP TAKEDOWN", Color(0.5, 0.7, 1.0), 1.6)


# ---------------------------------------------------------------------------
# free roam: event markers and speed traps
# ---------------------------------------------------------------------------

func _update_free(_dt: float, _space) -> void:
	prompt = ""
	for ev in data.events:
		var p := WorldBuilder.v3(ev.start.p)
		if Vector2(p.x - player.global_position.x, p.z - player.global_position.z).length() < 10.0:
			prompt = ("ENTER  -  start %s" % ev.name) if heat == 0 else "Lose the police before racing"
	for t in data.traps:
		var c := WorldBuilder.v3(t.p)
		var f := Vector3(sin(deg_to_rad(t.yaw)), 0, -cos(deg_to_rad(t.yaw)))
		var r := Vector3(-f.z, 0, f.x)
		var rel := player.global_position - c
		var along := rel.dot(f)
		var side := rel.dot(r)
		var prev: float = _trap_prev.get(t.name, along)
		_trap_prev[t.name] = along
		if signf(prev) != signf(along) and absf(side) < float(t.w) * 0.5 + 1.5 and absf(prev - along) < 10.0:
			var kmh := player.kmh()
			var best: float = trap_best.get(t.name, 0.0)
			var nb := kmh > best
			if nb:
				trap_best[t.name] = kmh
			flash("SPEED TRAP  %d KM/H" % int(kmh), Color(0.4, 0.8, 1.0), 2.0, String(t.name) + ("  -  new best" if nb else "  -  best %d" % int(best)))
			add_skill("SPEED TRAP", kmh * 2.0, Color(0.4, 0.8, 1.0))


func _on_start_pressed() -> void:
	if mode == Mode.RESULTS:
		_end_event()
		return
	if mode != Mode.FREE or heat > 0:
		return
	for ev in data.events:
		var p := WorldBuilder.v3(ev.start.p)
		if Vector2(p.x - player.global_position.x, p.z - player.global_position.z).length() < 10.0:
			_start_event(ev)
			return


func _start_event(ev: Dictionary) -> void:
	event = ev
	mode = Mode.COUNTDOWN
	countdown = 3.5
	race_time = 0.0
	prompt = ""
	_bank_chain()
	var grid: Array = ev.grid
	var line := _path_points({"pts": ev.line})
	player.teleport(Transform3D(WorldBuilder.basis_from(grid[0].yaw), WorldBuilder.v3(grid[0].p) + Vector3(0, 0.5, 0)))
	player.controls_enabled = false
	player.boost = 0.5
	cam.snap()
	racers = [{"car": player, "cp": 0, "lap": 0, "done": false, "time": 0.0, "name": "YOU"}]
	var rp: Array = data.paints.rival
	var names := ["Bheeman", "Kuttan", "Tintu"]
	for k in range(1, mini(4, grid.size())):
		var col := Color(rp[(k - 1) * 3], rp[(k - 1) * 3 + 1], rp[(k - 1) * 3 + 2])
		var rc := _make_car("coupe", col, "rival",
			Transform3D(WorldBuilder.basis_from(grid[k].yaw), WorldBuilder.v3(grid[k].p) + Vector3(0, 0.5, 0)))
		rc.controls_enabled = false
		var ai := AIDriver.new()
		ai.car = rc
		ai.graph = graph
		ai.set_path(line, bool(ev.closed))
		ai.idx = 0
		ai.lane_offset = [-2.5, 2.5, 0.0][k - 1]
		ai.cruise = float(T.maxSpeed)
		ai.corner_speed = 19.0
		rivals.append(rc)
		rival_ai[rc] = ai
		racers.append({"car": rc, "cp": 0, "lap": 0, "done": false, "time": 0.0, "name": names[k - 1]})
	_place_gate()


func _update_countdown(dt: float) -> void:
	countdown -= dt
	if countdown <= 0.0:
		mode = Mode.RACE
		for r in racers:
			r.car.controls_enabled = true
		flash("GO!", Color(1, 0.75, 0.3), 0.8)


func _progress(r: Dictionary) -> float:
	var cps: Array = event.checkpoints
	var n := cps.size()
	var nxt: Dictionary = cps[mini(r.cp, n - 1)]
	var prev_p := WorldBuilder.v3(cps[r.cp - 1].p) if r.cp > 0 else WorldBuilder.v3(event.grid[0].p)
	var seg := maxf(1.0, prev_p.distance_to(WorldBuilder.v3(nxt.p)))
	var d := (r.car as Car).global_position.distance_to(WorldBuilder.v3(nxt.p))
	return r.lap * n + r.cp + (1.0 - clampf(d / seg, 0.0, 1.0)) + (1000.0 if r.done else 0.0)


func player_position() -> int:
	var mine := _progress(racers[0])
	var pos := 1
	for k in range(1, racers.size()):
		var r: Dictionary = racers[k]
		if r.done and not racers[0].done:
			pos += 1
		elif r.done and racers[0].done and r.time < racers[0].time:
			pos += 1
		elif not r.done and _progress(r) > mine:
			pos += 1
	return pos


func next_checkpoint_pos():
	if racers.is_empty():
		return null
	var cps: Array = event.checkpoints
	return WorldBuilder.v3(cps[mini(racers[0].cp, cps.size() - 1)].p)


func _update_race(dt: float) -> void:
	race_time += dt
	var cps: Array = event.checkpoints
	var mine := _progress(racers[0])
	for r in racers:
		if r.done:
			continue
		var car: Car = r.car
		var cp: Dictionary = cps[r.cp]
		var p := WorldBuilder.v3(cp.p)
		if Vector2(p.x - car.global_position.x, p.z - car.global_position.z).length() < float(cp.w) * 0.5 + 3.0:
			r.cp += 1
			if r.cp >= cps.size():
				r.cp = 0
				r.lap += 1
				if event.kind != "circuit" or r.lap >= int(event.laps):
					r.done = true
					r.time = race_time
					r.cp = cps.size() - 1
					if car == player:
						_finish_race()
						return
				elif car == player:
					flash("FINAL LAP" if r.lap == int(event.laps) - 1 else "LAP %d" % (r.lap + 1), Color(1, 0.75, 0.3), 1.5)
			if car == player:
				_place_gate()
		if car != player:
			# rubber band so the race stays close
			var diff := mine - _progress(r)
			car.speed_mult = clampf(1.0 + diff * 0.05, 0.88, 1.2)
			var ai: AIDriver = rival_ai[car]
			if ai.stuck_too_long() or car.global_position.y < -1.0:
				ai.clear_stuck()
				var back: Dictionary = cps[maxi(r.cp - 1, 0)]
				car.teleport(Transform3D(WorldBuilder.basis_from(back.yaw), WorldBuilder.v3(back.p) + Vector3(0, 0.6, 0)))


func _place_gate() -> void:
	var cps: Array = event.checkpoints
	var cp: Dictionary = cps[mini(racers[0].cp, cps.size() - 1)]
	gate.visible = true
	gate.global_transform = Transform3D(WorldBuilder.basis_from(cp.yaw), WorldBuilder.v3(cp.p))
	for ch in gate.get_children():
		var mi := ch as MeshInstance3D
		if mi.mesh is BoxMesh:
			(mi.mesh as BoxMesh).size.x = float(cp.w)
		else:
			mi.position.x = signf(mi.position.x) * float(cp.w) * 0.5


func _finish_race() -> void:
	mode = Mode.RESULTS
	results_t = 8.0
	gate.visible = false
	player.controls_enabled = false
	var rows := []
	for r in racers:
		rows.append({"name": r.name, "time": r.time if r.done else 0.0, "prog": _progress(r)})
	rows.sort_custom(_sort_results)
	results = rows
	var place := 1
	for k in rows.size():
		if rows[k].name == "YOU":
			place = k + 1
	var reward: int = [5000, 2500, 1000, 250][place - 1]
	score += reward
	flash("%s PLACE" % ["1ST", "2ND", "3RD", "4TH"][place - 1], Color(1, 0.8, 0.3), 3.0, "+%s" % hud._fmt(reward))


func _sort_results(a: Dictionary, b: Dictionary) -> bool:
	if a.time > 0.0 and b.time > 0.0:
		return a.time < b.time
	if a.time > 0.0 or b.time > 0.0:
		return a.time > 0.0
	return a.prog > b.prog


func _end_event() -> void:
	mode = Mode.FREE
	results.clear()
	gate.visible = false
	player.controls_enabled = true
	for rc in rivals:
		rc.queue_free()
	rivals.clear()
	rival_ai.clear()
	racers.clear()


# ---------------------------------------------------------------------------
# police
# ---------------------------------------------------------------------------

func _start_pursuit(reason: String) -> void:
	heat = 1
	pursuit_time = 0.0
	bounty = 500.0
	escape_meter = 0.0
	bust_meter = 0.0
	flash("PURSUIT", Color(1, 0.3, 0.25), 2.5, reason)
	for c in cops:
		if not c.disabled:
			var ai: AIDriver = cop_ai[c]
			ai.mode = "chase"
			ai.target = player
			c.siren_on = true


func _update_pursuit(dt: float, space: PhysicsDirectSpaceState3D) -> void:
	# clear away knocked-out police cars once nobody is looking
	for c in cops.duplicate():
		if c.disabled and _clock - float(c.get_meta("disabled_at", _clock)) > 6.0 and not _seen(c.global_position):
			_remove_cop(c)
	var nearest := INF
	for c in cops:
		if not c.disabled:
			nearest = minf(nearest, c.global_position.distance_to(player.global_position))
	audio.siren_level = clampf(1.0 - nearest / 160.0, 0.0, 1.0) if heat > 0 else 0.0
	if heat == 0:
		if mode != Mode.FREE:
			return
		for c in cops:
			if c.disabled:
				continue
			var d: float = c.global_position.distance_to(player.global_position)
			if d < 45.0 and player.kmh() > 125.0 and _los(space, c.global_position, player.global_position):
				_start_pursuit("SPEEDING  %d KM/H" % int(player.kmh()))
				return
		# keep two patrol cars around
		if cops.size() < 2:
			for path in data.paths:
				if path.kind == "patrol" and cops.size() < 2:
					_spawn_cop_on_path(path)
		return
	pursuit_time += dt
	bounty += heat * 30.0 * dt
	if heat < 3 and pursuit_time > heat * 45.0:
		heat += 1
		flash("HEAT LEVEL %d" % heat, Color(1, 0.4, 0.3), 1.8)
	var active := 0
	for c in cops:
		if not c.disabled:
			active += 1
	if active < heat + 1:
		_spawn_chasing_cop()
	var seen := false
	var close := false
	for c in cops:
		if c.disabled:
			continue
		var d: float = c.global_position.distance_to(player.global_position)
		if d < 75.0 or (d < 170.0 and _los(space, c.global_position, player.global_position)):
			seen = true
		if d < 10.0:
			close = true
		var ai: AIDriver = cop_ai[c]
		if (d > 320.0 or ai.stuck_too_long()) and not _seen(c.global_position):
			ai.clear_stuck()
			var node := graph.spawn_node(player.global_position, 130.0, 220.0, player.global_transform.basis.z)
			var p := graph.nodes[node]
			var dir := player.global_position - p
			dir.y = 0.0
			c.teleport(Transform3D(Basis.looking_at(dir.normalized(), Vector3.UP), p + Vector3(0, 0.6, 0)))
	if close and player.kmh() < 15.0:
		bust_meter += dt / 2.5
	else:
		bust_meter = maxf(0.0, bust_meter - dt * 0.8)
	escape_meter = clampf(escape_meter + (dt / 9.0 if not seen else -dt * 0.6), 0.0, 1.0)
	if bust_meter >= 1.0:
		_busted()
	elif escape_meter >= 1.0:
		_escaped()


func _busted() -> void:
	flash("BUSTED", Color(1, 0.25, 0.2), 3.5, "Bounty lost")
	_break_chain("BUSTED")
	_end_pursuit()
	var sp: Dictionary = data.spawn
	player.teleport(Transform3D(WorldBuilder.basis_from(sp.yaw), WorldBuilder.v3(sp.p) + Vector3(0, 0.6, 0)))
	cam.snap()


func _escaped() -> void:
	var b := int(bounty)
	score += b
	flash("ESCAPED", Color(0.4, 1.0, 0.5), 3.0, "Bounty +%s" % hud._fmt(b))
	_end_pursuit()


func _end_pursuit() -> void:
	heat = 0
	bust_meter = 0.0
	escape_meter = 0.0
	bounty = 0.0
	for c in cops.duplicate():
		if c.has_meta("extra"):
			_remove_cop(c)
		else:
			c.siren_on = false
			var ai: AIDriver = cop_ai[c]
			ai.mode = "path"
			ai.set_path(c.get_meta("patrol_path"), true)


func _remove_cop(c: Car) -> void:
	cops.erase(c)
	cop_ai.erase(c)
	c.queue_free()


func _los(space: PhysicsDirectSpaceState3D, a: Vector3, b: Vector3) -> bool:
	var q := PhysicsRayQueryParameters3D.create(a + Vector3.UP * 1.3, b + Vector3.UP * 1.3, WorldBuilder.LAYER_WORLD)
	return space.intersect_ray(q).is_empty()


func _seen(p: Vector3) -> bool:
	return not cam.is_position_behind(p) and cam.global_position.distance_to(p) < 200.0


# ---------------------------------------------------------------------------
# water, flips, resets
# ---------------------------------------------------------------------------

func _update_hazards(dt: float) -> void:
	if player.global_position.y < -0.9:
		_water_t += dt
		if _water_t > 0.8:
			_water_t = 0.0
			flash("SPLASH!", Color(0.4, 0.8, 1.0), 1.5)
			_break_chain("SPLASH")
			_reset_player()
	else:
		_water_t = 0.0
	if player.global_transform.basis.y.y < 0.3 and absf(player.fwd_speed) < 3.0:
		_flip_t += dt
		if _flip_t > 1.6:
			_flip_t = 0.0
			_reset_player()
	else:
		_flip_t = 0.0


func _reset_player() -> void:
	if mode == Mode.RACE and not racers.is_empty():
		var cps: Array = event.checkpoints
		var r: Dictionary = racers[0]
		var back: Dictionary = cps[r.cp - 1] if r.cp > 0 else {"p": event.grid[0].p, "yaw": event.grid[0].yaw}
		player.teleport(Transform3D(WorldBuilder.basis_from(back.yaw), WorldBuilder.v3(back.p) + Vector3(0, 0.6, 0)))
	else:
		player.teleport(graph.road_transform_near(player.global_position))
	cam.snap()


# ---------------------------------------------------------------------------
# --autotest=drive|shots : runs without input, saves screenshots, prints stats
# ---------------------------------------------------------------------------

var _shots_done := {}
var _stats: Array = []


func _start_autotest() -> void:
	help_visible = _autotest == "shots"
	if _autotest == "beauty":
		return
	_auto_ai = AIDriver.new()
	_auto_ai.car = player
	_auto_ai.graph = graph
	var ev: Dictionary = data.events[0]
	_auto_ai.set_path(_path_points({"pts": ev.line}), true)
	_auto_ai.cruise = float(T.maxSpeed)
	_auto_ai.corner_speed = 19.0
	print("[autotest] mode=", _autotest)


func _update_autotest(dt: float) -> void:
	_auto_t += dt
	if int(_auto_t * 2.0) != int((_auto_t - dt) * 2.0):
		_stats.append("t=%.1f pos=(%.0f,%.1f,%.0f) kmh=%.0f grounded=%s drift=%s slip=%.0f fps=%d" % [
			_auto_t, player.global_position.x, player.global_position.y, player.global_position.z,
			player.kmh(), player.grounded, player.drifting, player.slip_deg, Engine.get_frames_per_second()])
		print(_stats[-1])
	if _autotest == "beauty":
		_update_beauty()
		return
	if _autotest == "race":
		if _auto_t > 1.0 and mode == Mode.FREE and racers.is_empty() and _auto_t < 5.0:
			_start_event(data.events[1])
			_auto_ai.set_path(_path_points({"pts": event.line}), false)
			_auto_ai.idx = 0
		if mode == Mode.RACE and int(_auto_t) % 10 == 0 and int(_auto_t * 2.0) != int((_auto_t - dt) * 2.0):
			var line := "[race] t=%.0f pos=%d" % [race_time, player_position()]
			for r in racers:
				line += "  %s cp=%d lap=%d done=%s" % [r.name, r.cp, r.lap, r.done]
			print(line)
		if mode == Mode.RESULTS and results_t < 7.5 and results_t > 7.4:
			print("[race] results: ", results.map(func(r): return "%s %.1f" % [r.name, r.time]))
		if _auto_t > 170.0 or (mode == Mode.FREE and _auto_t > 10.0):
			print("[race] end mode=", mode, " score=", score)
			get_tree().quit()
		return
	if _autotest == "pursuit":
		if _auto_t > 1.0 and heat == 0 and _auto_t < 1.2:
			_start_pursuit("TEST")
		if int(_auto_t * 2.0) != int((_auto_t - dt) * 2.0) and int(_auto_t) % 5 == 0:
			var ds := []
			for c in cops:
				ds.append(int(c.global_position.distance_to(player.global_position)))
			print("[pursuit] t=%.0f heat=%d cops=%s kmh=%d bust=%.2f evade=%.2f bounty=%d score=%d" % [_auto_t, heat, str(ds), int(player.kmh()), bust_meter, escape_meter, int(bounty), score])
		if _auto_t > 120.0:
			get_tree().quit()
		return
	if _autotest == "shots":
		for t in [6.0, 14.0, 24.0]:
			if _auto_t > t and not _shots_done.has(t):
				_shots_done[t] = true
				_screenshot("drive_%02d" % int(t))
		if _auto_t > 25.0:
			get_tree().quit()
	elif _auto_t > 40.0:
		get_tree().quit()


const BEAUTY := [
	# name, camera position, look-at point, player position + heading (optional)
	["overview", Vector3(-260, 150, 520), Vector3(40, 0, -40), null],
	["car_front", Vector3(-6.5, 1.3, -36.0), Vector3(0, 0.7, -31.0), [Vector3(0, 0, -31.0), 270.0]],
	["car_rear", Vector3(9.0, 2.2, 28.5), Vector3(0, 0.8, 31.0), [Vector3(0, 0, 31.0), 90.0]],
	["canal", Vector3(-150, 12, -8), Vector3(60, 0, 0), null],
	["beach", Vector3(-418, 7, -40), Vector3(-455, 3, -120), null],
	["downtown", Vector3(60, 2.5, -120), Vector3(-120, 20, -120), null],
	["port", Vector3(380, 9, -200), Vector3(470, 12, -40), null],
	["skyline", Vector3(330, 30, 380), Vector3(0, 10, 0), null],
]
var _beauty_i := -1


func _update_beauty() -> void:
	# one shot per game second, after two seconds to let things settle
	var slot := int(_auto_t - 2.0)
	if _auto_t < 2.0 or slot >= BEAUTY.size() * 2:
		if slot >= BEAUTY.size() * 2:
			get_tree().quit()
		return
	var k := slot / 2
	if slot % 2 == 0 and _beauty_i != k:
		_beauty_i = k
		var s: Array = BEAUTY[k]
		cam.target = null
		if s[3] != null:
			player.teleport(Transform3D(WorldBuilder.basis_from(s[3][1]), s[3][0] + Vector3(0, 0.4, 0)))
		cam.global_position = s[1]
		cam.look_at(s[2], Vector3.UP)
		cam.fov = 62.0
	elif slot % 2 == 1 and not _shots_done.has(k):
		_shots_done[k] = true
		_screenshot("beauty_%d_%s" % [k, BEAUTY[k][0]])


func _screenshot(name: String) -> void:
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	var dir := OS.get_environment("KR_SHOT_DIR")
	if dir == "":
		dir = "user://"
	img.save_png(dir.path_join(name + ".png"))
	print("[autotest] saved ", name)
