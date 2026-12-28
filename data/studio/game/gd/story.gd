extends RefCounted
# story: condicoes, efeitos, missoes e conversas, tudo por dados. Igual a story.js.

const Items := preload("items.gd")
const Progress := preload("progress.gd")
const Puzzle := preload("puzzle.gd")


static func test(w: Dictionary, p: Dictionary, c: Dictionary, def: Dictionary) -> bool:
	var n: int = c.get("n", 1)
	for k: String in c:
		var v: Variant = c[k]
		var ok := true
		match k:
			"item": ok = Items.count(p.bag, v) >= n
			"flag": ok = w.flags.has(v)
			"quest": ok = w.quests[v].is == c.get("is", "done")
			"level": ok = p.level >= v
			"money": ok = p.money >= v
			"kill": ok = w.kills.get(v, 0) >= n
			"got": ok = w.got.get(v, 0) >= n
			"all": ok = w.props.all(func(t: Dictionary) -> bool: return t.id != v or not t.on)
			"clear": ok = w.foes.is_empty() and w.waves == 0
			"reach": ok = w.reached == v
			"solved": ok = w.z != null and Puzzle.done(w.z)
			"not": ok = not test(w, p, v, def)
			"any": ok = v.any(func(x: Dictionary) -> bool: return test(w, p, x, def))
		if not ok:
			return false
	return true


static func apply(w: Dictionary, p: Dictionary, list: Array, def: Dictionary) -> void:
	for e: Dictionary in list:
		var n: int = e.get("n", 1)
		if e.has("give") and Items.add(p.bag, def, e.give, n) > 0:
			w.events.append("full")
		if e.has("take"):
			Items.take(p.bag, e.take, n)
			Items.drop_worn(p, def)
		if e.has("flag"):
			w.flags[e.flag] = 1
		if e.has("clear"):
			w.flags.erase(e["clear"])
		if e.has("money"):
			p.money = maxi(0, p.money + e.money)
		if e.has("xp") and Progress.gain(p, def, e.xp) > 0:
			w.events.append("level")
		if e.has("heal"):
			p.hp = mini(p.stats.hp, p.hp + e.heal)
		if e.has("quest"):
			start(w, e.quest, def)


static func quests(def: Dictionary) -> Dictionary:
	var q := {}
	for id in def.quests:
		q[id] = { "is": "open", "at": def.quests[id].goals.map(func(_g: Dictionary) -> int: return 0) }
	return q


static func start(w: Dictionary, id: String, def: Dictionary) -> bool:
	var q: Dictionary = w.quests[id]
	if q.is != "open" or not def.quests[id].needs.all(func(n: String) -> bool: return w.quests[n].is == "done"):
		return false
	q.is = "active"
	w.events.append("quest")
	return true


static func auto(w: Dictionary, def: Dictionary) -> void:
	for id in def.quests:
		if def.quests[id].auto:
			start(w, id, def)


static func tell(w: Dictionary, kind: String, what: String, n: int, def: Dictionary) -> void:
	for id in w.quests:
		var q: Dictionary = w.quests[id]
		var d: Dictionary = def.quests[id]
		var full := true
		if q.is != "active":
			continue
		for i in d.goals.size():
			if d.goals[i].do == kind and d.goals[i].what == what:
				q.at[i] = mini(d.goals[i].n, q.at[i] + n)
			if q.at[i] < d.goals[i].n:
				full = false
		if not full:
			continue
		q.is = "done"
		w.events.append("questdone")
		for p in w.players:
			apply(w, p, d.give, def)
		auto(w, def)


static func talk(w: Dictionary, p: Dictionary, id: String, def: Dictionary) -> void:
	p.ui = { "is": "talk", "id": id, "node": def.talks[id].start, "at": 0 }
	tell(w, "talk", id, 1, def)
	enter(w, p, def)


static func enter(w: Dictionary, p: Dictionary, def: Dictionary) -> void:
	apply(w, p, def.talks[p.ui.id].nodes[p.ui.node].do, def)


static func options(w: Dictionary, p: Dictionary, def: Dictionary) -> Array:
	return def.talks[p.ui.id].nodes[p.ui.node].say.filter(func(o: Dictionary) -> bool: return test(w, p, o["if"], def))


static func choose(w: Dictionary, p: Dictionary, i: int, def: Dictionary) -> void:
	var list := options(w, p, def)
	if i >= list.size():
		p.ui = null
		return
	var o: Dictionary = list[i]
	apply(w, p, o.do, def)
	if o.shop != "":
		p.ui = { "is": "shop", "id": o.shop, "node": "", "at": 0 }
	elif o.to == "":
		p.ui = null
	else:
		p.ui.node = o.to
		p.ui.at = 0
		enter(w, p, def)
