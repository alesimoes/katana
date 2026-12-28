extends RefCounted
# save: grava o estado com versao, marca do jogo e soma de conferencia; a gravacao anterior fica em ".old". Igual a save.js, em user://.

const Core := preload("core.gd")


static func pack(state: Dictionary, def: Dictionary) -> String:
	var body := JSON.stringify(state, "", false)
	return JSON.stringify({ "save": 1, "game": def["hash"], "sum": Core.fnv(body), "state": body }, "", false)


static func unpack(text: String, def: Dictionary) -> Dictionary:
	if text == "":
		return { "error": "empty" }
	var json := JSON.new()
	if json.parse(text) != OK or not json.data is Dictionary or not json.data.get("state") is String or json.data.get("save") != 1:
		return { "error": "damaged" }
	if Core.fnv(json.data.state) != int(json.data.get("sum", 0)):
		return { "error": "damaged" }
	if int(json.data.get("game", 0)) != def["hash"]:
		return { "error": "other game" }
	return { "state": Core.whole(JSON.parse_string(json.data.state)) }


static func path(slot: String) -> String:
	return "user://" + slot + ".save"


static func load_text(slot: String) -> String:
	return FileAccess.get_file_as_string(path(slot)) if FileAccess.file_exists(path(slot)) else ""


static func write(slot: String, state: Dictionary, def: Dictionary) -> bool:
	var old := load_text(slot)
	if old != "" and not unpack(old, def).has("error"):
		DirAccess.copy_absolute(path(slot), path(slot + ".old"))
	var text := pack(state, def)
	var f := FileAccess.open(path(slot), FileAccess.WRITE)
	if f == null:
		return false
	f.store_string(text)
	f.close()
	return load_text(slot) == text


static func read(slot: String, def: Dictionary) -> Dictionary:
	var r := unpack(load_text(slot), def)
	if not r.has("error"):
		return r
	var back := unpack(load_text(slot + ".old"), def)
	if back.has("error"):
		return r
	back.older = 1
	return back
