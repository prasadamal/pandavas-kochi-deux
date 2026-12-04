class_name Traffic
extends Node3D
## Civilian traffic. Each car is a rigid body steered along a lane loop by setting its
## velocity. When something hits it hard it becomes a free physics body (a wreck)
## and respawns a while later, out of the player's sight.

signal takedown(car: RigidBody3D, by: Car, rel_speed: float)

var cars: Array = []     # Dictionaries
var player: Car
var camera: Camera3D
var _data: Dictionary
var _paints: Array = []


func setup(data: Dictionary) -> void:
	_data = data
	var tp: Array = data.paints.traffic
	for k in range(0, tp.size(), 3):
		_paints.append(Color(tp[k], tp[k + 1], tp[k + 2]))
	var specs := {}
	for c in data.cars:
		specs[c.id] = c
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for path in data.paths:
		if path.kind != "traffic":
			continue
		var pv: Array = path.pts
		var pts := PackedVector3Array()
		for k in range(0, pv.size(), 3):
			pts.append(Vector3(pv[k], pv[k + 1], pv[k + 2]))
		var length := 0.0
		for k in pts.size():
			length += pts[k].distance_to(pts[(k + 1) % pts.size()])
		var on_ring := String(path.name).begins_with("ring")
		var count := int(length / (95.0 if on_ring else 120.0))
		for n in count:
			var model := "hatch"
			var r := rng.randf()
			if on_ring and r < 0.14:
				model = "bus"
			elif on_ring and r < 0.26:
				model = "truck"
			elif r < 0.55:
				model = "auto"
			var start := int(float(n) / count * pts.size() + rng.randi_range(0, 3)) % pts.size()
			_spawn(specs[model], pts, start, float(path.speed) * rng.randf_range(0.85, 1.1))


func _spawn(spec: Dictionary, pts: PackedVector3Array, start: int, speed: float) -> void:
	var b := RigidBody3D.new()
	b.mass = float(spec.mass)
	b.collision_layer = WorldBuilder.LAYER_TRAFFIC
	b.collision_mask = WorldBuilder.LAYER_WORLD | WorldBuilder.LAYER_CARS | WorldBuilder.LAYER_TRAFFIC | WorldBuilder.LAYER_PROPS
	b.axis_lock_angular_x = true
	b.axis_lock_angular_z = true
	b.can_sleep = false
	var pm := PhysicsMaterial.new()
	pm.friction = 0.0
	b.physics_material_override = pm
	b.set_meta("traffic", true)
	var paint := (WorldBuilder.mats["paint"] as StandardMaterial3D).duplicate() as StandardMaterial3D
	paint.albedo_color = _paints[randi() % _paints.size()]
	if spec.id == "auto":
		paint.albedo_color = Color(0.95, 0.75, 0.1)
	elif spec.id == "bus":
		paint.albedo_color = [Color(0.85, 0.2, 0.1), Color(0.1, 0.45, 0.3), Color(0.9, 0.9, 0.85)][randi() % 3]
	paint.metallic = 0.2
	var mi := MeshInstance3D.new()
	mi.mesh = WorldBuilder.build_parts(spec.parts, {"paint": paint})
	b.add_child(mi)
	# collider reaches down to the ground (no suspension on traffic)
	var cs := CollisionShape3D.new()
	var sh := BoxShape3D.new()
	var s := WorldBuilder.v3(spec.collider.s)
	var p := WorldBuilder.v3(spec.collider.p)
	var bottom := p.y - s.y * 0.5
	sh.size = Vector3(s.x, s.y + bottom - 0.05, s.z)
	cs.shape = sh
	cs.position = Vector3(p.x, (p.y + s.y * 0.5 + 0.05) * 0.5, p.z)
	b.add_child(cs)
	var wm := WorldBuilder.wheel_mesh()
	var wheel_nodes := []
	for w in spec.wheels:
		var wmi := MeshInstance3D.new()
		wmi.mesh = wm
		wmi.scale = Vector3(w.w, w.r, w.r)
		wmi.position = WorldBuilder.v3(w.p)
		b.add_child(wmi)
		wheel_nodes.append(wmi)
	add_child(b)
	var c := {"body": b, "pts": pts, "i": start, "speed": speed, "v": speed, "wrecked": false,
		"respawn": 0.0, "blocked": 0.0, "wheels": wheel_nodes, "r": float(spec.wheels[0].r),
		"len": s.z, "spin": 0.0}
	b.set_meta("traffic_rec", c)
	_place(c, start)
	cars.append(c)


func _place(c: Dictionary, i: int) -> void:
	var pts: PackedVector3Array = c.pts
	var a := pts[i]
	var b := pts[(i + 1) % pts.size()]
	var dir := (b - a).normalized()
	var body: RigidBody3D = c.body
	body.global_transform = Transform3D(Basis.looking_at(dir, Vector3.UP), a + Vector3(0, 0.05, 0))
	body.linear_velocity = dir * c.speed
	body.angular_velocity = Vector3.ZERO
	c.i = (i + 1) % pts.size()
	c.v = c.speed
	c.wrecked = false
	c.blocked = 0.0
	body.axis_lock_angular_x = true
	body.axis_lock_angular_z = true
	(body.physics_material_override as PhysicsMaterial).friction = 0.0


func wreck(body: RigidBody3D, by: Car, rel_speed: float, impulse: Vector3) -> void:
	var c: Dictionary = body.get_meta("traffic_rec")
	if c.wrecked:
		return
	c.wrecked = true
	c.respawn = 9.0
	body.axis_lock_angular_x = false
	body.axis_lock_angular_z = false
	(body.physics_material_override as PhysicsMaterial).friction = 0.7
	body.apply_central_impulse(impulse)
	body.apply_torque_impulse(Vector3(randf_range(-1, 1), randf_range(-0.5, 0.5), randf_range(-1, 1)) * body.mass * 1.5)
	takedown.emit(body, by, rel_speed)


func _physics_process(dt: float) -> void:
	var space := get_world_3d().direct_space_state
	var ppos := player.global_position if player else Vector3.ZERO
	for c in cars:
		var body: RigidBody3D = c.body
		if c.wrecked:
			c.respawn -= dt
			if c.respawn <= 0.0 and body.global_position.distance_to(ppos) > 90.0 and not _visible(body.global_position):
				_respawn_far(c, ppos)
			continue
		var pts: PackedVector3Array = c.pts
		var n := pts.size()
		var pos := body.global_position
		# advance along the loop
		for _k in 4:
			if Vector2(pts[c.i].x - pos.x, pts[c.i].z - pos.z).length() < 5.0:
				c.i = (c.i + 1) % n
		var goal := pts[(c.i + 1) % n]
		var dir := goal - pos
		dir.y = 0.0
		dir = dir.normalized()
		# brake for anything in front
		var fwd := -body.global_transform.basis.z
		var from: Vector3 = pos + Vector3.UP * 0.9 + fwd * (c.len * 0.5 + 0.3)
		var ex: Array[RID] = [body.get_rid()]
		var q := PhysicsRayQueryParameters3D.create(from, from + fwd * 13.0,
			WorldBuilder.LAYER_CARS | WorldBuilder.LAYER_TRAFFIC, ex)
		var blocked := not space.intersect_ray(q).is_empty()
		var want: float = c.speed
		if blocked:
			c.blocked += dt
			want = 0.0 if c.blocked < 5.0 else 3.0
		else:
			c.blocked = 0.0
		c.v = move_toward(c.v, want, (9.0 if want < c.v else 3.5) * dt)
		var lv := body.linear_velocity
		body.linear_velocity = Vector3(dir.x * c.v, minf(lv.y, 2.0), dir.z * c.v)
		var cross_y := fwd.cross(dir).y
		var ang := atan2(cross_y, fwd.dot(dir))
		body.angular_velocity = Vector3(0, ang * 5.0, 0)
		# fell off the world, or got pushed off its lane
		if pos.y < -2.0 or pos.distance_to(pts[c.i]) > 30.0:
			_respawn_far(c, ppos)
		c.spin += c.v * dt / c.r
		for w in c.wheels:
			(w as Node3D).rotation.x = -c.spin


func _visible(p: Vector3) -> bool:
	if camera == null:
		return false
	return not camera.is_position_behind(p) and camera.global_position.distance_to(p) < 260.0


func _respawn_far(c: Dictionary, ppos: Vector3) -> void:
	var pts: PackedVector3Array = c.pts
	for _try in 12:
		var i := randi() % pts.size()
		var d := pts[i].distance_to(ppos)
		if d > 110.0 and not _visible(pts[i]):
			_place(c, i)
			return


func nearby(p: Vector3, radius: float) -> Array:
	var out := []
	for c in cars:
		if not c.wrecked and (c.body as Node3D).global_position.distance_squared_to(p) < radius * radius:
			out.append(c)
	return out
