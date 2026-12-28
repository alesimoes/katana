extends RefCounted
# items: mochila com pilhas, uso, equipamento, receitas e sorteio do que cai. Igual a items.js.

const Core := preload("core.gd")
const Progress := preload("progress.gd")


static func count(bag: Array, id: String) -> int:
	var n := 0
	for s in bag:
		if s.id == id:
			n += s.n
	return n


static func add(bag: Array, def: Dictionary, id: String, n: int) -> int:
	var most: int = def.items[id].stack
	for s in bag:
		if n > 0 and s.id == id and s.n < most:
			var k := mini(n, most - s.n)
			s.n += k
			n -= k
	while n > 0 and bag.size() < def.slots:
		var k := mini(n, most)
		bag.append({ "id": id, "n": k })
		n -= k
	return n


static func fits(bag: Array, def: Dictionary, id: String, n: int) -> bool:
	return add(bag.duplicate(true), def, id, n) == 0


static func take(bag: Array, id: String, n: int) -> bool:
	if count(bag, id) < n:
		return false
	var i := bag.size() - 1
	while i >= 0 and n > 0:
		if bag[i].id == id:
			var k := mini(n, bag[i].n)
			bag[i].n -= k
			n -= k
			if bag[i].n == 0:
				bag.remove_at(i)
		i -= 1
	return true


static func use(p: Dictionary, def: Dictionary, id: String) -> String:
	var it: Dictionary = def.items[id]
	if it.kind == "weapon" or it.kind == "armor":
		if p.wear.get(it.kind, "") == id:
			p.wear.erase(it.kind)
		else:
			if count(p.bag, id) < 1:
				return ""
			p.wear[it.kind] = id
		Progress.refresh(p, def)
		return "equip"
	if it.kind != "use" or (it.heal > 0 and p.hp >= p.stats.hp and not it.cure):
		return ""
	if not take(p.bag, id, 1):
		return ""
	p.hp = mini(p.stats.hp, p.hp + it.heal)
	if it.cure:
		p.fx_ = {}
	return "use"


static func craft(p: Dictionary, def: Dictionary, id: String) -> bool:
	var r: Dictionary = def.recipes[id]
	var bag: Array = p.bag.duplicate(true)
	for k in r.from:
		if not take(bag, k, r.from[k]):
			return false
	if add(bag, def, r.item, r.n) > 0:
		return false
	p.bag = bag
	drop_worn(p, def)
	return true


static func drop_worn(p: Dictionary, def: Dictionary) -> void:
	var gone := false
	for k in p.wear.keys():
		if count(p.bag, p.wear[k]) < 1:
			p.wear.erase(k)
			gone = true
	if gone:
		Progress.refresh(p, def)


static func loot(s: Dictionary, table: Array) -> Variant:
	var i := Core.weighted(s, table)
	if i < 0 or table[i][1] == "":
		return null
	return { "id": table[i][1], "n": table[i][2] + Core.pick(s, table[i][3] - table[i][2] + 1) }
