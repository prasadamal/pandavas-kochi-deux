class_name RoadGraph
extends RefCounted
## Road network from world.json, used by the police to find their way to the player.

var nodes := PackedVector3Array()
var neighbours: Array = []      # Array of Arrays of node indices
var astar := AStar3D.new()


func setup(g: Dictionary) -> void:
	var nv: Array = g.nodes
	var count := nv.size() / 3
	nodes.resize(count)
	neighbours.resize(count)
	for k in count:
		nodes[k] = Vector3(nv[k * 3], nv[k * 3 + 1], nv[k * 3 + 2])
		neighbours[k] = []
		astar.add_point(k, nodes[k])
	var e: Array = g.edges
	for k in range(0, e.size(), 2):
		var a := int(e[k])
		var b := int(e[k + 1])
		astar.connect_points(a, b, true)
		neighbours[a].append(b)
		neighbours[b].append(a)


func nearest(p: Vector3) -> int:
	var best := 0
	var bd := INF
	for k in nodes.size():
		var d := Vector2(nodes[k].x - p.x, nodes[k].z - p.z).length_squared()
		if d < bd:
			bd = d
			best = k
	return best


func path(from: Vector3, to: Vector3) -> PackedVector3Array:
	return astar.get_point_path(nearest(from), nearest(to))


## A transform on the road near p, facing along the road.
func road_transform_near(p: Vector3) -> Transform3D:
	var k := nearest(p)
	var a := nodes[k]
	var dir := Vector3.FORWARD
	if neighbours[k].size() > 0:
		var b := nodes[neighbours[k][0]]
		dir = (b - a)
		dir.y = 0
		dir = dir.normalized()
	return Transform3D(Basis.looking_at(dir, Vector3.UP), a + Vector3(0, 0.6, 0))


## Node index between dmin and dmax away from p, preferring ones in prefer_dir.
func spawn_node(p: Vector3, dmin: float, dmax: float, prefer_dir: Vector3) -> int:
	var best := -1
	var best_score := -INF
	for k in nodes.size():
		var d := nodes[k].distance_to(p)
		if d < dmin or d > dmax:
			continue
		var score := (nodes[k] - p).normalized().dot(prefer_dir) + randf() * 0.5
		if score > best_score:
			best_score = score
			best = k
	return best if best >= 0 else nearest(p)
