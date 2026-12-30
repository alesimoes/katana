extends Control
# O mapa: pequeno no canto, ao redor do jogador, ou o lugar inteiro (M). Norte para cima. O desenho do chao vem de ground.gd.

const Words := preload("res://scripts/words.gd")

var main: Node
var whole := false
var span := 90.0      # metros de lado do mapa pequeno
var ground: RefCounted
var picture: ImageTexture


func _ready() -> void:
	clip_contents = true
	mouse_filter = Control.MOUSE_FILTER_IGNORE


func _process(_delta: float) -> void:
	if visible:
		queue_redraw()


func _draw() -> void:
	if main == null or main.ground == null or main.ground.chart == null:
		return
	if ground != main.ground:
		ground = main.ground
		picture = ImageTexture.create_from_image(ground.chart)
	var area: Rect2 = ground.area
	var me: Vector3 = main.player.global_position
	var scale_ := minf(size.x / area.size.x, size.y / area.size.y) if whole else size.x / span
	var mid := area.get_center() if whole else Vector2(me.x, me.z)
	var put := func(p: Vector3) -> Vector2: return (Vector2(p.x, p.z) - mid) * scale_ + size / 2
	draw_rect(Rect2(Vector2.ZERO, size), Color(0.11, 0.13, 0.15, 0.95 if whole else 0.8))
	draw_texture_rect(picture, Rect2((area.position - mid) * scale_ + size / 2, area.size * scale_), false, Color(1, 1, 1, 1.0 if whole else 0.9))
	var font := get_theme_default_font()
	if whole:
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
		_dot(at.clamp(Vector2(8, 8), size - Vector2(8, 8)), 6, Color(1, 0.84, 0.3))
	var yaw: float = main.player.car.global_rotation.y if main.player.car else main.player.global_rotation.y
	var front := Vector2(-sin(yaw), -cos(yaw))
	var side := Vector2(-front.y, front.x)
	var here: Vector2 = put.call(me)
	draw_colored_polygon(PackedVector2Array([here + front * 13, here - front * 8 + side * 8.5, here - front * 8 - side * 8.5]), Color(0, 0, 0, 0.8))
	draw_colored_polygon(PackedVector2Array([here + front * 10, here - front * 6 + side * 6, here - front * 6 - side * 6]), Color.WHITE)
	draw_rect(Rect2(Vector2.ZERO, size), Color(1, 1, 1, 0.35), false, 2)


func _dot(at: Vector2, r: float, color: Color) -> void:
	draw_circle(at, r + 1.5, Color(0, 0, 0, 0.7))
	draw_circle(at, r, color)
