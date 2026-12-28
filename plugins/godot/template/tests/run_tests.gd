extends SceneTree
# Tests of the rules: godot --headless --path . --script res://tests/run_tests.gd

const Rules := preload("res://scripts/rules.gd")

var failed := 0


func check(name: String, passed: bool) -> void:
	if not passed:
		failed += 1
		print("FAIL ", name)


func _init() -> void:
	var a := Rules.new(7)
	var b := Rules.new(7)
	for i in 300:
		a.step(Vector2.RIGHT)
		b.step(Vector2.RIGHT)
	check("the same seed gives the same game", a.player == b.player and a.spark == b.spark and a.light == b.light)

	var c := Rules.new(1)
	for i in 600:
		c.step(Vector2(-1, -1))
	check("the player stays inside the field", c.player == Vector2(Rules.PLAYER_RADIUS, Rules.PLAYER_RADIUS))

	var d := Rules.new(3)
	d.light = 0.5
	d.spark = d.player
	check("a spark gives a point and light", d.step(Vector2.ZERO) == "spark" and d.score == 1 and d.light > 0.7)

	var e := Rules.new(3)
	e.spark = Vector2(30, 30)
	for i in 60 * 13:
		e.step(Vector2.ZERO)
	check("the game ends when the light is gone", e.over)

	print("%d failed" % failed)
	quit(1 if failed else 0)
