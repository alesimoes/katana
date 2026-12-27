extends RefCounted
# sense: visao em cone, audicao e memoria. Igual a sense.js.

const Core := preload("core.gd")
const Control_ := preload("control.gd")
const Nav := preload("nav.gd")
const COS := [256, 247, 222, 181, 128, 66, 0, -66, -128, -181, -222, -247, -256]


static func sees(lv: Dictionary, open: Dictionary, e: Dictionary, t: Dictionary, s: Dictionary) -> bool:
	var x := Control_.cx(e)
	var y := Control_.cy(e)
	var dx := Control_.cx(t) - x
	var dy := Control_.cy(t) - y
	var d := Core.length(dx, dy)
	if t.hp <= 0 or d > s.sight:
		return false
	if d > s.near and (dx * e.fx + dy * e.fy) / maxi(1, d) < COS[s.fov / 30]:
		return false
	return Nav.sight(lv, open, x, y, x + dx, y + dy)


static func hears(noise: Array, e: Dictionary, s: Dictionary) -> int:
	var best := -1
	var near := 0
	for i in noise.size():
		var d := Core.length(noise[i][0] - Control_.cx(e), noise[i][1] - Control_.cy(e))
		if d <= noise[i][2] + s.hearing and s.hearing > 0 and (best < 0 or d < near):
			best = i
			near = d
	return best


static func update(w: Dictionary, lv: Dictionary, e: Dictionary, s: Dictionary) -> void:
	var best := -1
	var near := 0
	for i in w.players.size():
		var p: Dictionary = w.players[i]
		var d := Core.length(p.x - e.x, p.y - e.y)
		if sees(lv, w.open, e, p, s) and (best < 0 or d < near):
			best = i
			near = d
	e.seen = best
	if s["all"] and best < 0:
		for i in w.players.size():
			var p: Dictionary = w.players[i]
			var d := Core.length(p.x - e.x, p.y - e.y)
			if p.hp > 0 and (best < 0 or d < near):
				best = i
				near = d
	if best >= 0:
		e.lx = Control_.cx(w.players[best])
		e.ly = Control_.cy(w.players[best])
		e.mem = s.memory
		e.who = best
		return
	if e.mem > 0:
		e.mem -= 1
	var n := hears(w.noise, e, s)
	if n >= 0:
		e.lx = w.noise[n][0]
		e.ly = w.noise[n][1]
		e.mem = s.memory
