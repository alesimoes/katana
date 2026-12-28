extends RefCounted
# economy: lojas com estoque, preco que muda com a procura, reposicao. Igual a economy.js.

const Core := preload("core.gd")
const Items := preload("items.gd")


static func open(def: Dictionary) -> Dictionary:
	var all := {}
	for s in def.shops:
		all[s] = def.shops[s].stock.duplicate(true)
	return all


static func swing(sh: Dictionary, id: String, now: int) -> int:
	var full: int = sh.stock.get(id, 0)
	return clampi((full - now) * sh.swing / full, -sh.swing, sh.swing) if full > 0 else 0


static func price(w: Dictionary, def: Dictionary, shop: String, id: String) -> int:
	var sh: Dictionary = def.shops[shop]
	return maxi(1, def.items[id].price * sh.markup * (100 + swing(sh, id, w.stock[shop].get(id, 0))) / 10000)


static func offer(w: Dictionary, def: Dictionary, shop: String, id: String) -> int:
	var sh: Dictionary = def.shops[shop]
	var k := 100 + swing(sh, id, w.stock[shop].get(id, 0) + 1)
	return mini(maxi(1, def.items[id].price * sh.markup * k / 10000), def.items[id].price * sh.payout * k / 10000)


static func buy(w: Dictionary, p: Dictionary, def: Dictionary, shop: String, id: String) -> bool:
	var cost := price(w, def, shop, id)
	if w.stock[shop].get(id, 0) < 1 or p.money < cost or not Items.fits(p.bag, def, id, 1):
		return false
	p.money -= cost
	w.stock[shop][id] -= 1
	Items.add(p.bag, def, id, 1)
	return true


static func sell(w: Dictionary, p: Dictionary, def: Dictionary, shop: String, id: String) -> bool:
	var gain := offer(w, def, shop, id)
	if def.items[id].kind == "key" or gain < 1 or not Items.take(p.bag, id, 1):
		return false
	p.money += gain
	w.stock[shop][id] = w.stock[shop].get(id, 0) + 1
	Items.drop_worn(p, def)
	return true


static func restock(w: Dictionary, def: Dictionary) -> void:
	for s in def.shops:
		var sh: Dictionary = def.shops[s]
		if sh.restock < 1 or w.tick % sh.restock != 0:
			continue
		for id in w.stock[s]:
			w.stock[s][id] = Core.near(w.stock[s][id], sh.stock.get(id, 0), 1)
