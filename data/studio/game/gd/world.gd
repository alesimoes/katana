extends RefCounted
# world: junta as mecanicas num estado so. step(w, teclas, game) avanca 1/60 s. Igual a world.js: os testes comparam os dois passo a passo.

const Core := preload("core.gd")
const Control_ := preload("control.gd")
const Combat := preload("combat.gd")
const Items := preload("items.gd")
const Economy := preload("economy.gd")
const Progress := preload("progress.gd")
const Story := preload("story.gd")
const Puzzle := preload("puzzle.gd")
const Sense := preload("sense.gd")
const Crowd := preload("crowd.gd")
const Brain := preload("brain.gd")
const Nav := preload("nav.gd")
const S := Core.CELL


static func prepare(def: Dictionary, levels: Array) -> Dictionary:
	var out := []
	for l in levels:
		var lv := { "w": l.w, "h": l.h, "rows": l.rows, "start": l.start, "things": [], "side": def.view == "side", "door": {}, "avoid": {}, "risky": 0 }
		for t in l.things:
			var role: String = def.things[t.id].role
			var i: int = t.y * l.w + t.x
			lv.things.append({ "id": t.id, "x": t.x, "y": t.y, "role": role })
			if role == "door":
				lv.door[i] = t.id
			if role == "hazard":
				lv.avoid[i] = 1
				lv.risky = 1
		out.append(lv)
	return { "def": def, "levels": out }


static func create(game: Dictionary, seed_value: int, players: int, peace: int) -> Dictionary:
	var def: Dictionary = game.def
	var w := { "tick": 0, "rng": seed_value & 0xffffffff, "stage": 0, "score": 0, "players": [], "foes": [], "shots": [], "drops": [], "props": [], "open": {}, "flags": {}, "keys": {},
		"quests": Story.quests(def), "stock": Economy.open(def), "kills": {}, "got": {}, "wave": 0, "waves": 0, "rest": 0, "reached": "", "spawn": [0, 0],
		"events": [], "noise": [], "z": null, "peace": peace, "over": false, "won": false }
	for i in players:
		var p := Control_.body(0, 0, def["size"][0], def["size"][1])
		p.merge({ "who": i, "level": 1, "xp": 0, "points": 0, "money": def.money, "bag": [], "wear": {}, "skills": {}, "lives": def.lives,
			"hurt": 0, "safe": def.safe, "wait": 0, "wind": 0, "fx_": {}, "stun": 0, "pace": 100, "angry": 0, "ui": null, "last": 0, "down": 0 })
		for k in def.kit:
			Items.add(p.bag, def, k[0], k[1])
		p.stats = Progress.stats(p, def)
		p.hp = p.stats.hp
		w.players.append(p)
	Story.auto(w, def)
	enter(w, game, 0)
	return w


static func place(w: Dictionary, p: Dictionary, game: Dictionary) -> void:
	p.x = w.spawn[0] * S + 4096 - p.w / 2
	p.y = (w.spawn[1] + 1) * S - p.h if game.def.view == "side" else w.spawn[1] * S + 4096 - p.h / 2
	for k in ["vx", "vy", "ground", "wall", "rise", "dash", "wind", "coyote", "buffer", "air", "held", "dashWait"]:
		p[k] = 0
	p.fx_ = {}


static func enter(w: Dictionary, game: Dictionary, n: int) -> void:
	var lv: Dictionary = game.levels[n]
	var def: Dictionary = game.def
	w.stage = n
	w.foes = []
	w.shots = []
	w.drops = []
	w.props = []
	w.open = {}
	w["keys"] = {}
	w.got = {}
	w.reached = ""
	w.spawn = lv.start.duplicate()
	w.wave = 0
	w.waves = 0 if w.peace else def.waves.size()
	w.rest = 60
	w.z = null
	for t in lv.things:
		if t.role == "enemy":
			if not w.peace:
				foe(w, def, t.id, t.x, t.y)
		elif t.role != "block" and t.role != "target":
			w.props.append({ "id": t.id, "x": t.x, "y": t.y, "on": 1 })
	if def.view == "grid":
		w.z = Puzzle.create(lv)
	for p in w.players:
		place(w, p, game)


static func foe(w: Dictionary, def: Dictionary, id: String, c: int, r: int) -> void:
	var d: Dictionary = def.things[id]
	var e := Control_.body(c * S + 4096, r * S + 4096, d["size"][0], d["size"][1])
	if def.view == "side" and not d.fly:
		e.y = (r + 1) * S - e.h
	e.merge({ "id": id, "hx": e.x, "hy": e.y, "stats": d.stats.duplicate(true), "hp": d.stats.hp, "hurt": 0, "safe": 6, "wait": 0, "wind": 0, "fx_": {}, "stun": 0, "pace": 100,
		"angry": 0, "seen": -1, "who": 0, "mem": 0, "lx": 0, "ly": 0, "goal": "", "fire": 0, "mind": {}, "path": [], "to": -1, "walk": 0, "dx": 0, "dy": 0 })
	e.slot = Core.pick(w, Brain.EVERY)
	w.foes.append(e)


static func touches(b: Dictionary, t: Dictionary) -> bool:
	return Control_.overlap(b, t.x * S + 1638, t.y * S + 1638, 4916, 4916)


static func touch(w: Dictionary, p: Dictionary, game: Dictionary) -> void:
	var def: Dictionary = game.def
	var lv: Dictionary = game.levels[w.stage]
	for t in w.props:
		var d: Dictionary = def.things[t.id]
		if not t.on:
			continue
		if d.role == "door":
			if w["keys"].has(d.needs) and Control_.overlap(p, t.x * S - 512, t.y * S - 512, S + 1024, S + 1024):
				t.on = 0
				w.open[str(t.y * lv.w + t.x)] = 1
				w.events.append("open")
			continue
		if not touches(p, t):
			continue
		match d.role:
			"goal":
				w.reached = t.id
				Story.tell(w, "reach", t.id, 1, def)
			"checkpoint":
				if w.spawn[0] != t.x or w.spawn[1] != t.y:
					w.spawn = [t.x, t.y]
					w.events.append("checkpoint")
			"hazard":
				if p.hurt == 0 and p.dash == 0:
					p.hp = maxi(0, p.hp - d.damage)
					p.hurt = p.safe
					w.events.append("hit")
			"key":
				w["keys"][t.id] = 1
				t.on = 0
				w.events.append("key")
				Story.tell(w, "collect", t.id, 1, def)
			"heal":
				if p.hp < p.stats.hp:
					p.hp = mini(p.stats.hp, p.hp + d.heal)
					t.on = 0
					w.events.append("heal")
			"boost":
				if not w.peace:
					p.fx_[d.effect] = def.effects[d.effect].time
					t.on = 0
					w.events.append("boost")
			"collect":
				if d.item != "" and not w.peace and Items.add(p.bag, def, d.item, 1) > 0:
					w.events.append("full")
					continue
				t.on = 0
				w.got[t.id] = w.got.get(t.id, 0) + 1
				w.score += d.score
				p.money += d.money
				w.events.append("collect")
				Story.tell(w, "collect", t.id, 1, def)


static func use(w: Dictionary, p: Dictionary, game: Dictionary) -> void:
	var def: Dictionary = game.def
	var best: Variant = null
	var near := 0
	for t in w.props:
		var role: String = def.things[t.id].role
		var dist := Core.length(t.x * S + 4096 - Control_.cx(p), t.y * S + 4096 - Control_.cy(p))
		if t.on and role in ["npc", "shop", "chest"] and dist < 12288 and (best == null or dist < near):
			best = t
			near = dist
	if best == null:
		return
	var d: Dictionary = def.things[best.id]
	if d.role == "npc":
		Story.talk(w, p, d.talk, def)
	elif d.role == "shop":
		p.ui = { "is": "shop", "id": d.shop, "node": "", "at": 0 }
	else:
		best.on = 0
		w.events.append("chest")
		p.money += d.money
		for i in d.rolls:
			drop(w, Items.loot(w, d.loot), best.x * S + 4096, best.y * S + 4096)


static func drop(w: Dictionary, l: Variant, x: int, y: int) -> void:
	if l != null:
		w.drops.append({ "id": l.id, "n": l.n, "x": x - 1536, "y": y - 1536, "w": 3072, "h": 3072, "left": 3600 })


static func menu(w: Dictionary, p: Dictionary, game: Dictionary) -> Variant:
	var def: Dictionary = game.def
	var o := []
	var u: Variant = p.ui
	if u == null:
		return null
	if u.is == "talk":
		for x in Story.options(w, p, def):
			o.append({ "text": x.text, "act": "say", "id": "" })
		if o.is_empty():
			o.append({ "text": "...", "act": "close", "id": "" })
		return { "title": def.talks[u.id].name, "text": def.talks[u.id].nodes[u.node].text, "options": o }
	if u.is == "shop":
		for id in w.stock[u.id]:
			if w.stock[u.id][id] > 0:
				o.append({ "text": "+ " + def.items[id].name + "  " + str(Economy.price(w, def, u.id, id)), "act": "buy", "id": id })
		var seen := {}
		for s in p.bag:
			if not seen.has(s.id) and def.items[s.id].kind != "key":
				o.append({ "text": "- " + def.items[s.id].name + "  " + str(Economy.offer(w, def, u.id, s.id)), "act": "sell", "id": s.id })
			seen[s.id] = 1
		o.append({ "text": "x", "act": "close", "id": "" })
		return { "title": def.shops[u.id].name, "text": "$ " + str(p.money), "options": o }
	for s in p.bag:
		var worn: bool = p.wear.get("weapon", "") == s.id or p.wear.get("armor", "") == s.id
		o.append({ "text": def.items[s.id].name + " x" + str(s.n) + (" *" if worn else ""), "act": "use", "id": s.id })
	for id in def.recipes:
		if Items.craft(p.duplicate(true), def, id):
			o.append({ "text": "> " + def.items[def.recipes[id].item].name, "act": "craft", "id": id })
	for id in def.skills:
		if Progress.can_learn(p, def, id):
			o.append({ "text": "^ " + def.skills[id].name, "act": "learn", "id": id })
	o.append({ "text": "x", "act": "close", "id": "" })
	return { "title": "Lv " + str(p.level), "text": "$ " + str(p.money), "options": o }


static func panel(w: Dictionary, p: Dictionary, press: int, game: Dictionary) -> void:
	var def: Dictionary = game.def
	var m: Dictionary = menu(w, p, game)
	var n: int = m.options.size()
	p.ui.at = mini(p.ui.at, n - 1)
	if press & 256:
		p.ui = null
		return
	if press & 4:
		p.ui.at = (p.ui.at + n - 1) % n
	if press & 8:
		p.ui.at = (p.ui.at + 1) % n
	if press & 112 == 0:
		return
	var o: Dictionary = m.options[p.ui.at]
	var ev := ""
	match o.act:
		"close": p.ui = null
		"say": Story.choose(w, p, p.ui.at, def)
		"buy": ev = "coin" if Economy.buy(w, p, def, p.ui.id, o.id) else "no"
		"sell": ev = "coin" if Economy.sell(w, p, def, p.ui.id, o.id) else "no"
		"use":
			ev = Items.use(p, def, o.id)
			if ev == "":
				ev = "no"
		"craft": ev = "craft" if Items.craft(p, def, o.id) else "no"
		"learn": ev = "level" if Progress.learn(p, def, o.id) else "no"
	if ev != "":
		w.events.append(ev)


static func weapon(p: Dictionary, def: Dictionary) -> Dictionary:
	return def.attacks[p.wear.get("weapon", "player")]


static func aim(w: Dictionary, p: Dictionary, hit: Dictionary, lv: Dictionary) -> void:
	var best: Variant = null
	var near := 0
	var x := Control_.cx(p)
	var y := Control_.cy(p)
	for e in w.foes:
		var d := Core.length(Control_.cx(e) - x, Control_.cy(e) - y)
		if d <= hit.reach + e.w and (best == null or d < near) and Nav.sight(lv, w.open, x, y, Control_.cx(e), Control_.cy(e)):
			best = e
			near = d
	if best == null or near == 0:
		return
	var v := Core.toward(Control_.cx(best) - x, Control_.cy(best) - y, 256)
	p.fx = v[0]
	p.fy = v[1]
	if v[0] != 0:
		p.face = signi(v[0])


static func player(w: Dictionary, p: Dictionary, m: int, game: Dictionary) -> void:
	var def: Dictionary = game.def
	var lv: Dictionary = game.levels[w.stage]
	var press: int = m & ~p.last
	var c: Dictionary = def.control
	p.last = m
	if p.hp <= 0:
		if p.down == 0:
			p.down = 90
			p.ui = null
			p.lives -= 1
			w.events.append("dead")
		p.down -= 1
		if p.down == 0:
			if p.lives <= 0:
				p.down = 1
				return
			p.hp = p.stats.hp
			place(w, p, game)
			p.hurt = 120
		return
	if p.hurt > 0:
		p.hurt -= 1
	if p.ui != null:
		panel(w, p, press, game)
		m = 0
		press = 0
	elif press & 256:
		p.ui = { "is": "bag", "id": "", "node": "", "at": 0 }
		m = 0
		press = 0
	Combat.effects(w, p, def)
	if p.stun:
		m = 0
		press = 0
	var pace: int = p.stats.speed * p.pace / 100
	if pace != 100:
		c = c.duplicate()
		c.speed = c.speed * pace / 100
	if def.view == "side":
		Control_.side(p, m, c, lv, w.open)
	else:
		Control_.top(p, m, c, lv, w.open)
	if lv.side and p.y > lv.h * S:
		p.hp = 0
	if def.aim and m & 32 and p.wait <= 1 and p.wind == 0:
		aim(w, p, weapon(p, def), lv)
	Combat.attack(w, p, p.stats.atk, weapon(p, def), m & 32 != 0, w.foes, def, 0)
	if press & 32:
		w.noise.append([Control_.cx(p), Control_.cy(p), def.loud])
	touch(w, p, game)
	if press & 64 and p.ui == null:
		use(w, p, game)
	var keep := []
	for d in w.drops:
		if not Control_.overlap(p, d.x, d.y, d.w, d.h):
			keep.append(d)
		elif d.id == "money":
			p.money += d.n
			w.events.append("coin")
		else:
			var left := Items.add(p.bag, def, d.id, d.n)
			if left < d.n:
				w.events.append("collect")
				Story.tell(w, "collect", d.id, d.n - left, def)
			d.n = left
			if left > 0:
				keep.append(d)
	w.drops = keep


static func foes(w: Dictionary, game: Dictionary) -> void:
	var def: Dictionary = game.def
	var lv: Dictionary = game.levels[w.stage]
	var b := Crowd.buckets(w.foes)
	for i in w.foes.size():
		var e: Dictionary = w.foes[i]
		var d: Dictionary = def.things[e.id]
		if e.hurt > 0:
			e.hurt -= 1
		Combat.effects(w, e, def)
		if (w.tick + e.slot) % Brain.EVERY == 0:
			Sense.update(w, lv, e, d.sense)
			Brain.think(w, e, d)
		Brain.move(w, i, d, lv, b)
		if not e.stun:
			Combat.attack(w, e, e.stats.atk, d.attack, e.fire != 0, w.players, def, 1)
		if d.touch > 0:
			for p in w.players:
				if Control_.overlap(e, p.x, p.y, p.w, p.h):
					Combat.strike(w, d.touch, p, def.attacks.touch, Control_.cx(e), Control_.cy(e), def)
		if lv.side and e.y > lv.h * S:
			e.hp = 0
	var alive := []
	for e in w.foes:
		if e.hp > 0:
			alive.append(e)
			continue
		var d: Dictionary = def.things[e.id]
		var x := Control_.cx(e)
		var y := Control_.cy(e)
		w.kills[e.id] = w.kills.get(e.id, 0) + 1
		w.score += d.score
		w.events.append("kill")
		if d.money > 0:
			drop(w, { "id": "money", "n": d.money }, x - 2048, y)
		drop(w, Items.loot(w, d.loot), x + 2048, y)
		for p in w.players:
			if p.hp > 0 and Progress.gain(p, def, d.xp) > 0:
				w.events.append("level")
		Story.tell(w, "kill", e.id, 1, def)
	w.foes = alive
	for d in w.drops:
		d.left -= 1
	w.drops = w.drops.filter(func(d: Dictionary) -> bool: return d.left > 0)


static func wave(w: Dictionary, game: Dictionary) -> void:
	if w.waves == 0 or not w.foes.is_empty():
		return
	if w.rest > 0:
		w.rest -= 1
		return
	var spots: Array = game.levels[w.stage].things.filter(func(t: Dictionary) -> bool: return t.role == "spawn")
	for g in game.def.waves[w.wave]:
		for i in g[1]:
			if spots.is_empty():
				break
			var s: Dictionary = spots[Core.pick(w, spots.size())]
			foe(w, game.def, g[0], s.x, s.y)
	w.wave += 1
	w.waves -= 1
	w.rest = 120
	w.events.append("wave")


static func grid(w: Dictionary, m: int, game: Dictionary) -> void:
	var p: Dictionary = w.players[0]
	var z: Dictionary = w.z
	var lv: Dictionary = game.levels[w.stage]
	var press: int = m & ~p.last
	var r := ""
	p.last = m
	if press & 64:
		if Puzzle.back(z):
			w.events.append("undo")
	elif press & 256:
		w.z = Puzzle.create(lv)
		w.events.append("undo")
		return
	if z.rest > 0:
		z.rest -= 1
	for i in 4:
		var key: int = [2, 8, 1, 4][i]
		if press & key or (m & key and z.rest == 0):
			r = Puzzle.move(z, lv, i)
			z.rest = 10
			p.fx = [256, 0, -256, 0][i]
			p.fy = [0, 256, 0, -256][i]
			break
	if r != "":
		w.events.append(r)
	p.x = (z.at % int(lv.w)) * S + 4096 - p.w / 2
	p.y = z.at / int(lv.w) * S + 4096 - p.h / 2


static func step(w: Dictionary, inputs: Array, game: Dictionary) -> void:
	var def: Dictionary = game.def
	w.events = []
	if w.over or w.won:
		return
	w.tick += 1
	w.noise = []
	w.reached = ""
	if w.z != null:
		grid(w, inputs[0], game)
	else:
		Economy.restock(w, def)
		for i in w.players.size():
			player(w, w.players[i], inputs[i] if i < inputs.size() else 0, game)
		foes(w, game)
		Combat.shots(w, w.players, w.foes, game.levels[w.stage], def)
		wave(w, game)
		if w.players.all(func(p: Dictionary) -> bool: return p.hp <= 0 and p.lives <= 0):
			w.over = true
			w.events.append("over")
			return
	var want: Dictionary = def.path if w.peace else def.win
	if not w.players.any(func(p: Dictionary) -> bool: return p.hp > 0 and Story.test(w, p, want, def)):
		return
	if w.stage + 1 < game.levels.size():
		enter(w, game, w.stage + 1)
		w.events.append("stage")
	else:
		w.won = true
		w.events.append("won")
