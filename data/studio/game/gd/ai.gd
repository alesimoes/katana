extends RefCounted
# ai: maquina de estados, arvore de comportamento, utilidade e GOAP, por dados. Igual a ai.js.

const Core := preload("core.gd")
const Nav := preload("nav.gd")


static func ask(test: Callable, phrase: String) -> bool:
	if phrase.begins_with("not "):
		return not ask(test, phrase.substr(4))
	var p := phrase.split(":")
	return test.call(p[0], int(p[1]) if p.size() > 1 else 0)


static func all(test: Callable, list: Array) -> bool:
	return list.all(func(c: String) -> bool: return ask(test, c))


static func fsm(d: Dictionary, m: Dictionary, test: Callable, act: Callable) -> String:
	if not m.has("at"):
		m.at = d.start
	for t in d.states[m.at].to:
		if ask(test, t[0]):
			m.at = t[1]
			break
	act.call(d.states[m.at].do)
	return m.at


static func tree(d: Variant, m: Dictionary, now: int, test: Callable, act: Callable) -> int:
	if not m.has("run"):
		m.run = {}
		m.cool = {}
	var next := {}
	var out := visit(d, "r", m, next, now, test, act)
	m.run = next
	return out


static func visit(n: Variant, id: String, m: Dictionary, next: Dictionary, now: int, test: Callable, act: Callable) -> int:
	if n is String:
		if n.ends_with("?"):
			return 1 if ask(test, n.trim_suffix("?")) else 0
		return act.call(n)
	var r := 0
	match n[0]:
		"sel":
			for i in range(1, n.size()):
				r = visit(n[i], id + "." + str(i), m, next, now, test, act)
				if r != 0:
					return r
			return 0
		"seq":
			for i in range(m.run.get(id, 1), n.size()):
				r = visit(n[i], id + "." + str(i), m, next, now, test, act)
				if r == 2:
					next[id] = i
				if r != 1:
					return r
			return 1
		"par":
			var good := 0
			var bad := 0
			for i in range(2, n.size()):
				r = visit(n[i], id + "." + str(i), m, next, now, test, act)
				if r == 1:
					good += 1
				elif r == 0:
					bad += 1
			return 1 if good >= n[1] else 0 if bad > n.size() - 2 - n[1] else 2
		"not":
			r = visit(n[1], id + ".1", m, next, now, test, act)
			return 2 if r == 2 else 1 - r
		"cool":
			if m.cool.get(id, 0) > now:
				return 0
			r = visit(n[2], id + ".2", m, next, now, test, act)
			if r == 1:
				m.cool[id] = now + n[1]
			return r
		"wait":
			var end: int = m.run.get(id, now + n[1])
			if now >= end:
				return 1
			next[id] = end
			return 2
	return 0


static func curve(v: int, kind: String) -> int:
	var p := kind.split(":")
	var at := int(p[1]) if p.size() > 1 else 0
	v = clampi(v, 0, 100)
	match p[0]:
		"down": return 100 - v
		"square": return v * v / 100
		"over": return 100 if v >= at else 0
		"under": return 100 if v <= at else 0
	return v


static func scores(d: Array, m: Dictionary, measure: Callable) -> Array:
	var out := []
	for i in d.size():
		var s: int = d[i].base
		for f in d[i].of:
			s = s * curve(measure.call(f[0]), f[1]) / 100
		out.append(s + s / 8 if m.get("pick", -1) == i else s)
	return out


static func utility(d: Array, m: Dictionary, measure: Callable, act: Callable) -> int:
	var s := scores(d, m, measure)
	var best := -1
	for i in s.size():
		if s[i] > 0 and (best < 0 or s[i] > s[best]):
			best = i
	m.pick = best
	if best >= 0:
		act.call(d[best].do)
	return best


static func holds(facts: Dictionary, want: Dictionary) -> bool:
	for k in want:
		if facts.get(k, 0) != want[k]:
			return false
	return true


static func plan(actions: Dictionary, facts: Dictionary, goal: Dictionary, limit: int) -> Variant:
	var list := [{ "f": facts, "back": -1, "by": "", "cost": 0 }]
	var heap := [[0, 0]]
	var best := {}
	var seen := 0
	while not heap.is_empty() and seen < limit:
		seen += 1
		var i: int = Nav.pop(heap)[1]
		var n: Dictionary = list[i]
		if best.get(Core.text(n.f), n.cost) < n.cost:
			continue
		if holds(n.f, goal):
			var out := []
			while list[i].back >= 0:
				out.append(list[i].by)
				i = list[i].back
			out.reverse()
			return out
		for a in actions:
			if not holds(n.f, actions[a].needs):
				continue
			var f: Dictionary = n.f.duplicate()
			var cost: int = n.cost + actions[a].cost
			f.merge(actions[a].makes, true)
			var key := Core.text(f)
			if best.has(key) and best[key] <= cost:
				continue
			best[key] = cost
			list.append({ "f": f, "back": i, "by": a, "cost": cost })
			Nav.push(heap, [cost, list.size() - 1])
	return null


static func goap(d: Dictionary, m: Dictionary, test: Callable, act: Callable) -> String:
	var facts := {}
	for k in d.facts:
		facts[k] = 1 if ask(test, d.facts[k]) else 0
	for g in d.goals:
		if not all(test, g["if"]) or holds(facts, g.want):
			continue
		var steps: Variant = plan(d.actions, facts, g.want, 400)
		if steps == null or steps.is_empty():
			continue
		m.plan = steps
		act.call(steps[0])
		return steps[0]
	m.plan = []
	return ""
