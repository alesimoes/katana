extends RefCounted
# progress: experiencia, nivel, pontos e arvore de habilidades. Igual a progress.js.


static func add_mod(s: Dictionary, pct: Dictionary, mod: Dictionary) -> void:
	for m: String in mod:
		if m.ends_with("%"):
			var k := m.trim_suffix("%")
			pct[k] = pct.get(k, 0) + mod[m]
		else:
			s[m] = s.get(m, 0) + mod[m]


static func stats(p: Dictionary, def: Dictionary) -> Dictionary:
	var s: Dictionary = def.base.duplicate(true)
	var pct := {}
	for k in def.grow:
		s[k] = s.get(k, 0) + def.grow[k] * (p.level - 1)
	for k in p.wear:
		add_mod(s, pct, def.items[p.wear[k]].mod)
	for k in p.skills:
		add_mod(s, pct, def.skills[k].mod)
	for k in pct:
		s[k] = s.get(k, 0) * (100 + pct[k]) / 100
	return s


static func refresh(p: Dictionary, def: Dictionary) -> void:
	p.stats = stats(p, def)
	p.hp = mini(p.hp, p.stats.hp)


static func gain(p: Dictionary, def: Dictionary, n: int) -> int:
	var up := 0
	p.xp += n
	while p.level - 1 < def.xp.size() and p.xp >= def.xp[p.level - 1]:
		p.level += 1
		p.points += 1
		up += 1
	if up > 0:
		refresh(p, def)
		p.hp = p.stats.hp
	return up


static func can_learn(p: Dictionary, def: Dictionary, id: String) -> bool:
	var k: Dictionary = def.skills[id]
	return not p.skills.has(id) and p.points >= k.cost and p.level >= k.level and k.needs.all(func(n: String) -> bool: return p.skills.has(n))


static func learn(p: Dictionary, def: Dictionary, id: String) -> bool:
	if not can_learn(p, def, id):
		return false
	p.points -= def.skills[id].cost
	p.skills[id] = 1
	refresh(p, def)
	return true
