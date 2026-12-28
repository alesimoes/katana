extends RefCounted
# brain: liga as decisoes (ai) ao mundo. Igual a brain.js.

const Core := preload("core.gd")
const Control_ := preload("control.gd")
const Nav := preload("nav.gd")
const Ai := preload("ai.gd")
const Crowd := preload("crowd.gd")
const EVERY := 8


static func asks(w: Dictionary, e: Dictionary, d: Dictionary, name: String, v: int) -> bool:
	var t: Dictionary = w.players[e.who]
	var dist := Core.length(Control_.cx(t) - Control_.cx(e), Control_.cy(t) - Control_.cy(e))
	match name:
		"sees": return e.seen >= 0
		"knows": return e.mem > 0
		"near": return e.mem > 0 and dist <= v * Core.CELL
		"inreach": return e.seen >= 0 and dist <= d.attack.reach + e.w / 2
		"hp": return e.hp * 100 <= v * e.stats.hp
		"ready": return e.wait == 0
		"hurt": return e.angry == 1
		"home": return Core.length(e.x - e.hx, e.y - e.hy) < Core.CELL
		"allies": return w.foes.size() - 1 >= v
	return name == "always"


static func measure(w: Dictionary, e: Dictionary, name: String) -> int:
	var t: Dictionary = w.players[e.who]
	match name:
		"hp": return e.hp * 100 / e.stats.hp
		"sees": return 100 if e.seen >= 0 else 0
		"knows": return 100 if e.mem > 0 else 0
		"ready": return 100 if e.wait == 0 else 0
		"closeness": return maxi(0, 100 - 10 * Core.length(t.x - e.x, t.y - e.y) / Core.CELL) if e.mem > 0 else 0
		"allies": return mini(100, 20 * (w.foes.size() - 1))
		"always": return 100
	return 0


static func act(e: Dictionary, phrase: String) -> int:
	e.goal = phrase
	e.fire = 1 if phrase == "attack" else 0
	match phrase:
		"attack": return 2 if e.wait > 0 else 1
		"goto": return 0 if e.mem == 0 else 1 if Core.length(e.lx - Control_.cx(e), e.ly - Control_.cy(e)) < Core.CELL else 2
		"return": return 1 if Core.length(e.x - e.hx, e.y - e.hy) < Core.CELL else 2
	return 2


static func think(w: Dictionary, e: Dictionary, d: Dictionary) -> void:
	var test := func(name: String, v: int) -> bool: return asks(w, e, d, name, v)
	var does := func(phrase: String) -> int: return act(e, phrase)
	match d.brain.kind:
		"fsm": Ai.fsm(d.brain.def, e.mind, test, does)
		"tree": Ai.tree(d.brain.def, e.mind, w.tick, test, does)
		"utility": Ai.utility(d.brain.def, e.mind, func(name: String) -> int: return measure(w, e, name), does)
		"goap": Ai.goap(d.brain.def, e.mind, test, does)
	e.angry = 0


static func heading(w: Dictionary, e: Dictionary, lv: Dictionary, x: int, y: int, all: int) -> Array:
	var cx := Control_.cx(e)
	var cy := Control_.cy(e)
	if Nav.wide(lv, w.open, cx, cy, x, y, e.w / 2) and not lv.risky:
		e.path = []
		return Core.toward(x - cx, y - cy, 256)
	var width: int = lv.w
	var from := Core.cell(cy) * width + Core.cell(cx)
	var to := Core.cell(y) * width + Core.cell(x)
	if all:
		var next := Nav.downhill(lv, w.open, Nav.shared(lv, w.open, to), from)
		return Core.toward((next % width) * Core.CELL + 4096 - cx, next / width * Core.CELL + 4096 - cy, 256)
	if e.to != to or e.path.is_empty():
		e.to = to
		e.path = Nav.path(lv, w.open, from, to, 1500).slice(0, 24)
	if e.path.is_empty():
		return Core.toward(x - cx, y - cy, 256) if Core.length(x - cx, y - cy) < Core.CELL else [0, 0]
	var tx: int = (e.path[0] % width) * Core.CELL + 4096
	var ty: int = e.path[0] / width * Core.CELL + 4096
	if Core.length(tx - cx, ty - cy) < 1200:
		e.path.pop_front()
	return Core.toward(tx - cx, ty - cy, 256)


static func wander(w: Dictionary, e: Dictionary, lv: Dictionary) -> Array:
	if e.wall != 0 or (not lv.side and e.walk <= 0):
		e.walk = 60 + Core.pick(w, 120)
		if lv.side:
			e.face = -e.wall
		else:
			var k := Core.pick(w, 4)
			e.dx = [256, 0, -256, 0][k]
			e.dy = [0, 256, 0, -256][k]
	e.walk -= 1
	return [e.face * 256, 0] if lv.side else [e.dx, e.dy]


static func move(w: Dictionary, i: int, d: Dictionary, lv: Dictionary, b: Dictionary) -> void:
	var e: Dictionary = w.foes[i]
	var v := [0, 0]
	var g: String = e.goal
	var cx := Control_.cx(e)
	var cy := Control_.cy(e)
	var pace := 100
	if e.stun or e.wind > 0:
		pass
	elif g == "patrol":
		v = wander(w, e, lv)
		pace = 50
	elif g == "chase" or g == "goto":
		v = heading(w, e, lv, e.lx, e.ly, d.sense["all"])
	elif g == "return":
		v = heading(w, e, lv, e.hx + e.w / 2, e.hy + e.h / 2, 0)
	elif g == "flee":
		v = Core.toward(cx - e.lx, cy - e.ly, 256)
	elif g == "strafe":
		v = Core.toward(e.lx - cx, e.ly - cy, 256)
		v = [v[1], -v[0]] if w.tick / 90 % 2 else [-v[1], v[0]]
	elif g == "rest" and w.tick % 30 == 0:
		e.hp = mini(e.stats.hp, e.hp + maxi(1, e.stats.hp / 25))
	if (e.fire or g == "strafe" or g == "face") and e.mem > 0 and e.wind == 0:
		var f := Core.toward(e.lx - cx, e.ly - cy, 256)
		if f[0] != 0 or f[1] != 0:
			e.fx = f[0]
			e.fy = f[1]
			if f[0] != 0:
				e.face = signi(f[0])
	var speed: int = d.speed * pace / 100 * e.pace / 100
	if lv.side and not d.fly:
		move_side(w, e, d, lv, v, speed)
		return
	if v[0] != 0 or v[1] != 0:
		v = Crowd.steer(w.foes, b, i, v[0], v[1])
		if not e.fire and g != "strafe":
			e.fx = v[0]
			e.fy = v[1]
			if v[0] != 0:
				e.face = signi(v[0])
	e.vx = Core.near(e.vx, v[0] * speed / 256, d.accel)
	e.vy = Core.near(e.vy, v[1] * speed / 256, d.accel)
	Control_.move(e, lv, w.open, true)


static func move_side(w: Dictionary, e: Dictionary, d: Dictionary, lv: Dictionary, v: Array, speed: int) -> void:
	var dir := signi(v[0])
	var c: Dictionary = d.control.duplicate()
	var foot := Core.cell(e.y + e.h)
	var ahead := Core.cell(e.x + e.w + 512 if dir > 0 else e.x - 512)
	var solid := false
	for r in range(foot, foot + (1 if e.goal == "patrol" else 4)):
		solid = solid or Control_.tile(lv, w.open, ahead, r) != "."
	if lv.avoid.has((foot - 1) * lv.w + ahead):
		solid = false
	if dir != 0 and e.ground and not solid:
		if e.goal == "patrol":
			dir = -dir
			e.face = dir
		else:
			dir = 0
	var m := 2 if dir > 0 else 1 if dir < 0 else 0
	if c.jump > 0 and e.goal != "patrol" and e.ground and dir != 0 and Control_.hits(lv, w.open, e.x + dir * 1024, e.y, e.w, e.h):
		m |= 16
		e.held = 0
	c.speed = speed
	Control_.side(e, m, c, lv, w.open)
