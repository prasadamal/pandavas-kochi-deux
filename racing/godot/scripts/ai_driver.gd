class_name AIDriver
extends RefCounted
## Drives a Car: follows a path (racers, patrols) or hunts a target (police).

var car: Car
var mode := "path"             # path / chase / idle
var pts := PackedVector3Array()
var closed := true
var idx := 0
var lane_offset := 0.0
var cruise := 30.0
var corner_speed := 15.0
var target: Car
var graph: RoadGraph

var _chase_pts := PackedVector3Array()
var _chase_idx := 0
var _repath := 0.0
var _stuck := 0.0
var _reverse := 0.0
var _stuck_count := 0
var _ai_boost_regen := 0.05
var _space: PhysicsDirectSpaceState3D


func set_path(points: PackedVector3Array, is_closed: bool) -> void:
	pts = points
	closed = is_closed
	idx = _nearest_index(pts, car.global_position)


func _nearest_index(p: PackedVector3Array, pos: Vector3) -> int:
	var best := 0
	var bd := INF
	for k in p.size():
		var d := p[k].distance_squared_to(pos)
		if d < bd:
			bd = d
			best = k
	return best


func step(dt: float, space: PhysicsDirectSpaceState3D) -> void:
	if car == null or car.disabled:
		return
	_space = space
	car.add_boost(_ai_boost_regen * dt)
	if not car.controls_enabled:
		_stuck = 0.0
		_reverse = 0.0
		return
	if mode == "idle":
		car.throttle = 0.0
		car.brake = 1.0
		car.steer = 0.0
		return
	if _reverse > 0.0:
		_reverse -= dt
		car.throttle = 0.0
		car.brake = 1.0
		car.handbrake = false
		car.boost_input = false
		return

	var goal := Vector3.ZERO
	var desired := cruise
	if mode == "chase" and target != null:
		var tp := target.global_position
		var d := car.global_position.distance_to(tp)
		var direct := d < 70.0 and _line_of_sight(space, tp)
		if direct:
			var lead := clampf(d / 35.0, 0.15, 1.2)
			goal = tp + target.linear_velocity * lead
			desired = 95.0
		else:
			_repath -= dt
			if _repath <= 0.0 or _chase_pts.size() < 2:
				_chase_pts = graph.path(car.global_position, tp)
				_chase_pts.append(tp)
				_chase_idx = 0
				_repath = 0.7
			var r := _follow(_chase_pts, false, _chase_idx, 55.0)
			goal = r[0]
			desired = r[1]
			_chase_idx = r[2]
	else:
		var r := _follow(pts, closed, idx, cruise)
		goal = r[0]
		desired = r[1]
		idx = r[2]
	_drive_to(goal, desired, dt)


## Returns [goal point, desired speed, new index].
func _follow(p: PackedVector3Array, is_closed: bool, i: int, top: float) -> Array:
	var n := p.size()
	if n == 0:
		return [car.global_position, 0.0, 0]
	var pos := car.global_position
	for _k in 12:
		var nxt := (i + 1) % n if is_closed else mini(i + 1, n - 1)
		if nxt == i:
			break
		if pos.distance_squared_to(p[nxt]) < pos.distance_squared_to(p[i]) or pos.distance_to(p[i]) < 6.0:
			i = nxt
		else:
			break
	var spacing := maxf(1.0, p[0].distance_to(p[mini(1, n - 1)]))
	var look := 9.0 + absf(car.fwd_speed) * 0.45
	var ahead := int(ceil(look / spacing))
	var gi := (i + ahead) % n if is_closed else mini(i + ahead, n - 1)
	var goal := p[gi]
	if lane_offset != 0.0:
		var nb := (gi + 1) % n if is_closed else mini(gi + 1, n - 1)
		var d := (p[nb] - p[gi]) if nb != gi else (p[gi] - p[maxi(gi - 1, 0)])
		d.y = 0.0
		if d.length() > 0.01:
			var right := d.normalized().cross(Vector3.UP)
			goal += right * lane_offset
	# slow for corners: largest heading change over the next stretch of road
	var turn := 0.0
	var i0 := i
	var i1 := (i + 1) % n if is_closed else mini(i + 1, n - 1)
	var d0 := (p[i1] - p[i0])
	d0.y = 0.0
	if d0.length() > 0.01:
		d0 = d0.normalized()
		var steps := int(ceil((20.0 + absf(car.fwd_speed) * 1.6) / spacing))
		for s in range(2, steps, 2):
			var a := (i + s) % n if is_closed else mini(i + s, n - 1)
			var b := (a + 1) % n if is_closed else mini(a + 1, n - 1)
			if a == b:
				break
			var d1 := p[b] - p[a]
			d1.y = 0.0
			if d1.length() < 0.01:
				continue
			turn = maxf(turn, acos(clampf(d0.dot(d1.normalized()), -1.0, 1.0)))
	var desired := lerpf(top, corner_speed, clampf(turn / 1.3, 0.0, 1.0))
	if not is_closed and gi == n - 1 and mode != "chase":
		desired = minf(desired, pos.distance_to(goal) * 0.6)
	return [goal, desired, i]


func _drive_to(goal: Vector3, desired: float, dt: float) -> void:
	goal += _avoid_offset()
	var local := car.global_transform.affine_inverse() * goal
	var ang := atan2(local.x, -local.z)
	var v := car.fwd_speed
	car.steer = clampf(ang * 2.0, -1.0, 1.0)
	car.handbrake = false
	if absf(ang) > 2.0 and v < 8.0:
		# the goal is behind: back up while turning
		car.throttle = 0.0
		car.brake = 1.0
		car.steer = -signf(ang)
		return
	if v < desired - 1.0:
		car.throttle = 1.0
		car.brake = 0.0
	elif v > desired + 3.0:
		car.throttle = 0.0
		car.brake = clampf((v - desired) / 12.0, 0.15, 1.0)
	else:
		car.throttle = 0.35
		car.brake = 0.0
	if absf(ang) > 0.9 and v > 18.0:
		car.throttle = 0.2
		car.handbrake = mode == "chase"
	car.boost_input = absf(ang) < 0.12 and v > 20.0 and car.boost > 0.25 and desired > v + 4.0

	# stuck against something: reverse for a moment
	if car.throttle > 0.5 and absf(v) < 1.5:
		_stuck += dt
		if _stuck > 1.3:
			_stuck = 0.0
			_stuck_count += 1
			_reverse = 1.1
	else:
		_stuck = maxf(0.0, _stuck - dt)
		if absf(v) > 8.0:
			_stuck_count = 0


## Sideways nudge to steer around traffic and other cars ahead (overtake on the right).
func _avoid_offset() -> Vector3:
	if _space == null:
		return Vector3.ZERO
	var xf := car.global_transform
	var fwd := -xf.basis.z
	var right := xf.basis.x
	var reach := clampf(absf(car.fwd_speed) * 1.3, 12.0, 45.0)
	var ex: Array[RID] = [car.get_rid()]
	if mode == "chase" and target != null and target.global_position.distance_to(xf.origin) < 45.0:
		ex.append(target.get_rid())   # police want to hit the player, not avoid them
	var best_d := INF
	var side := 0.0
	for lat in [0.0, -0.9, 0.9]:
		var from: Vector3 = xf.origin + Vector3.UP * 0.8 + fwd * 2.6 + right * lat
		var q := PhysicsRayQueryParameters3D.create(from, from + fwd * reach,
			WorldBuilder.LAYER_CARS | WorldBuilder.LAYER_TRAFFIC, ex)
		var hit := _space.intersect_ray(q)
		if hit and from.distance_to(hit.position) < best_d:
			best_d = from.distance_to(hit.position)
			var hx: float = ((hit.collider as Node3D).global_position - xf.origin).dot(right)
			side = -signf(hx) if absf(hx) > 0.4 else 1.0
	if best_d == INF:
		return Vector3.ZERO
	var strength := clampf(1.3 - best_d / reach, 0.3, 1.0)
	return right * side * 5.0 * strength


func stuck_too_long() -> bool:
	return _stuck_count >= 3


func clear_stuck() -> void:
	_stuck_count = 0
	_reverse = 0.0


func _line_of_sight(space: PhysicsDirectSpaceState3D, tp: Vector3) -> bool:
	var q := PhysicsRayQueryParameters3D.create(car.global_position + Vector3.UP * 1.2, tp + Vector3.UP * 1.2, WorldBuilder.LAYER_WORLD)
	return space.intersect_ray(q).is_empty()
