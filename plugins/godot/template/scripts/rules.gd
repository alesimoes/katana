extends RefCounted
# Rules of the game: no nodes, no drawing, no clock. The same seed and the same input give the same game.

const STEP := 1.0 / 60.0
const FIELD := Vector2(640, 400)
const SPEED := 220.0
const FADE := 0.08
const PLAYER_RADIUS := 14.0
const SPARK_RADIUS := 8.0

var random := RandomNumberGenerator.new()
var player := FIELD / 2.0
var spark := Vector2.ZERO
var light := 1.0
var score := 0
var over := false


func _init(seed_value: int) -> void:
	random.seed = seed_value
	place_spark()


func place_spark() -> void:
	spark = Vector2(random.randf_range(30.0, FIELD.x - 30.0), random.randf_range(30.0, FIELD.y - 30.0))


# Advances one step. direction: -1 to 1 on each axis. Returns what happened: "spark", "over" or "".
func step(direction: Vector2) -> String:
	if over:
		return ""
	var margin := Vector2(PLAYER_RADIUS, PLAYER_RADIUS)
	player = (player + direction.limit_length() * SPEED * STEP).clamp(margin, FIELD - margin)
	var event := ""
	if player.distance_to(spark) <= PLAYER_RADIUS + SPARK_RADIUS:
		score += 1
		light = minf(1.0, light + 0.25)
		event = "spark"
		place_spark()
	light = maxf(0.0, light - FADE * STEP)
	if light == 0.0:
		over = true
		event = "over"
	return event
