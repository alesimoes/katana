extends RefCounted
# net: rollback e servidor com predicao. Igual a net.js: devolve e recebe mensagens (Dictionary), quem envia e o jogo.

const Core := preload("core.gd")
const World := preload("world.gd")


static func create(game: Dictionary, seed_value: int, players: int, me: int, delay: int, window: int) -> Dictionary:
	var s := { "game": game, "n": players, "me": me, "delay": delay, "window": window, "frame": 0, "w": World.create(game, seed_value, players, 0), "inp": [], "used": [], "last": [], "ack": [],
		"saves": {}, "sums": {}, "dirty": -1, "desync": -1, "back": 0, "stalls": 0, "lead": 0, "gap": 0, "sum": [0, 0] }
	for i in players:
		var first := {}
		for f in delay:
			first[f] = 0
		s.inp.append(first)
		s.used.append({})
		s.last.append(delay - 1)
		s.ack.append(delay - 1)
	return s


static func guess(s: Dictionary, p: int, f: int) -> int:
	return s.inp[p][f] if f <= s.last[p] else s.inp[p][s.last[p]] if s.last[p] >= 0 else 0


static func run(s: Dictionary) -> void:
	var m := []
	s.saves[s.frame] = s.w.duplicate(true)
	for p in s.n:
		m.append(guess(s, p, s.frame))
		s.used[p][s.frame] = m[p]
	World.step(s.w, m, s.game)
	s.frame += 1


static func advance(s: Dictionary, mask: int) -> Dictionary:
	var ran := 0
	if s.dirty >= 0:
		var to: int = s.frame
		s.back = maxi(s.back, to - s.dirty)
		s.w = s.saves[s.dirty].duplicate(true)
		s.frame = s.dirty
		s.dirty = -1
		while s.frame < to:
			run(s)
	if s.frame - s.last.min() > s.window or s.lead > 2:
		s.stalls += 1
		s.lead = maxi(0, s.lead - 3)
	else:
		var f: int = s.frame + s.delay
		if f > s.last[s.me]:
			s.inp[s.me][f] = mask
			s.last[s.me] = f
		run(s)
		ran = 1
	var sure: int = s.last.min()
	var check := (sure + 1) / 30 * 30
	if check > s.sum[0] and s.saves.has(check) and check <= s.frame:
		s.sum = [check, Core.sum(s.saves[check])]
		s.sums[check] = s.sum[1]
		s.sums.erase(check - 300)
	for f in s.saves.keys():
		if f < sure - 1 and f < s.frame - s.window - 1 and f < s.sum[0]:
			s.saves.erase(f)
	var from: int = s.last[s.me]
	for i in s.n:
		if i != s.me:
			from = mini(from, s.ack[i])
	var list := []
	for f in range(from + 1, s.last[s.me] + 1):
		list.append(s.inp[s.me][f])
	return { "ran": ran, "send": { "p": s.me, "f": from + 1, "i": list, "a": s.last.duplicate(), "t": s.frame, "g": s.gap, "h": s.sum } }


static func receive(s: Dictionary, msg: Dictionary) -> bool:
	var p: int = msg.get("p", -1)
	if p < 0 or p >= s.n or p == s.me or not msg.get("i") is Array:
		return false
	for k in msg.i.size():
		var f: int = msg.f + k
		var m: int = int(msg.i[k]) & 511
		if f != s.last[p] + 1:
			continue
		s.inp[p][f] = m
		s.last[p] = f
		if f < s.frame and s.used[p][f] != m and (s.dirty < 0 or f < s.dirty):
			s.dirty = f
	s.ack[p] = maxi(s.ack[p], msg.a[s.me])
	s.gap = s.frame - int(msg.t)
	s.lead = (s.gap - int(msg.g)) / 2
	if s.sums.has(int(msg.h[0])) and s.sums[int(msg.h[0])] != int(msg.h[1]) and s.desync < 0:
		s.desync = int(msg.h[0])
	return true


static func server(game: Dictionary, seed_value: int, players: int) -> Dictionary:
	var v := { "game": game, "w": World.create(game, seed_value, players, 0), "queue": [], "done": [], "mask": [] }
	for i in players:
		v.queue.append([])
		v.done.append(0)
		v.mask.append(0)
	return v


static func command(v: Dictionary, p: int, list: Array) -> void:
	for c in list:
		var q: Array = v.queue[p]
		var last: int = q[-1][0] if not q.is_empty() else v.done[p]
		if c[0] == last + 1 and q.size() < 30:
			q.append([int(c[0]), int(c[1]) & 511])


static func tick(v: Dictionary) -> Dictionary:
	for p in v.queue.size():
		if not v.queue[p].is_empty():
			var c: Array = v.queue[p].pop_front()
			v.done[p] = c[0]
			v.mask[p] = c[1]
	World.step(v.w, v.mask, v.game)
	return { "w": v.w.duplicate(true), "done": v.done.duplicate(), "mask": v.mask.duplicate() }


static func client(game: Dictionary, seed_value: int, players: int, me: int) -> Dictionary:
	var mask := []
	mask.resize(players)
	mask.fill(0)
	return { "game": game, "me": me, "w": World.create(game, seed_value, players, 0), "n": 0, "wait": [], "mask": mask, "fixes": 0 }


static func press(c: Dictionary, mask: int) -> Array:
	c.n += 1
	c.wait.append([c.n, mask])
	if c.wait.size() > 120:
		c.wait.pop_front()
	c.mask[c.me] = mask
	World.step(c.w, c.mask, c.game)
	return c.wait.slice(-30)


static func correct(c: Dictionary, snap: Dictionary) -> Array:
	var old := [c.w.players[c.me].x, c.w.players[c.me].y]
	c.wait = c.wait.filter(func(k: Array) -> bool: return k[0] > snap.done[c.me])
	c.w = snap.w.duplicate(true)
	c.mask = snap.mask.duplicate()
	for k in c.wait:
		c.mask[c.me] = k[1]
		World.step(c.w, c.mask, c.game)
	var now: Dictionary = c.w.players[c.me]
	if old[0] != now.x or old[1] != now.y:
		c.fixes += 1
	return [old[0] - now.x, old[1] - now.y]
