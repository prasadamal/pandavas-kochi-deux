class_name Car
extends RigidBody3D
## Arcade car: ray-cast suspension on four wheels, plus arcade handling done on the
## body's velocity (grip, steering by yaw rate, drift, boost). The player, rivals and
## police all use this. Numbers come from world.json "tuning" so every engine matches.

signal hit_something(car: Car, other: Node, rel_speed: float)
signal crashed(car: Car, impact: float)
signal landed(car: Car, air_time: float)

var spec: Dictionary
var T: Dictionary
var role := "player"          # player / rival / police

# inputs (set by the player or by an AIDriver)
var throttle := 0.0
var brake := 0.0
var steer := 0.0
var handbrake := false
var boost_input := false
var controls_enabled := true

# state other systems read
var boost := 0.35
var boosting := false
var drifting := false
var drift_dir := 0.0
var drift_time := 0.0
var slip_deg := 0.0
var grounded := false
var air_time := 0.0
var fwd_speed := 0.0
var speed_mult := 1.0
var damage := 0.0
var disabled := false          # police knocked out
var siren_on := false

var wheels: Array = []
var _prev_vel := Vector3.ZERO
var _pending_xf = null
var _paint_mat: StandardMaterial3D
var _tail_mat: StandardMaterial3D
var _siren_r: StandardMaterial3D
var _siren_b: StandardMaterial3D
var _flames: Array = []
var _smoke: Array = []
var _t := 0.0
var _vis_steer := 0.0


func setup(car_spec: Dictionary, tuning: Dictionary, paint: Color, role_name: String) -> void:
	spec = car_spec
	T = tuning
	role = role_name
	mass = float(spec.mass)
	_paint_mat = (WorldBuilder.mats["paint"] as StandardMaterial3D).duplicate() as StandardMaterial3D
	_paint_mat.albedo_color = paint
	_tail_mat = (WorldBuilder.mats["taillight"] as StandardMaterial3D).duplicate() as StandardMaterial3D
	var ov := {"paint": _paint_mat, "taillight": _tail_mat}
	if role == "police":
		_siren_r = (WorldBuilder.mats["siren_red"] as StandardMaterial3D).duplicate() as StandardMaterial3D
		_siren_b = (WorldBuilder.mats["siren_blue"] as StandardMaterial3D).duplicate() as StandardMaterial3D
		ov["siren_red"] = _siren_r
		ov["siren_blue"] = _siren_b
	var body_mi := MeshInstance3D.new()
	body_mi.name = "Body"
	body_mi.mesh = WorldBuilder.build_parts(spec.parts, ov)
	add_child(body_mi)

	var cs := CollisionShape3D.new()
	var sh := BoxShape3D.new()
	sh.size = WorldBuilder.v3(spec.collider.s)
	cs.shape = sh
	cs.position = WorldBuilder.v3(spec.collider.p)
	add_child(cs)

	center_of_mass_mode = RigidBody3D.CENTER_OF_MASS_MODE_CUSTOM
	center_of_mass = Vector3(0, 0.45, 0)
	var pm := PhysicsMaterial.new()
	pm.friction = 0.15
	pm.bounce = 0.05
	physics_material_override = pm
	continuous_cd = true
	contact_monitor = true
	max_contacts_reported = 6
	can_sleep = false
	angular_damp = 0.6
	collision_layer = WorldBuilder.LAYER_CARS
	collision_mask = WorldBuilder.LAYER_WORLD | WorldBuilder.LAYER_CARS | WorldBuilder.LAYER_PROPS | WorldBuilder.LAYER_TRAFFIC
	body_entered.connect(_on_body_entered)

	var wm := WorldBuilder.wheel_mesh()
	for w in spec.wheels:
		var pivot := Node3D.new()
		pivot.position = WorldBuilder.v3(w.p)
		add_child(pivot)
		var mi := MeshInstance3D.new()
		mi.mesh = wm
		mi.scale = Vector3(w.w, w.r, w.r)
		pivot.add_child(mi)
		wheels.append({"pivot": pivot, "mesh": mi, "pos": WorldBuilder.v3(w.p), "r": float(w.r),
			"steer": bool(w.steer), "drive": bool(w.drive), "comp": 0.0, "contact": false, "spin": 0.0})

	_make_effects()


func _make_effects() -> void:
	# Boost flames behind the exhausts and tyre smoke at the rear wheels.
	var fm := StandardMaterial3D.new()
	fm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	fm.albedo_color = Color(0.4, 0.7, 1.0)
	fm.emission_enabled = true
	fm.emission = Color(0.35, 0.6, 1.0)
	fm.emission_energy_multiplier = 6.0
	var rear_z := float(spec.collider.p[2]) + float(spec.collider.s[2]) * 0.5
	for s in [-0.45, 0.45]:
		var f := MeshInstance3D.new()
		var cm := CylinderMesh.new()
		cm.top_radius = 0.0
		cm.bottom_radius = 0.12
		cm.height = 0.9
		f.mesh = cm
		f.material_override = fm
		f.rotation_degrees = Vector3(90, 0, 0)
		f.position = Vector3(s, 0.36, rear_z + 0.45)
		f.visible = false
		f.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(f)
		_flames.append(f)
	var sm := StandardMaterial3D.new()
	sm.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	sm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	sm.vertex_color_use_as_albedo = true
	sm.billboard_mode = BaseMaterial3D.BILLBOARD_PARTICLES
	var grad := Gradient.new()
	grad.set_color(0, Color(0.85, 0.85, 0.85, 0.45))
	grad.set_color(1, Color(0.85, 0.85, 0.85, 0.0))
	var gt := GradientTexture1D.new()
	gt.gradient = grad
	for w in wheels:
		if w.steer:
			continue
		var p := GPUParticles3D.new()
		p.amount = 40
		p.lifetime = 1.4
		p.emitting = false
		p.local_coords = false
		var ppm := ParticleProcessMaterial.new()
		ppm.direction = Vector3(0, 1, 0)
		ppm.spread = 35.0
		ppm.initial_velocity_min = 0.6
		ppm.initial_velocity_max = 1.6
		ppm.gravity = Vector3(0, 0.4, 0)
		ppm.scale_min = 1.0
		ppm.scale_max = 2.4
		ppm.color_ramp = gt
		p.process_material = ppm
		var qm := QuadMesh.new()
		qm.size = Vector2(1.4, 1.4)
		qm.material = sm
		p.draw_pass_1 = qm
		p.position = w.pos + Vector3(0, -w.r * 0.6, 0)
		p.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(p)
		_smoke.append(p)


func teleport(xf: Transform3D) -> void:
	_pending_xf = xf
	drifting = false
	air_time = 0.0


func add_boost(amount: float) -> void:
	boost = clampf(boost + amount, 0.0, 1.0)


func kmh() -> float:
	return absf(fwd_speed) * 3.6


func _integrate_forces(state: PhysicsDirectBodyState3D) -> void:
	if _pending_xf != null:
		state.transform = _pending_xf
		state.linear_velocity = Vector3.ZERO
		state.angular_velocity = Vector3.ZERO
		_prev_vel = Vector3.ZERO
		_pending_xf = null
		return
	var dt := state.step
	var xf := state.transform
	var up := xf.basis.y
	var fwd := -xf.basis.z
	var right := xf.basis.x
	var lv := state.linear_velocity
	var av := state.angular_velocity

	# hard hits show up as a sudden change in horizontal velocity since last step
	var dv := lv - _prev_vel
	dv.y = 0.0
	if dv.length() > 9.0:
		crashed.emit(self, dv.length())

	# --- suspension -------------------------------------------------------------
	var space := state.get_space_state()
	var exclude: Array[RID] = [get_rid()]
	var rest := float(T.suspensionRest)
	var mscale := mass / float(T.mass)
	var k := float(T.springK) * mscale
	var c := float(T.damperC) * mscale
	var contacts := 0
	var nsum := Vector3.ZERO
	for w in wheels:
		var origin: Vector3 = xf * (w.pos + Vector3(0, rest, 0))
		var length: float = rest + w.r
		var q := PhysicsRayQueryParameters3D.create(origin, origin - up * length, WorldBuilder.LAYER_WORLD, exclude)
		var hit := space.intersect_ray(q)
		if hit:
			var dist := origin.distance_to(hit.position)
			var comp := length - dist
			var rel: Vector3 = hit.position - xf.origin
			var pv := lv + av.cross(rel)
			var comp_vel := -pv.dot(up)
			var force := clampf(k * comp + c * comp_vel, 0.0, mass * 9.81 * 3.0)
			state.apply_force(up * force, rel)
			w.comp = comp
			w.contact = true
			contacts += 1
			nsum += hit.normal
		else:
			w.comp = 0.0
			w.contact = false
	var was_grounded := grounded
	grounded = contacts >= 2

	# --- handling ---------------------------------------------------------------
	var gn := (nsum / maxf(contacts, 1)).normalized() if contacts > 0 else Vector3.UP
	var f2 := (fwd - gn * fwd.dot(gn)).normalized()
	var r2 := (right - gn * right.dot(gn)).normalized()
	var vf := lv.dot(f2)
	var vr := lv.dot(r2)
	fwd_speed = vf
	var hspeed := Vector2(vf, vr).length()
	slip_deg = rad_to_deg(atan2(vr, absf(vf))) if hspeed > 4.0 else 0.0

	var on := controls_enabled and not disabled
	var thr := throttle if on else 0.0
	var brk := brake if on else 0.0
	var st := steer if on else 0.0
	var hb := handbrake or not on

	boosting = on and boost_input and boost > 0.01 and thr > 0.1
	if boosting:
		boost = maxf(0.0, boost - float(T.boostDrain) * dt)
	var top := float(T.boostMaxSpeed if boosting else T.maxSpeed) * speed_mult

	_update_drift(dt, hb, st, vf)

	if grounded:
		var acc := 0.0
		if thr > 0.0 and vf > -1.0:
			var t := clampf(vf / top, 0.0, 1.0)
			acc += thr * (float(T.accel) + (float(T.boostAccel) if boosting else 0.0)) * (1.0 - t * t)
		elif thr > 0.0:
			acc += thr * float(T.brake)            # throttle while rolling backwards = brake
		if vf > top:
			acc -= (vf - top) * 0.8
		if brk > 0.0:
			if vf > 0.5:
				acc -= brk * float(T.brake)
			else:
				acc -= brk * 9.0 * (1.0 - clampf(-vf / float(T.reverseSpeed), 0.0, 1.0))
		if thr == 0.0 and brk == 0.0:
			acc -= signf(vf) * minf(absf(vf) / dt, float(T.coastDecel))
		if hb:
			acc -= signf(vf) * minf(absf(vf) / dt, 5.0)

		var g := float(T.grip)
		if drifting:
			g = float(T.driftGrip) * (1.0 if handbrake else 1.8)
		elif hb:
			g *= 0.35
		var kill := clampf(g * dt, 0.0, 1.0)
		var dvr := -vr * kill
		var dvf := acc * dt
		if drifting:
			dvf += absf(dvr) * 0.55 * signf(vf)   # keep momentum through a drift
		lv += f2 * dvf + r2 * dvr
		lv -= lv * float(T.dragQuad) * lv.length() * dt
		state.apply_central_force(-gn * float(T.downforce) * vf * vf * mscale)

		# steering: drive the yaw rate towards a target set by speed and grip
		var speed_abs := absf(vf)
		var yaw_max := minf(float(T.yawRateLow), float(T.latAccel) / maxf(speed_abs, 1.0))
		var low := clampf(speed_abs / 5.0, 0.0, 1.0)
		var dir := 1.0 if vf >= -0.5 else -1.0
		var target := -st * yaw_max * low * dir
		if drifting:
			target = -(st * float(T.driftYawRate) * 0.8 + drift_dir * 0.55)
			# stop a drift turning into a spin
			var over := clampf((absf(slip_deg) - 38.0) / 25.0, 0.0, 1.0)
			target += -signf(vr) * over * 2.6
		var cur := av.dot(gn)
		av += gn * (target - cur) * clampf(float(T.yawResponse) * dt, 0.0, 1.0)
		if not was_grounded and air_time > 0.0:
			landed.emit(self, air_time)
			air_time = 0.0
	else:
		air_time += dt
		state.apply_central_force(Vector3.DOWN * float(T.airGravity) * mass)
		# level the car out in the air so it lands on its wheels
		var tilt := up.cross(Vector3.UP)
		av += tilt * 2.5 * dt
		var yaw_part := up * av.dot(up)
		av = yaw_part + (av - yaw_part) * (1.0 - 1.5 * dt)

	state.linear_velocity = lv
	state.angular_velocity = av
	_prev_vel = lv


func _update_drift(dt: float, hb: bool, st: float, vf: float) -> void:
	if not grounded:
		return
	if not drifting:
		var by_brake := handbrake and absf(st) > 0.25 and vf > 12.0
		var by_slip := absf(slip_deg) > 22.0 and vf > 15.0
		if by_brake or by_slip:
			drifting = true
			drift_time = 0.0
			drift_dir = signf(st) if absf(st) > 0.1 else -signf(slip_deg)
	else:
		drift_time += dt
		if drift_time > 0.35 and not handbrake and (absf(slip_deg) < 9.0 or vf < 7.0):
			drifting = false
		elif vf < 4.0:
			drifting = false


func _process(delta: float) -> void:
	_t += delta
	# wheels: follow the suspension, spin with speed, turn with steering
	_vis_steer = lerpf(_vis_steer, steer * deg_to_rad(30.0) * (1.0 - clampf(absf(fwd_speed) / 80.0, 0.0, 0.6)), 1.0 - exp(-12.0 * delta))
	var rest := float(T.suspensionRest)
	for w in wheels:
		var pivot: Node3D = w.pivot
		var y: float = w.pos.y + w.comp if w.contact else w.pos.y - rest * 0.3
		pivot.position.y = lerpf(pivot.position.y, y, 1.0 - exp(-25.0 * delta))
		w.spin += fwd_speed * delta / w.r
		pivot.rotation = Vector3(0, -_vis_steer if w.steer else 0.0, 0)
		(w.mesh as Node3D).rotation = Vector3(-w.spin, 0, 0)
	_tail_mat.emission_energy_multiplier = 5.0 if (brake > 0.1 and fwd_speed > 1.0) or handbrake else 1.4
	for f in _flames:
		f.visible = boosting
		if boosting:
			f.scale = Vector3.ONE * (0.8 + 0.4 * sin(_t * 60.0))
	var smoke_on := grounded and absf(fwd_speed) > 5.0 and (drifting or handbrake)
	for p in _smoke:
		p.emitting = smoke_on
	if _siren_r != null:
		var phase := int(_t * 6.0) % 2 == 0
		_siren_r.emission_energy_multiplier = (9.0 if phase else 0.3) if siren_on else 0.0
		_siren_b.emission_energy_multiplier = (0.3 if phase else 9.0) if siren_on else 0.0


func _on_body_entered(other: Node) -> void:
	var ov := Vector3.ZERO
	if other is RigidBody3D:
		ov = (other as RigidBody3D).linear_velocity
	var rel := (_prev_vel - ov).length()
	hit_something.emit(self, other, rel)
