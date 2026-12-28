extends RefCounted
# Le as regras e as fases geradas (data/*.json) e guarda o jogo pronto para World.step.

const Core := preload("res://scripts/mech/core.gd")
const World := preload("res://scripts/mech/world.gd")


static func read(path: String) -> Variant:
	return Core.whole(JSON.parse_string(FileAccess.get_file_as_string(path)))


static func load_game() -> Dictionary:
	var game := World.prepare(read("res://data/rules.json"), read("res://data/levels.json"))
	game.proofs = read("res://data/levels.json").map(func(l: Dictionary) -> Array: return l.proof)
	return game
