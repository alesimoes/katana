extends RefCounted
# core: numeros inteiros, sorteio com semente, copia e resumo do estado. As mesmas contas de core.js: o mesmo jogo da o mesmo resultado.
# Medida: 1 celula = 1 m = 8192. O estado e feito de Dictionary e Array.

const CELL := 8192


static func cell(v: int) -> int:
	return v / CELL if v >= 0 else -((-v + CELL - 1) / CELL)


static func near(v: int, to: int, by: int) -> int:
	return mini(to, v + by) if v < to else maxi(to, v - by)


static func length(x: int, y: int) -> int:
	return int(sqrt(float(x * x + y * y)))


static func toward(x: int, y: int, n: int) -> Array:
	var l := length(x, y)
	return [0, 0] if l == 0 else [x * n / l, y * n / l]


static func random(s: Dictionary) -> int:
	s.rng = (s.rng + 0x6d2b79f5) & 0xffffffff
	var a: int = s.rng
	var t := ((a ^ (a >> 15)) * (1 | a)) & 0xffffffff
	t = (t ^ (t + (((t ^ (t >> 7)) * (61 | t)) & 0xffffffff))) & 0xffffffff
	return t ^ (t >> 14)


static func pick(s: Dictionary, n: int) -> int:
	return (random(s) * n) >> 32


static func weighted(s: Dictionary, list: Array) -> int:
	var sum := 0
	for e in list:
		sum += e[0]
	if sum <= 0:
		return -1
	var r := pick(s, sum)
	for i in list.size():
		r -= list[i][0]
		if r < 0:
			return i
	return -1


# numeros lidos de JSON chegam com fracao; as regras so usam inteiros
static func whole(v: Variant) -> Variant:
	if v is float:
		return int(v)
	if v is Array:
		return v.map(whole)
	if v is Dictionary:
		var o := {}
		for k in v:
			o[k] = whole(v[k])
		return o
	return v


static func text(v: Variant) -> String:
	if v == null:
		return "null"
	if v is String:
		return "'" + v + "'"
	if v is bool:
		return "1" if v else "0"
	if v is Array:
		return "[" + ",".join(v.map(text)) + "]"
	if v is Dictionary:
		# chaves criadas com ponto podem ser StringName, que ordena a parte: ordena sempre como String, como no navegador
		var names: Array = v.keys().map(func(k: Variant) -> String: return str(k))
		names.sort()
		return "{" + ",".join(names.map(func(k: String) -> String: return k + ":" + text(v[k]))) + "}"
	return str(v)


static func fnv(t: String) -> int:
	var h := 2166136261
	for i in t.length():
		h = ((h ^ (t.unicode_at(i) & 255)) * 16777619) & 0xffffffff
	return h


static func sum(v: Variant) -> int:
	return fnv(text(v))
