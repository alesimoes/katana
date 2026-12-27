extends Node2D
# Joins input, rules and drawing. The rules live in rules.gd.

const Rules := preload("res://scripts/rules.gd")

var game: Rules


func _ready() -> void:
	game = Rules.new(randi())


func _physics_process(_delta: float) -> void:
	if game.over and Input.is_action_just_pressed("ui_accept"):
		game = Rules.new(randi())
	game.step(Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down"))
	queue_redraw()


func _draw() -> void:
	draw_rect(Rect2(Vector2.ZERO, Rules.FIELD), Color("141827"))
	draw_circle(game.player, 60.0 + 200.0 * game.light, Color(1.0, 0.84, 0.47, 0.15))
	draw_circle(game.spark, Rules.SPARK_RADIUS, Color("7de3ff"))
	draw_circle(game.player, Rules.PLAYER_RADIUS, Color("ffd678"))
	draw_rect(Rect2(14, 34, 120.0 * game.light, 6), Color("e8ecf8"))
	draw_string(ThemeDB.fallback_font, Vector2(14, 24), "Sparks: %d" % game.score)
	if game.over:
		draw_string(ThemeDB.fallback_font, Vector2(0, 200), "The light went out. Press Enter.", HORIZONTAL_ALIGNMENT_CENTER, 640, 24)
