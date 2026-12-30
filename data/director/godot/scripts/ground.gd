extends RefCounted
# O chao de um lugar, do arquivo .ground que o projeto grava: a colisao e a malha de pontos onde da para andar (docs/studio/director.md).

const CAR := 2
const WIDE := 4
const ROAD := 1
const ROOF := 8

var body: StaticBody3D
var spawn := Vector3.ZERO
var cell := 1.0
var area := Rect2()      # x e z do lugar
var low := 0.0
var feet := AStar3D.new()
var wheels := AStar3D.new()
var parked := {}      # os veiculos deste lugar: quem anda a pe da a volta neles
var patch := {}       # quadra de 4 m -> pontos dela
var chart: Image      # o lugar visto de cima, um ponto por celula: caminho, chao, interior e o resto escuro
var spots := {}       # nome -> ponto, os que vieram no arquivo do lugar


func open(path: String) -> bool:
	var b := FileAccess.get_file_as_bytes(path)
	if b.size() < 64 or b.slice(0, 4).get_string_from_ascii() != "KGR1":
		return false
	var tiles := b.decode_s32(8)
	var floats := b.decode_s32(12)
	var n := b.decode_s32(16)
	cell = b.decode_float(20)
	var x0 := b.decode_float(24)
	var z0 := b.decode_float(28)
	var w := b.decode_s32(32)
	var h := b.decode_s32(36)
	var json := b.decode_s32(40)
	area = Rect2(x0, z0, w * cell, h * cell)
	spawn = Vector3(b.decode_float(44), b.decode_float(48), b.decode_float(52))
	var sizes := b.slice(64, 64 + tiles * 4).to_int32_array()
	var at := 64 + tiles * 4
	body = StaticBody3D.new()
	body.name = "Ground"
	for size in sizes:
		var f := b.slice(at, at + size * 4).to_float32_array()
		at += size * 4
		var points := PackedVector3Array()
		points.resize(size / 3)
		for i in points.size():
			points[i] = Vector3(f[3 * i], f[3 * i + 1], f[3 * i + 2])
		var shape := ConcavePolygonShape3D.new()
		shape.backface_collision = true
		shape.set_faces(points)
		var node := CollisionShape3D.new()
		node.shape = shape
		body.add_child(node)
	_fence()
	at = 64 + tiles * 4 + floats * 4
	var cells := b.slice(at, at + n * 4).to_int32_array()
	var heights := b.slice(at + n * 4, at + n * 8).to_float32_array()
	var links := b.slice(at + n * 8, at + n * 24).to_int32_array()
	var marks := b.slice(at + n * 24 + json, at + n * 25 + json)
	var info: Variant = JSON.parse_string(b.slice(at + n * 24, at + n * 24 + json).get_string_from_utf8()) if json > 0 else null
	spots = info if info is Dictionary else {}
	_draw_chart(w, h, cells, heights, marks)
	feet.reserve_space(maxi(n, 1))
	low = spawn.y
	for i in n:
		low = minf(low, heights[i])
		var p := Vector3(x0 + (cells[i] % w + 0.5) * cell, heights[i], z0 + (cells[i] / w + 0.5) * cell)
		feet.add_point(i, p, 1.0 if marks[i] & CAR else 1.6)      # longe das paredes quando da
		if marks[i] & CAR:
			wheels.add_point(i, p, 1.0 if marks[i] & WIDE else 5.0)
	for i in n:
		var east := links[4 * i]
		var south := links[4 * i + 1]
		_join(i, east, marks)
		_join(i, south, marks)
		if east >= 0 and south >= 0:
			var a := links[4 * east + 1]
			if a >= 0 and a == links[4 * south]:
				_join(i, a, marks)
				_join(east, south, marks)
	return true


func _draw_chart(w: int, h: int, cells: PackedInt32Array, heights: PackedFloat32Array, marks: PackedByteArray) -> void:
	var paint := PackedByteArray()
	paint.resize(maxi(w * h, 1) * 4)
	for i in range(0, paint.size(), 4):
		paint[i] = 38
		paint[i + 1] = 44
		paint[i + 2] = 52
		paint[i + 3] = 255
	for i in cells.size():
		var at := cells[i] * 4
		if at < 0 or at + 3 >= paint.size():
			continue
		var c := [186, 160, 116] if marks[i] & ROAD else [128, 98, 74] if marks[i] & ROOF else [96, 118, 72]
		var k := 1.0 if marks[i] & (ROAD | ROOF) else clampf(0.86 + (heights[i] - spawn.y) * 0.03, 0.62, 1.3)
		for e in 3:
			paint[at + e] = clampi(int(c[e] * k), 0, 255)
	chart = Image.create_from_data(maxi(w, 1), maxi(h, 1), false, Image.FORMAT_RGBA8, paint)


func _fence() -> void:      # ninguem cai da borda do lugar
	for side in [[Vector3.RIGHT, area.position.x], [Vector3.LEFT, -area.end.x], [Vector3.BACK, area.position.y], [Vector3.FORWARD, -area.end.y]]:
		var wall := WorldBoundaryShape3D.new()
		wall.plane = Plane(side[0], side[1])
		var node := CollisionShape3D.new()
		node.shape = wall
		body.add_child(node)


func _join(a: int, b: int, marks: PackedByteArray) -> void:
	if b < 0:
		return
	feet.connect_points(a, b)
	if marks[a] & CAR and marks[b] & CAR:
		wheels.connect_points(a, b)


func way(from: Vector3, to: Vector3, car := false) -> PackedVector3Array:
	var net := wheels if car else feet
	if net.get_point_count() == 0:
		return PackedVector3Array()
	var shut := [] if car else _under_cars()
	for i in shut:
		feet.set_point_disabled(i, true)
	var path := net.get_point_path(net.get_closest_point(from), net.get_closest_point(to), true)
	for i in shut:
		feet.set_point_disabled(i, false)
	return path


func _under_cars() -> Array:
	if patch.is_empty():
		for i in feet.get_point_ids():
			var p := feet.get_point_position(i)
			patch.get_or_add(Vector2i(floori(p.x / 4), floori(p.z / 4)), []).append(i)
	var out := []
	for c in parked.values():
		var back: Transform3D = c.global_transform.affine_inverse()
		var x := maxf(absf(c.info.low[0]), absf(c.info.high[0])) + 0.45
		var at := Vector2i(floori(c.global_position.x / 4), floori(c.global_position.z / 4))
		for a in range(-2, 3):
			for b in range(-2, 3):
				for i in patch.get(at + Vector2i(a, b), []):
					var q: Vector3 = back * feet.get_point_position(i)
					if absf(q.x) < x and q.z > c.info.low[2] - 0.45 and q.z < c.info.high[2] + 0.45 and absf(q.y) < 2.5:
						out.append(i)
	return out


func snap(p: Vector3) -> Vector3:
	return feet.get_point_position(feet.get_closest_point(p)) if feet.get_point_count() else p
