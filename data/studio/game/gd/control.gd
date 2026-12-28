extends RefCounted
# control: andar, pular, correr e bater no cenario. Igual a control.js.

const Core := preload("core.gd")
const S := Core.CELL


static func body(cx: int, cy: int, w: int, h: int) -> Dictionary:
	return { "x": cx - w / 2, "y": cy - h / 2, "w": w, "h": h, "vx": 0, "vy": 0, "face": 1, "fx": 256, "fy": 0,
		"ground": 0, "coyote": 0, "buffer": 0, "air": 0, "wall": 0, "rise": 0, "dash": 0, "dashWait": 0, "held": 0 }


static func tile(lv: Dictionary, open: Dictionary, c: int, r: int) -> String:
	if c < 0 or c >= lv.w:
		return "#"
	if r < 0 or r >= lv.h:
		return "." if lv.side else "#"
	var i: int = r * lv.w + c
	if lv.door.has(i):
		return "." if open.has(str(i)) else "#"
	var t: String = lv.rows[r][c]
	return t if t == "#" or t == "-" else "."


static func hits(lv: Dictionary, open: Dictionary, x: int, y: int, w: int, h: int) -> bool:
	for r in range(Core.cell(y), Core.cell(y + h - 1) + 1):
		for c in range(Core.cell(x), Core.cell(x + w - 1) + 1):
			if tile(lv, open, c, r) == "#":
				return true
	return false


static func floor_at(lv: Dictionary, open: Dictionary, x: int, w: int, y0: int, y1: int) -> int:
	var r := Core.cell(y1 - 1)
	if y0 > r * S:
		return -1
	for c in range(Core.cell(x), Core.cell(x + w - 1) + 1):
		if tile(lv, open, c, r) == "-":
			return r * S
	return -1


static func move(b: Dictionary, lv: Dictionary, open: Dictionary, drop: bool) -> void:
	b.vx = clampi(b.vx, 1 - S, S - 1)
	b.vy = clampi(b.vy, 1 - S, S - 1)
	b.wall = 0
	b.ground = 0
	if b.vx != 0:
		var n: int = b.x + b.vx
		if hits(lv, open, n, b.y, b.w, b.h):
			b.wall = signi(b.vx)
			b.x = Core.cell(n + b.w - 1) * S - b.w if b.vx > 0 else (Core.cell(n) + 1) * S
			b.vx = 0
		else:
			b.x = n
	if b.vy != 0:
		var n: int = b.y + b.vy
		if hits(lv, open, b.x, n, b.w, b.h):
			if b.vy > 0:
				b.y = Core.cell(n + b.h - 1) * S - b.h
				b.ground = 1
			else:
				b.y = (Core.cell(n) + 1) * S
			b.vy = 0
		else:
			var top := floor_at(lv, open, b.x, b.w, b.y + b.h, n + b.h) if lv.side and b.vy > 0 and not drop else -1
			if top >= 0:
				b.y = top - b.h
				b.ground = 1
				b.vy = 0
			else:
				b.y = n


static func side(b: Dictionary, m: int, c: Dictionary, lv: Dictionary, open: Dictionary) -> void:
	var dir := (m >> 1 & 1) - (m & 1)
	var jump := m >> 4 & 1
	var press: bool = jump == 1 and b.held == 0
	b.held = jump
	if dir != 0:
		b.face = dir
		b.fx = dir * 256
		b.fy = 0
	if b.dashWait > 0:
		b.dashWait -= 1
	if c.dash > 0 and (m & 128) and b.dash == 0 and b.dashWait == 0:
		b.dash = c.dashFor
		b.dashWait = c.dashWait
	if b.dash > 0:
		b.dash -= 1
		b.vx = b.face * c.dash
		b.vy = 0
	else:
		b.vx = Core.near(b.vx, dir * c.speed, c.turn if not b.ground else c.accel if dir != 0 else c.friction)
		b.vy = mini(c.fall, b.vy + c.gravity)
	if b.ground:
		b.coyote = c.coyote
		b.air = c.airJumps
	elif b.coyote > 0:
		b.coyote -= 1
	if press:
		b.buffer = c.buffer
	elif b.buffer > 0:
		b.buffer -= 1
	if b.buffer > 0:
		var go := false
		if b.coyote > 0:
			go = true
		elif c.wallJump and b.wall != 0:
			go = true
			b.vx = -b.wall * c.speed
		elif press and b.air > 0:
			go = true
			b.air -= 1
		if go:
			b.vy = -c.jump
			b.buffer = 0
			b.coyote = 0
			b.rise = 1
			b.dash = 0
	if b.vy >= 0:
		b.rise = 0
	elif not jump and b.rise:
		b.vy = b.vy * c.cut / 100
		b.rise = 0
	move(b, lv, open, m & 8 != 0)


static func top(b: Dictionary, m: int, c: Dictionary, lv: Dictionary, open: Dictionary) -> void:
	var dx := (m >> 1 & 1) - (m & 1)
	var dy := (m >> 3 & 1) - (m >> 2 & 1)
	var k := 181 if dx != 0 and dy != 0 else 256
	if dx != 0 or dy != 0:
		b.fx = dx * k
		b.fy = dy * k
		if dx != 0:
			b.face = dx
	if b.dashWait > 0:
		b.dashWait -= 1
	if c.dash > 0 and (m & 128) and b.dash == 0 and b.dashWait == 0:
		b.dash = c.dashFor
		b.dashWait = c.dashWait
	if b.dash > 0:
		b.dash -= 1
		b.vx = b.fx * c.dash / 256
		b.vy = b.fy * c.dash / 256
	else:
		b.vx = Core.near(b.vx, dx * k * c.speed / 256, c.accel if dx != 0 else c.friction)
		b.vy = Core.near(b.vy, dy * k * c.speed / 256, c.accel if dy != 0 else c.friction)
	move(b, lv, open, false)


static func cx(b: Dictionary) -> int:
	return b.x + b.w / 2


static func cy(b: Dictionary) -> int:
	return b.y + b.h / 2


static func overlap(a: Dictionary, x: int, y: int, w: int, h: int) -> bool:
	return a.x < x + w and x < a.x + a.w and a.y < y + h and y < a.y + a.h
