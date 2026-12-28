extends RefCounted
# puzzle: empurrar blocos ate as marcas, com desfazer. Igual a puzzle.js.


static func create(lv: Dictionary) -> Dictionary:
	var z := { "at": lv.start[1] * lv.w + lv.start[0], "boxes": [], "goals": [], "undo": [], "moves": 0, "rest": 0 }
	for t in lv.things:
		if t.role == "block":
			z.boxes.append(t.y * lv.w + t.x)
		if t.role == "target":
			z.goals.append(t.y * lv.w + t.x)
	z.boxes.sort()
	return z


static func done(z: Dictionary) -> bool:
	return z.goals.all(func(g: int) -> bool: return z.boxes.has(g))


static func open_at(z: Dictionary, lv: Dictionary, i: int) -> bool:
	return lv.rows[i / int(lv.w)][i % int(lv.w)] != "#"


static func move(z: Dictionary, lv: Dictionary, dir: int) -> String:
	var d: int = [1, lv.w, -1, -lv.w][dir]
	var to: int = z.at + d
	var k: int = z.boxes.find(to)
	if not open_at(z, lv, to) or (k >= 0 and (not open_at(z, lv, to + d) or z.boxes.has(to + d))):
		return ""
	z.undo.append([z.at, to if k >= 0 else -1, to + d if k >= 0 else -1])
	if z.undo.size() > 200:
		z.undo.pop_front()
	if k >= 0:
		z.boxes[k] = to + d
		z.boxes.sort()
	z.at = to
	z.moves += 1
	return "push" if k >= 0 else "step"


static func back(z: Dictionary) -> bool:
	if z.undo.is_empty():
		return false
	var u: Array = z.undo.pop_back()
	if u[1] >= 0:
		z.boxes[z.boxes.find(u[2])] = u[1]
		z.boxes.sort()
	z.at = u[0]
	z.moves -= 1
	return true
