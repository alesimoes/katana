extends RefCounted
# crowd: separacao por vizinhanca em baldes e desvio de quem vem de frente. Igual a crowd.js.

const Core := preload("core.gd")


static func buckets(list: Array) -> Dictionary:
	var b := {}
	for i in list.size():
		var k := Vector2i(Core.cell(list[i].x), Core.cell(list[i].y))
		if not b.has(k):
			b[k] = []
		b[k].append(i)
	return b


static func steer(list: Array, b: Dictionary, i: int, dx: int, dy: int) -> Array:
	var e: Dictionary = list[i]
	var c := Core.cell(e.x)
	var r := Core.cell(e.y)
	var px := 0
	var py := 0
	for y in range(r - 1, r + 2):
		for x in range(c - 1, c + 2):
			for k in b.get(Vector2i(x, y), []):
				if k == i:
					continue
				var o: Dictionary = list[k]
				var ox: int = e.x - o.x
				var oy: int = e.y - o.y
				var d := Core.length(ox, oy)
				var room: int = e.w + 1024
				if d >= room:
					continue
				if d == 0:
					ox = 1 if k < i else -1
					oy = 0
					d = 1
				var push := 512 * (room - d) / room
				px += ox * push / d
				py += oy * push / d
				if dx * ox + dy * oy < 0:
					var turn := 1 if dx * oy - dy * ox >= 0 else -1
					px += -dy * turn * push / 512
					py += dx * turn * push / 512
	var v := [dx + px, dy + py]
	return Core.toward(v[0], v[1], 256) if Core.length(v[0], v[1]) > 256 else v
