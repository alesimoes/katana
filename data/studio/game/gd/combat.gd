extends RefCounted
# combat: dano, empurrao, efeitos com duracao, golpes e tiros. Igual a combat.js.

const Core := preload("core.gd")
const Control_ := preload("control.gd")


static func damage(s: Dictionary, atk: int, def: int, hit: Dictionary, resist: int) -> Array:
	var d: int = atk * hit.power / (100 + def)
	var crit := false
	if hit.vary > 0:
		d = d * (100 - hit.vary + Core.pick(s, 2 * hit.vary + 1)) / 100
	if hit.crit > 0 and Core.pick(s, 100) < hit.crit:
		crit = true
		d = d * hit.critBy / 100
	if resist >= 100:
		return [0, crit]
	return [maxi(1, d * (100 - resist) / 100), crit]


static func strike(w: Dictionary, atk: int, t: Dictionary, hit: Dictionary, px: int, py: int, def: Dictionary) -> int:
	if t.hp <= 0 or t.hurt > 0 or t.dash > 0:
		return 0
	var resist: int = t.stats.resist.get(hit.element, 0) if t.stats.has("resist") else 0
	var r := damage(w, atk, t.stats.def, hit, resist)
	if r[0] == 0:
		w.events.append("block")
		return 0
	t.hp = maxi(0, t.hp - r[0])
	t.hurt = t.safe
	t.angry = 1
	if hit.knock > 0:
		var v := Core.toward(Control_.cx(t) - px, Control_.cy(t) - py, hit.knock)
		t.vx = v[0]
		t.vy = v[1]
	if hit.effect != "" and t.hp > 0 and Core.pick(w, 100) < hit.chance:
		t.fx_[hit.effect] = def.effects[hit.effect].time
	w.events.append("crit" if r[1] else "hit")
	return r[0]


static func effects(w: Dictionary, t: Dictionary, def: Dictionary) -> void:
	var stun := 0
	var speed := 100
	for name in t.fx_.keys():
		var e: Dictionary = def.effects[name]
		var left: int = t.fx_[name] - 1
		if e.damage > 0 and left % e.every == 0 and t.hp > 0:
			t.hp = maxi(0, t.hp - e.damage)
		if e.stun:
			stun = 1
		speed = speed * e.speed / 100
		t.fx_[name] = left
		if left <= 0:
			t.fx_.erase(name)
	t.stun = stun
	t.pace = speed


static func attack(w: Dictionary, a: Dictionary, atk: int, hit: Dictionary, go: bool, targets: Array, def: Dictionary, team: int) -> int:
	if a.wait > 0:
		a.wait -= 1
	if a.wind > 0:
		a.wind -= 1
		if a.wind > 0:
			return 0
	else:
		if not go or a.wait > 0:
			return 0
		a.wait = hit.wait
		a.wind = hit.windup
		if a.wind > 0:
			w.events.append("windup")
			return 0
	var cx := Control_.cx(a)
	var cy := Control_.cy(a)
	if hit.kind == "shot":
		for i in hit.count:
			var side: int = 2 * i - (hit.count - 1)
			var vx: int = a.fx * hit.speed / 256
			var vy: int = a.fy * hit.speed / 256
			w.shots.append({ "x": cx - 1024, "y": cy - 1024, "w": 2048, "h": 2048, "vx": vx - vy * side * hit.spread / 200,
				"vy": vy + vx * side * hit.spread / 200, "left": hit.life, "team": team, "atk": atk, "hit": hit.id })
		w.events.append("shoot")
		return hit.count
	var size := maxi(hit.reach, a.w)
	var bx: int = cx + a.fx * hit.reach / 256 - size / 2
	var by: int = cy + a.fy * hit.reach / 256 - size / 2
	var done := 0
	w.events.append("swing")
	for t in targets:
		if Control_.overlap(t, bx, by, size, size) and strike(w, atk, t, hit, cx, cy, def) > 0:
			done += 1
	return done


static func shots(w: Dictionary, players: Array, foes: Array, lv: Dictionary, def: Dictionary) -> void:
	var keep := []
	for s in w.shots:
		var list: Array = foes if s.team == 0 else players
		var gone := false
		s.x += s.vx
		s.y += s.vy
		s.left -= 1
		if s.left <= 0 or Control_.hits(lv, w.open, s.x, s.y, s.w, s.h):
			gone = true
		for t in list:
			if gone:
				break
			if t.hp > 0 and Control_.overlap(t, s.x, s.y, s.w, s.h):
				strike(w, s.atk, t, def.attacks[s.hit], s.x - s.vx, s.y - s.vy, def)
				gone = true
		if not gone:
			keep.append(s)
	w.shots = keep
