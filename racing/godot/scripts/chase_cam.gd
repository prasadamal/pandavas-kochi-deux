class_name ChaseCam
extends Camera3D
## Chase camera with speed-based distance and field of view, drift lag and shake.
## C cycles: far chase, near chase, bumper.

var target: Car
var mode := 0
var shake := 0.0
var _yaw := 0.0
var _pos := Vector3.ZERO
var _placed := false
var _fov := 68.0


func _ready() -> void:
	near = 0.15
	far = 3500.0
	current = true


func cycle() -> void:
	mode = (mode + 1) % 3


func snap() -> void:
	_placed = false


func _physics_process(delta: float) -> void:
	# Follow in the physics step so the car and the camera move in lockstep.
	if target == null:
		return
	var xf := target.global_transform
	var fwd := -xf.basis.z
	fwd.y = 0.0
	if fwd.length() < 0.01:
		fwd = Vector3.FORWARD
	fwd = fwd.normalized()
	var car_yaw := atan2(-fwd.x, -fwd.z)
	if not _placed:
		_yaw = car_yaw
	_yaw = lerp_angle(_yaw, car_yaw, 1.0 - exp(-(3.5 if target.drifting else 6.0) * delta))
	var cam_fwd := Vector3(-sin(_yaw), 0, -cos(_yaw))
	var spd := absf(target.fwd_speed)
	var dist := 7.0 + spd * 0.035
	var height := 2.4 + spd * 0.006
	if mode == 1:
		dist *= 0.7
		height *= 0.8
	var desired := target.global_position - cam_fwd * dist + Vector3.UP * height
	var look := target.global_position + cam_fwd * 5.0 + Vector3.UP * 1.1
	if mode == 2:
		desired = target.global_position + xf.basis.y * 1.05 - xf.basis.z * 0.6
		look = desired + -xf.basis.z * 10.0
		_pos = desired
	elif not _placed:
		_pos = desired
	else:
		_pos = _pos.lerp(desired, 1.0 - exp(-10.0 * delta))
		# never let the camera dip into the road
		_pos.y = maxf(_pos.y, target.global_position.y + 0.8)
	_placed = true
	var shake_off := Vector3.ZERO
	if shake > 0.0:
		shake = maxf(0.0, shake - delta * 1.8)
		shake_off = Vector3(randf_range(-1, 1), randf_range(-1, 1), randf_range(-1, 1)) * shake * 0.35
	if target.boosting:
		shake_off += Vector3(randf_range(-1, 1), randf_range(-1, 1), 0) * 0.03
	global_position = _pos + shake_off
	look_at(look + shake_off * 0.5, Vector3.UP)
	var want_fov := 64.0 + spd * 0.22 + (10.0 if target.boosting else 0.0)
	_fov = lerpf(_fov, clampf(want_fov, 60.0, 98.0), 1.0 - exp(-4.0 * delta))
	fov = _fov
