extends RefCounted
# nav: A* na grade, malha de navegacao com funil e campo de fluxo. Igual a nav.js.

const Core := preload("core.gd")
const Control_ := preload("control.gd")
const D := [[1, 0], [0, 1], [-1, 0], [0, -1]]


static func free_at(lv: Dictionary, open: Dictionary, c: int, r: int) -> bool:
	return c >= 0 and r >= 0 and c < lv.w and r < lv.h and Control_.tile(lv, open, c, r) != "#"


static func steps(lv: Dictionary, open: Dictionary, c: int, r: int) -> Array:
	var out := []
	var ok := [false, false, false, false]
	var w: int = lv.w
	for i in 4:
		ok[i] = free_at(lv, open, c + D[i][0], r + D[i][1])
		if ok[i]:
			out.append([(r + D[i][1]) * w + c + D[i][0], 10])
	for i in 4:
		var j := (i + 1) % 4
		var x: int = c + D[i][0] + D[j][0]
		var y: int = r + D[i][1] + D[j][1]
		if ok[i] and ok[j] and free_at(lv, open, x, y):
			out.append([y * w + x, 14])
	for e in out:
		if lv.avoid.has(e[0]):
			e[1] += 200
	return out


static func less(a: Array, b: Array) -> bool:
	return a[0] < b[0] or (a[0] == b[0] and a[1] < b[1])


static func push(h: Array, e: Array) -> void:
	var i := h.size()
	h.append(e)
	while i > 0:
		var p := (i - 1) >> 1
		if not less(e, h[p]):
			break
		h[i] = h[p]
		i = p
	h[i] = e


static func pop(h: Array) -> Array:
	var top: Array = h[0]
	var e: Array = h.pop_back()
	var n := h.size()
	var i := 0
	if n == 0:
		return top
	while true:
		var k := 2 * i + 1
		if k >= n:
			break
		if k + 1 < n and less(h[k + 1], h[k]):
			k += 1
		if not less(h[k], e):
			break
		h[i] = h[k]
		i = k
	h[i] = e
	return top


static func guess(i: int, w: int, tc: int, tr: int) -> int:
	var x := absi(i % w - tc)
	var y := absi(i / w - tr)
	return 10 * maxi(x, y) + 4 * mini(x, y)


static func path(lv: Dictionary, open: Dictionary, from: int, to: int, limit: int) -> Array:
	var w: int = lv.w
	var tc := to % w
	var tr := to / w
	if from == to or not free_at(lv, open, tc, tr):
		return []
	var cost := { from: 0 }
	var back := {}
	var done := {}
	var heap := []
	var seen := 0
	push(heap, [guess(from, w, tc, tr), from])
	while not heap.is_empty():
		var i: int = pop(heap)[1]
		if done.has(i):
			continue
		done[i] = 1
		if i == to:
			var out := []
			while i != from:
				out.append(i)
				i = back[i]
			out.reverse()
			return out
		seen += 1
		if seen > limit:
			return []
		for n in steps(lv, open, i % w, i / w):
			var j: int = n[0]
			var g: int = cost[i] + n[1]
			if done.has(j) or (cost.has(j) and cost[j] <= g):
				continue
			cost[j] = g
			back[j] = i
			push(heap, [g + guess(j, w, tc, tr), j])
	return []


static func sight(lv: Dictionary, open: Dictionary, x0: int, y0: int, x1: int, y1: int) -> bool:
	var dx := x1 - x0
	var dy := y1 - y0
	var n := maxi(absi(dx), absi(dy)) / 2048 + 1
	for i in range(1, n):
		if Control_.tile(lv, open, Core.cell(x0 + dx * i / n), Core.cell(y0 + dy * i / n)) == "#":
			return false
	return true


static func wide(lv: Dictionary, open: Dictionary, x0: int, y0: int, x1: int, y1: int, r: int) -> bool:
	return sight(lv, open, x0 - r, y0 - r, x1 - r, y1 - r) and sight(lv, open, x0 + r, y0 - r, x1 + r, y1 - r) \
		and sight(lv, open, x0 - r, y0 + r, x1 - r, y1 + r) and sight(lv, open, x0 + r, y0 + r, x1 + r, y1 + r)


static func flow(lv: Dictionary, open: Dictionary, to: int) -> Array:
	var dist := []
	dist.resize(lv.w * lv.h)
	dist.fill(-1)
	var heap := [[0, to]]
	while not heap.is_empty():
		var e := pop(heap)
		if dist[e[1]] >= 0:
			continue
		dist[e[1]] = e[0]
		for n in steps(lv, open, e[1] % int(lv.w), e[1] / int(lv.w)):
			if dist[n[0]] < 0:
				push(heap, [e[0] + n[1], n[0]])
	return dist


static func downhill(lv: Dictionary, open: Dictionary, dist: Array, i: int) -> int:
	var best := i
	var d: int = dist[i]
	for n in steps(lv, open, i % int(lv.w), i / int(lv.w)):
		if dist[n[0]] >= 0 and (d < 0 or dist[n[0]] < d):
			d = dist[n[0]]
			best = n[0]
	return best


static func shared(lv: Dictionary, open: Dictionary, to: int) -> Array:
	var names := open.keys()
	names.sort()
	var key := str(to) + "|" + ".".join(names)
	if not lv.has("flows") or lv.flows.size() > 16:
		lv.flows = {}
	if not lv.flows.has(key):
		lv.flows[key] = flow(lv, open, to)
	return lv.flows[key]


static func mesh(lv: Dictionary, open: Dictionary) -> Dictionary:
	var width: int = lv.w
	var of := []
	of.resize(lv.w * lv.h)
	of.fill(-1)
	var rects := []
	var links := []
	var can := func(c: int, r: int) -> bool: return free_at(lv, open, c, r) and of[r * width + c] < 0 and not lv.avoid.has(r * width + c)
	for r in lv.h:
		for c in width:
			if not can.call(c, r):
				continue
			var w := 1
			var h := 1
			var ok := true
			while can.call(c + w, r):
				w += 1
			while ok:
				for x in w:
					ok = ok and can.call(c + x, r + h)
				if ok:
					h += 1
			for y in h:
				for x in w:
					of[(r + y) * width + c + x] = rects.size()
			rects.append([c, r, w, h])
	for a in rects.size():
		links.append([])
		for b in rects.size():
			var A: Array = rects[a]
			var B: Array = rects[b]
			var x0 := maxi(A[0], B[0])
			var x1 := mini(A[0] + A[2], B[0] + B[2])
			var y0 := maxi(A[1], B[1])
			var y1 := mini(A[1] + A[3], B[1] + B[3])
			if a != b and ((x0 == x1 and y0 < y1) or (y0 == y1 and x0 < x1)):
				links[a].append([b, x0 * Core.CELL, y0 * Core.CELL, x1 * Core.CELL, y1 * Core.CELL])
	return { "rects": rects, "of": of, "links": links }


static func cross(a: Array, b: Array, c: Array) -> int:
	return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


static func route(lv: Dictionary, open: Dictionary, m: Dictionary, x0: int, y0: int, x1: int, y1: int, r: int) -> Array:
	var a: int = m.of[Core.cell(y0) * lv.w + Core.cell(x0)]
	var b: int = m.of[Core.cell(y1) * lv.w + Core.cell(x1)]
	if a < 0 or b < 0:
		return []
	var cost := { a: 0 }
	var back := {}
	var via := {}
	var at := { a: [x0, y0] }
	var done := {}
	var heap := [[0, a]]
	while not heap.is_empty():
		var i: int = pop(heap)[1]
		if done.has(i):
			continue
		done[i] = 1
		if i == b:
			break
		for l in m.links[i]:
			var mid := [clampi(at[i][0], l[1], l[3]), clampi(at[i][1], l[2], l[4])]
			var g: int = cost[i] + Core.length(mid[0] - at[i][0], mid[1] - at[i][1]) + 1
			if done.has(l[0]) or (cost.has(l[0]) and cost[l[0]] <= g):
				continue
			cost[l[0]] = g
			back[l[0]] = i
			via[l[0]] = l
			at[l[0]] = mid
			push(heap, [g + Core.length(x1 - mid[0], y1 - mid[1]), l[0]])
	if not done.has(b):
		return []
	var doors := []
	var k := b
	while k != a:
		var p: Array = via[k]
		var from: Array = m.rects[back[k]]
		var c := [from[0] * Core.CELL + from[2] * Core.CELL / 2, from[1] * Core.CELL + from[3] * Core.CELL / 2]
		var u := [p[1], p[2] + r] if p[1] == p[3] else [p[1] + r, p[2]]
		var v := [p[3], p[4] - r] if p[1] == p[3] else [p[3] - r, p[4]]
		doors.append([u, v] if cross(c, u, v) > 0 else [v, u])
		k = back[k]
	doors.reverse()
	doors.append([[x1, y1], [x1, y1]])
	var out := []
	var apex := [x0, y0]
	var L: Array = doors[0][0]
	var R: Array = doors[0][1]
	var li := 0
	var ri := 0
	var i := 1
	while i < doors.size():
		var nl: Array = doors[i][0]
		var nr: Array = doors[i][1]
		if cross(apex, R, nr) <= 0:
			if apex == R or cross(apex, L, nr) > 0:
				R = nr
				ri = i
			else:
				out.append(L)
				apex = L
				i = li + 1
				R = apex
				ri = li
				continue
		if cross(apex, L, nl) >= 0:
			if apex == L or cross(apex, R, nl) < 0:
				L = nl
				li = i
			else:
				out.append(R)
				apex = R
				i = ri + 1
				L = apex
				li = ri
				continue
		i += 1
	for j in out.size():
		var kc := Core.cell(out[j][0] + 4096)
		var kr := Core.cell(out[j][1] + 4096)
		var wall := []
		for d in [[-1, -1], [0, -1], [-1, 0], [0, 0]]:
			var cell_at: int = (kr + d[1]) * lv.w + kc + d[0]
			if cell_at < 0 or cell_at >= m.of.size() or m.of[cell_at] < 0:
				wall.append(d)
		if wall.size() == 1 and out[j] != [x1, y1]:
			out[j] = [kc * Core.CELL + (r if wall[0][0] < 0 else -r), kr * Core.CELL + (r if wall[0][1] < 0 else -r)]
	out.append([x1, y1])
	var clean := []
	var last := [x0, y0]
	for q in out:
		if q != last:
			clean.append(q)
		last = q
	for j in clean.size():
		var o: Array = clean[j - 1] if j > 0 else [x0, y0]
		if not wide(lv, open, o[0], o[1], clean[j][0], clean[j][1], r):
			return pull(lv, open, path(lv, open, Core.cell(y0) * lv.w + Core.cell(x0), Core.cell(y1) * lv.w + Core.cell(x1), lv.w * lv.h), x0, y0, x1, y1, r)
	return clean


static func pull(lv: Dictionary, open: Dictionary, cells: Array, x0: int, y0: int, x1: int, y1: int, r: int) -> Array:
	var out := []
	var at := [x0, y0]
	var p := cells.map(func(c: int) -> Array: return [c % int(lv.w) * Core.CELL + 4096, c / int(lv.w) * Core.CELL + 4096])
	p.append([x1, y1])
	var i := 0
	while i < p.size():
		var k := p.size() - 1
		while k > i and not wide(lv, open, at[0], at[1], p[k][0], p[k][1], r):
			k -= 1
		at = p[k]
		out.append(at)
		i = k + 1
	return out
