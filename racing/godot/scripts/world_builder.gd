class_name WorldBuilder
extends RefCounted
## Turns world.json into Godot nodes: meshes, colliders, lights, sky, water.
## The file uses Godot's own frame (x east, y up, z south), so no conversion is needed here.

const LAYER_WORLD := 1
const LAYER_CARS := 2
const LAYER_PROPS := 4
const LAYER_TRAFFIC := 8

static var mats := {}          # material id -> StandardMaterial3D
static var _wheel_mesh: ArrayMesh
static var _data: Dictionary


static func load_data(path: String) -> Dictionary:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		push_error("Cannot open %s" % path)
		return {}
	_data = JSON.parse_string(f.get_as_text())
	return _data


static func v3(a) -> Vector3:
	return Vector3(a[0], a[1], a[2])


static func col(a) -> Color:
	return Color(a[0], a[1], a[2])


## Yaw is a compass heading (0 = north = -Z), pitch is front-up degrees.
static func basis_from(yaw_deg: float, pitch_deg: float = 0.0) -> Basis:
	return Basis.from_euler(Vector3(deg_to_rad(pitch_deg), deg_to_rad(-yaw_deg), 0.0))


static func build_materials(data: Dictionary) -> void:
	mats.clear()
	for m in data.materials:
		var sm := StandardMaterial3D.new()
		sm.albedo_color = col(m.color)
		sm.roughness = m.rough
		sm.metallic = m.metal
		if m.metal > 0.0:
			sm.metallic_specular = 0.6
		if float(m.emitStrength) > 0.0 or String(m.id).begins_with("siren"):
			sm.emission_enabled = true
			sm.emission = col(m.emit)
			sm.emission_energy_multiplier = float(m.emitStrength)
		if m.twoSided:
			sm.cull_mode = BaseMaterial3D.CULL_DISABLED
		mats[m.id] = sm
	# Godot extras: clear-coat on car paint, rim light on glass.
	var paint: StandardMaterial3D = mats["paint"]
	paint.clearcoat_enabled = true
	paint.clearcoat = 1.0
	paint.clearcoat_roughness = 0.05
	(mats["car_glass"] as StandardMaterial3D).rim_enabled = true


## One ArrayMesh with a surface per part. overrides maps material id -> Material.
static func build_parts(parts: Array, overrides: Dictionary = {}) -> ArrayMesh:
	var mesh := ArrayMesh.new()
	for p in parts:
		var v: Array = p.v
		var idx := PackedInt32Array(p.i)
		var n := v.size() / 3
		var verts := PackedVector3Array()
		verts.resize(n)
		for k in n:
			verts[k] = Vector3(v[k * 3], v[k * 3 + 1], v[k * 3 + 2])
		var normals := PackedVector3Array()
		normals.resize(n)
		for t in range(0, idx.size(), 3):
			var a := idx[t]
			var b := idx[t + 1]
			var c := idx[t + 2]
			# Triangles are clockwise seen from the front, so the outward normal is (c-a) x (b-a).
			var fn := (verts[c] - verts[a]).cross(verts[b] - verts[a])
			normals[a] += fn
			normals[b] += fn
			normals[c] += fn
		for k in n:
			normals[k] = normals[k].normalized()
		var arr := []
		arr.resize(Mesh.ARRAY_MAX)
		arr[Mesh.ARRAY_VERTEX] = verts
		arr[Mesh.ARRAY_NORMAL] = normals
		arr[Mesh.ARRAY_INDEX] = idx
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
		var mat = overrides.get(p.mat, mats.get(p.mat))
		mesh.surface_set_material(mesh.get_surface_count() - 1, mat)
	return mesh


static func wheel_mesh() -> ArrayMesh:
	if _wheel_mesh == null:
		_wheel_mesh = build_parts(_data.wheel)
	return _wheel_mesh


static func build_world(root: Node3D, data: Dictionary) -> void:
	var world := Node3D.new()
	world.name = "World"
	root.add_child(world)
	for ch in data.chunks:
		var mi := MeshInstance3D.new()
		mi.name = "Chunk_" + String(ch.name)
		mi.mesh = build_parts(ch.parts)
		world.add_child(mi)

	var body := StaticBody3D.new()
	body.name = "Colliders"
	body.collision_layer = LAYER_WORLD
	body.collision_mask = 0
	var pm := PhysicsMaterial.new()
	pm.friction = 0.6
	body.physics_material_override = pm
	world.add_child(body)
	for c in data.colliders:
		var cs := CollisionShape3D.new()
		var sh := BoxShape3D.new()
		sh.size = v3(c.s)
		cs.shape = sh
		cs.transform = Transform3D(basis_from(c.yaw, c.pitch), v3(c.p))
		body.add_child(cs)

	for l in data.lights:
		var ol := OmniLight3D.new()
		ol.position = v3(l.p)
		ol.light_color = col(l.c)
		ol.omni_range = l.range
		ol.light_energy = float(l.energy) * 2.2
		ol.omni_attenuation = 1.4
		ol.shadow_enabled = false
		ol.distance_fade_enabled = true
		ol.distance_fade_begin = 260.0
		ol.distance_fade_length = 60.0
		world.add_child(ol)

	_build_water(world, data)


static func _build_water(world: Node3D, data: Dictionary) -> void:
	var w: Dictionary = data.water
	var mi := MeshInstance3D.new()
	mi.name = "Water"
	var pm := PlaneMesh.new()
	pm.size = Vector2(w.size, w.size)
	mi.mesh = pm
	mi.position = Vector3(0, w.y, 0)
	mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	var sh := Shader.new()
	sh.code = """
shader_type spatial;
render_mode specular_schlick_ggx;
uniform vec3 deep : source_color = vec3(0.02, 0.11, 0.14);
uniform vec3 shallow : source_color = vec3(0.06, 0.24, 0.26);
uniform sampler2D n1 : hint_normal, filter_linear_mipmap, repeat_enable;
uniform sampler2D n2 : hint_normal, filter_linear_mipmap, repeat_enable;
varying vec3 wpos;
void vertex() { wpos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz; }
void fragment() {
	vec2 uv = wpos.xz;
	vec3 a = texture(n1, uv * 0.015 + TIME * vec2(0.010, 0.006)).rgb;
	vec3 b = texture(n2, uv * 0.045 - TIME * vec2(0.007, 0.011)).rgb;
	NORMAL_MAP = normalize(mix(a, b, 0.5));
	NORMAL_MAP_DEPTH = 0.7;
	float fres = pow(1.0 - clamp(dot(NORMAL, VIEW), 0.0, 1.0), 3.0);
	ALBEDO = mix(shallow, deep, fres);
	ROUGHNESS = 0.06;
	METALLIC = 0.0;
	SPECULAR = 0.7;
}
"""
	var mat := ShaderMaterial.new()
	mat.shader = sh
	for k in ["n1", "n2"]:
		var nt := NoiseTexture2D.new()
		nt.seamless = true
		nt.as_normal_map = true
		nt.bump_strength = 6.0
		nt.width = 512
		nt.height = 512
		var fn := FastNoiseLite.new()
		fn.frequency = 0.02 if k == "n1" else 0.035
		nt.noise = fn
		mat.set_shader_parameter(k, nt)
	mi.material_override = mat
	world.add_child(mi)


static func build_environment(root: Node3D, data: Dictionary) -> DirectionalLight3D:
	var sky_d: Dictionary = data.sky
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var psm := ProceduralSkyMaterial.new()
	psm.sky_top_color = col(sky_d.top)
	psm.sky_horizon_color = col(sky_d.horizon)
	psm.sky_curve = 0.12
	psm.ground_horizon_color = col(sky_d.horizon).darkened(0.35)
	psm.ground_bottom_color = col(sky_d.ground)
	psm.sun_angle_max = 14.0
	psm.sun_curve = 0.06
	psm.sky_energy_multiplier = 1.0
	var sky := Sky.new()
	sky.sky_material = psm
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.ambient_light_energy = 1.25
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_ACES
	env.tonemap_exposure = 1.05
	env.tonemap_white = 6.0
	env.glow_enabled = true
	env.glow_intensity = 0.7
	env.glow_bloom = 0.05
	env.glow_hdr_threshold = 1.1
	env.glow_blend_mode = Environment.GLOW_BLEND_MODE_SOFTLIGHT
	env.ssao_enabled = true
	env.ssao_radius = 1.4
	env.ssao_intensity = 1.6
	env.ssr_enabled = true
	env.ssr_max_steps = 48
	env.fog_enabled = true
	env.fog_light_color = col(sky_d.fog)
	env.fog_density = 0.0008
	env.fog_sun_scatter = 0.2
	env.fog_sky_affect = 0.25
	env.fog_aerial_perspective = 0.3
	env.adjustment_enabled = true
	env.adjustment_saturation = 1.12
	env.adjustment_contrast = 1.06
	var we := WorldEnvironment.new()
	we.environment = env
	root.add_child(we)

	var sun := DirectionalLight3D.new()
	sun.name = "Sun"
	var h := deg_to_rad(float(data.sun.heading))
	var e := deg_to_rad(float(data.sun.elevation))
	var to_sun := Vector3(sin(h) * cos(e), sin(e), -cos(h) * cos(e))
	sun.basis = Basis.looking_at(-to_sun, Vector3.UP)
	sun.light_color = col(data.sun.color)
	sun.light_energy = float(data.sun.energy) * 1.6
	sun.shadow_enabled = true
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	sun.directional_shadow_max_distance = 320.0
	sun.directional_shadow_blend_splits = true
	sun.shadow_bias = 0.12
	sun.shadow_normal_bias = 2.2
	root.add_child(sun)
	return sun


## Checkpoint gate: two glowing posts and a bar, width w.
static func make_gate(w: float) -> Node3D:
	var g := Node3D.new()
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(1.0, 0.55, 0.15)
	m.emission_enabled = true
	m.emission = Color(1.0, 0.5, 0.1)
	m.emission_energy_multiplier = 5.0
	for s in [-1.0, 1.0]:
		var post := MeshInstance3D.new()
		var cm := CylinderMesh.new()
		cm.top_radius = 0.25
		cm.bottom_radius = 0.25
		cm.height = 7.0
		post.mesh = cm
		post.material_override = m
		post.position = Vector3(s * w * 0.5, 3.5, 0)
		g.add_child(post)
	var bar := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(w, 0.5, 0.5)
	bar.mesh = bm
	bar.material_override = m
	bar.position = Vector3(0, 7.0, 0)
	g.add_child(bar)
	return g
