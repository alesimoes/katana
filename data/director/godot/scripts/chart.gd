extends Control
# O mapa. O pequeno, no canto, e o dos jogos: o jogador parado no centro, a frente da camera sempre para cima e o lugar girando em volta; o objetivo que esta
# fora do alcance fica preso na borda, e um N corre a borda mostrando o norte. O grande (M) mostra o lugar inteiro, com o norte para cima.
# O desenho do chao vem de ground.gd.

const Words := preload("res://scripts/words.gd")
const GOLD := Color(1, 0.84, 0.3)
const BACK := Color(0.15, 0.17, 0.2)

var main: Node
var whole := false
var span := 90.0      # metros de lado do mapa pequeno
var ground: RefCounted
var picture: ImageTexture


func _ready() -> void:
	clip_contents = whole      # no redondo, o N e o bico do objetivo passam um pouco da borda
	mouse_filter = Control.MOUSE_FILTER_IGNORE


func _process(_delta: float) -> void:
	if visible:
		queue_redraw()


func _draw() -> void:
	if main == null or main.ground == null or main.ground.chart == null:
		return
	if ground != main.ground:
		ground = main.ground
		var edge := Image.create(ground.chart.get_width() + 2, ground.chart.get_height() + 2, false, ground.chart.get_format())      # borda escura: fora do lugar nao ha chao
		edge.fill(BACK)
		edge.blit_rect(ground.chart, Rect2i(Vector2i.ZERO, ground.chart.get_size()), Vector2i.ONE)
		picture = ImageTexture.create_from_image(edge)
	if whole:
		_draw_whole()
	else:
		_draw_round()


func _heading() -> float:      # para onde o corpo, ou o carro, esta virado
	return main.player.car.global_rotation.y if main.player.car else main.player.global_rotation.y


func _draw_round() -> void:
	var me: Vector3 = main.player.global_position
	var wide := lerpf(span, span * 2.0, clampf(main.player.car.linear_velocity.length() / 25.0, 0.0, 1.0)) if main.player.car else span
	var mid := size / 2
	var r := minf(size.x, size.y) / 2 - 4.0
	var scale_ := r * 2.0 / wide
	var turn: float = main.player.pivot.global_rotation.y      # a camera olha para (-sen, -cos): girado disto, fica para cima
	var put := func(p: Vector3) -> Vector2: return (Vector2(p.x - me.x, p.z - me.z) * scale_).rotated(turn) + mid
	var points := PackedVector2Array()
	var uv := PackedVector2Array()
	var area: Rect2 = ground.area
	var cells := Vector2(ground.chart.get_size())
	for i in 64:
		var d := Vector2.from_angle(TAU * i / 64.0) * r
		points.append(mid + d)
		var at := (Vector2(me.x, me.z) + d.rotated(-turn) / scale_ - area.position) / area.size * cells
		uv.append((at + Vector2.ONE) / (cells + Vector2(2, 2)))
	draw_circle(mid, r + 4.0, Color(0, 0, 0, 0.55))
	draw_colored_polygon(points, Color.WHITE, uv, picture)
	for d in main.doors:
		var p: Vector2 = put.call(d.pos)
		if p.distance_to(mid) < r - 5.0:
			draw_rect(Rect2(p - Vector2(3, 3), Vector2(6, 6)), Color(0.85, 0.9, 1))
	for id in main.people:
		var p: Vector2 = put.call(main.people[id].global_position)
		if not main.foes.has(main.people[id]) and p.distance_to(mid) < r - 5.0:
			_dot(p, 4, Color(0.55, 0.8, 1))
	for f in main.foes:
		var p: Vector2 = put.call(f.global_position)
		if not f.down and p.distance_to(mid) < r - 5.0:
			_dot(p, 4.5, Color(1, 0.3, 0.22))
	draw_arc(mid, r, 0, TAU, 72, Color(1, 1, 1, 0.75), 2.5, true)
	_north(mid + Vector2(0, -r).rotated(turn))
	var t: Dictionary = main.target()
	if not t.is_empty():
		var off: Vector2 = put.call(t.pos) - mid
		if off.length() > r - 9.0:      # longe: na borda, com um bico para fora
			var way := off.normalized()
			var side := way.orthogonal()
			off = way * (r - 6.0)
			draw_colored_polygon(PackedVector2Array([mid + way * (r + 8.0), mid + off + side * 7.5, mid + off - side * 7.5]), Color(0, 0, 0, 0.7))
			draw_colored_polygon(PackedVector2Array([mid + way * (r + 5.5), mid + off + side * 5.5, mid + off - side * 5.5]), GOLD)
		_dot(mid + off, 6, GOLD)
	_arrow(mid, turn)


func _draw_whole() -> void:
	var area: Rect2 = ground.area
	var scale_ := minf(size.x / area.size.x, size.y / area.size.y)
	var mid := area.get_center()
	var put := func(p: Vector3) -> Vector2: return (Vector2(p.x, p.z) - mid) * scale_ + size / 2
	draw_rect(Rect2(Vector2.ZERO, size), Color(0.11, 0.13, 0.15, 0.95))
	draw_texture_rect_region(picture, Rect2((area.position - mid) * scale_ + size / 2, area.size * scale_), Rect2(Vector2.ONE, ground.chart.get_size()))
	var font := get_theme_default_font()
	for id in ground.spots:
		var label := Words.spot(id)
		var q: Variant = ground.spots[id]
		if label != "" and q is Array and q.size() >= 2:
			var at: Vector2 = put.call(Vector3(q[0], 0, q[-1]))
			var wide := font.get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, 17).x
			draw_circle(at, 3, Color(1, 1, 1, 0.9))
			draw_string_outline(font, at + Vector2(-wide / 2, -8), label, HORIZONTAL_ALIGNMENT_LEFT, -1, 17, 5, Color(0, 0, 0, 0.85))
			draw_string(font, at + Vector2(-wide / 2, -8), label, HORIZONTAL_ALIGNMENT_LEFT, -1, 17)
	for d in main.doors:
		draw_rect(Rect2(put.call(d.pos) - Vector2(3, 3), Vector2(6, 6)), Color(0.85, 0.9, 1))
	for id in main.people:
		if not main.foes.has(main.people[id]):
			_dot(put.call(main.people[id].global_position), 4, Color(0.55, 0.8, 1))
	for f in main.foes:
		if not f.down:
			_dot(put.call(f.global_position), 4.5, Color(1, 0.3, 0.22))
	var t: Dictionary = main.target()
	if not t.is_empty():
		var at: Vector2 = put.call(t.pos)
		_dot(at.clamp(Vector2(8, 8), size - Vector2(8, 8)), 6, GOLD)
	_arrow(put.call(main.player.global_position), 0.0)
	_north(Vector2(size.x - 24, 24))
	draw_rect(Rect2(Vector2.ZERO, size), Color(1, 1, 1, 0.35), false, 2)


func _arrow(here: Vector2, turn: float) -> void:      # o jogador; turn: quanto o mapa esta girado
	var front := Vector2(0, -1).rotated(turn - _heading())
	var side := front.orthogonal()
	for k in [[13.0, 8.0, 8.5, Color(0, 0, 0, 0.8)], [10.0, 6.0, 6.0, Color.WHITE]]:
		draw_colored_polygon(PackedVector2Array([here + front * k[0], here - front * k[1] + side * k[2], here - front * k[1] * 0.45, here - front * k[1] - side * k[2]]), k[3])


func _north(at: Vector2) -> void:
	var font := get_theme_default_font()
	var text := Words.say("north")
	var wide := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, 15).x
	draw_circle(at, 11, Color(0.05, 0.06, 0.08, 0.95))
	draw_arc(at, 11, 0, TAU, 28, Color(1, 1, 1, 0.8), 1.5, true)
	draw_string(font, at + Vector2(-wide / 2, 5.5), text, HORIZONTAL_ALIGNMENT_LEFT, -1, 15)


func _dot(at: Vector2, r: float, color: Color) -> void:
	draw_circle(at, r + 1.5, Color(0, 0, 0, 0.7))
	draw_circle(at, r, color)
