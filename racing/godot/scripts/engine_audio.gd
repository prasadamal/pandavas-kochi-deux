class_name EngineAudio
extends Node
## All sound is synthesised: engine note from a fake gearbox, tyre squeal, boost roar
## and a two-tone siren. No audio files needed.

var car: Car
var siren_level := 0.0     # 0..1, set by the game from the nearest police car

const RATE := 22050.0
const GEARS := [0.0, 14.0, 27.0, 40.0, 53.0, 66.0, 999.0]

var _player: AudioStreamPlayer
var _pb: AudioStreamGeneratorPlayback
var _ph := 0.0
var _ph2 := 0.0
var _siren_ph := 0.0
var _siren_t := 0.0
var _noise_lp := 0.0
var _squeal_lp := 0.0
var _rpm := 900.0
var gear := 1


func _ready() -> void:
	var gen := AudioStreamGenerator.new()
	gen.mix_rate = RATE
	gen.buffer_length = 0.12
	_player = AudioStreamPlayer.new()
	_player.stream = gen
	_player.volume_db = -6.0
	add_child(_player)
	_player.play()
	_pb = _player.get_stream_playback()


func _process(delta: float) -> void:
	if car == null or _pb == null:
		return
	var spd := absf(car.fwd_speed)
	gear = 1
	while gear < GEARS.size() - 2 and spd > GEARS[gear]:
		gear += 1
	var lo: float = GEARS[gear - 1]
	var hi: float = GEARS[gear] if gear < GEARS.size() - 1 else 80.0
	var t := clampf((spd - lo) / maxf(hi - lo, 1.0), 0.0, 1.0)
	var target_rpm := 1500.0 + t * 5200.0 if car.throttle > 0.05 or spd > 2.0 else 900.0
	if not car.grounded and car.throttle > 0.1:
		target_rpm = 7200.0
	_rpm = lerpf(_rpm, target_rpm, 1.0 - exp(-10.0 * delta))
	var load := 0.55 + 0.45 * car.throttle
	var squeal := 0.0
	if car.grounded and (car.drifting or (car.handbrake and spd > 8.0)):
		squeal = clampf(spd / 30.0, 0.2, 1.0) * 0.32
	var roar := 0.25 if car.boosting else 0.0
	_siren_t += delta
	var frames := _pb.get_frames_available()
	var f1 := _rpm / 60.0 * 2.0
	var inc := TAU * f1 / RATE
	var siren_f := 720.0 if fmod(_siren_t, 1.0) < 0.5 else 960.0
	for _i in frames:
		_ph = fmod(_ph + inc, TAU)
		_ph2 = fmod(_ph2 + inc * 0.5, TAU)
		var s := sin(_ph) * 0.45 + sin(_ph * 2.0) * 0.22 + sin(_ph * 3.0) * 0.12 + sin(_ph2) * 0.25
		s = clampf(s * 1.6, -1.0, 1.0) * 0.32 * load
		var nz := randf() * 2.0 - 1.0
		_noise_lp += (nz - _noise_lp) * 0.08
		s += _noise_lp * (0.10 + roar)
		if squeal > 0.0:
			_squeal_lp += (nz - _squeal_lp) * 0.6
			s += sin(_ph * 9.3) * _squeal_lp * squeal
		if siren_level > 0.01:
			_siren_ph = fmod(_siren_ph + TAU * siren_f / RATE, TAU)
			s += (1.0 if sin(_siren_ph) > 0.0 else -1.0) * 0.08 * siren_level
		_pb.push_frame(Vector2(s, s))
