extends RefCounted
# O estado da historia e as regras dela, sem nada de cena: o jogo e os testes usam o mesmo. A historia vem de data/game.json,
# que o projeto gera (design/): mude la, nao aqui.

var game := {}
var by_id := {}
var done := {}
var flags := {}
var items := {}
var beaten := {}
var money := 0
var mission := ""
var step := 0


static func read_game() -> Dictionary:
	var text := FileAccess.get_file_as_string("res://data/game.json")
	var parsed: Variant = JSON.parse_string(text)
	return parsed if parsed is Dictionary else {}


func setup(data: Dictionary) -> void:
	game = data
	for m in game.missions:
		by_id[m.id] = m


func is_open(m: Dictionary) -> bool:
	if done.has(m.id) or m.id == mission:
		return false
	var got := 0
	for a in m.after:
		got += int(done.has(a))
	if m.after.size() > 0 and (got == 0 if m.get("any", false) else got < m.after.size()):
		return false
	for f in m.get("if", []):
		if not flags.has(slug(f)):
			return false
	for i in m.needs:
		if int(items.get(i, 0)) < 1:
			return false
	return true


func open_missions() -> Array:
	return game.missions.filter(is_open)


func current() -> Dictionary:
	return by_id.get(mission, {})


func current_step() -> Dictionary:
	var m := current()
	return m.steps[step] if not m.is_empty() and step < m.steps.size() else {}


func begin(id: String) -> void:
	mission = id
	step = 0


func advance() -> bool:      # true: era o ultimo objetivo e a missao acabou
	step += 1
	var m := current()
	if step < m.steps.size():
		return false
	done[mission] = true
	money += int(m.get("money", 0))
	for i in m.gives:
		items[i] = int(items.get(i, 0)) + 1
	mission = ""
	step = 0
	return true


# as vias so usam a-z 0-9 _: a mesma forma que o projeto grava
static func slug(text: String) -> String:
	var out := ""
	for c in text.to_lower():
		var i := "áàâãäéèêëíìîïóòôõöúùûüçñ".find(c)
		if i >= 0:
			c = "aaaaaeeeeiiiiooooouuuucn"[i]
		out += c if (c >= "a" and c <= "z") or (c >= "0" and c <= "9") else ("_" if not out.ends_with("_") and out != "" else "")
	return out.trim_suffix("_")


func to_data() -> Dictionary:
	return {"done": done, "flags": flags, "items": items, "beaten": beaten, "money": money, "mission": mission}


func from_data(d: Dictionary) -> void:
	done = d.get("done", {})
	flags = d.get("flags", {})
	items = d.get("items", {})
	beaten = d.get("beaten", {})
	money = int(d.get("money", 0))
	mission = ""
	step = 0
	if by_id.has(d.get("mission", "")):
		mission = d.mission
