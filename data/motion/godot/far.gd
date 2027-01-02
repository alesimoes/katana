extends Node
## De longe, as copias leves do modelo: <modelo>_lod1.glb, _lod2.glb... ao lado dele. As distancias estao em data/rules.json ("far"), contadas em
## tamanhos da coisa, e valem para pessoa, cavalo, carro e objeto. Uma pessoa troca a malha no mesmo esqueleto: animacao, armas e cabelo que balanca nao mudam.
## Uso: load("res://scripts/far.gd").attach(modelo). Sem copias, nao faz nada.

static var R: Dictionary = (JSON.parse_string(FileAccess.get_file_as_string("res://data/rules.json")) as Dictionary).get("far", {})      # as regras, iguais em todo motor

var model: Node3D
var level := 0                          # 0 = o modelo inteiro
var mid := Vector3.ZERO                 # o meio da coisa, no espaco do modelo
var at: Array[float] = []               # ate que distancia vale cada nivel, em metros
var same := {}                          # MeshInstance3D sem pele -> malha em cada nivel (null = a copia nao tem essa peca)
var sets: Array = []                    # por nivel, as malhas que so aparecem nele


static func paths(file: String, id := "") -> Array[String]:
	var tries: Array[String] = [file.get_basename()]
	for tail in ["_live", "-live"]:
		if tries[0].ends_with(tail):      # o arquivo com os movimentos chama-se X_live.glb; as copias, X_lod1.glb
			tries.append(tries[0].left(-tail.length()))
	if id != "":
		tries.append("res://assets/" + id)
	for stem in tries:
		var out: Array[String] = []
		while out.size() < R.at.size() and ResourceLoader.exists("%s_lod%d.glb" % [stem, out.size() + 1]):
			out.append("%s_lod%d.glb" % [stem, out.size() + 1])
		if not out.is_empty():
			return out
	return []


static func attach(thing: Node3D, id := "") -> void:
	if not R.get("on", false) or thing.has_node("Far") or thing.scene_file_path == "":
		return
	var files := paths(thing.scene_file_path, id)
	if files.is_empty():
		return
	var f: Node = load("res://scripts/far.gd").new()
	f.name = "Far"
	f.setup(thing, files)
	thing.add_child(f)


static func _place(top: Node3D, n: Node3D) -> Transform3D:      # de n para o espaco de top, mesmo fora da cena
	var t := Transform3D.IDENTITY
	var x: Node = n
	while x != top and x is Node3D:
		t = (x as Node3D).transform * t
		x = x.get_parent()
	return t


func setup(thing: Node3D, files: Array[String]) -> void:
	model = thing
	var skeleton: Skeleton3D = null
	for s in thing.find_children("*", "Skeleton3D", true, false):
		skeleton = s
	var box := AABB()
	var skinned: Array[MeshInstance3D] = []
	var named := {}
	for m: MeshInstance3D in thing.find_children("*", "MeshInstance3D", true, false):
		var b := _place(thing, m) * m.get_aabb()
		box = b if box.size == Vector3.ZERO else box.merge(b)
		if m.skin:
			skinned.append(m)
		else:
			same[m] = [m.mesh]
			named[String(m.name)] = m
	mid = box.get_center()
	sets.append(skinned)
	for file in files:
		at.append(float(R.at[at.size()]) * box.get_longest_axis_size())
		var copy: Node3D = load(file).instantiate()
		var alone: Array[MeshInstance3D] = []
		for m in same:
			same[m].append(null)
		for m: MeshInstance3D in copy.find_children("*", "MeshInstance3D", true, false):
			var twin: MeshInstance3D = named.get(String(m.name))
			if m.skin == null and twin:
				same[twin][-1] = m.mesh
				continue
			var home: Node3D = skeleton if m.skin and skeleton else thing
			var t := m.transform if m.skin else _place(copy, m)
			m.owner = null
			m.get_parent().remove_child(m)
			home.add_child(m)
			m.transform = t
			m.skeleton = m.get_path_to(skeleton) if m.skin and skeleton else NodePath()
			if m.skin and not skinned.is_empty() and m.skin.get_bind_count() == skinned[0].skin.get_bind_count():
				m.skin = skinned[0].skin      # os mesmos ossos na mesma ordem; o nome nao serve, porque a importacao troca o de um osso repetido
			m.visible = false
			alone.append(m)
		sets.append(alone)
		copy.free()


func _process(_delta: float) -> void:
	var cam := get_viewport().get_camera_3d()
	if cam == null or not model.is_visible_in_tree():
		return
	var d := cam.global_position.distance_to(model.global_transform * mid)
	var want := level
	while want < at.size() and d > at[want]:
		want += 1
	while want > 0 and d < at[want - 1] * float(R.back):      # volta um pouco antes: na beira, nao fica trocando
		want -= 1
	if want != level:
		show_level(want)


func show_level(n: int) -> void:
	for m: MeshInstance3D in sets[level]:
		m.visible = false
	for m: MeshInstance3D in sets[n]:
		m.visible = true
	for m: MeshInstance3D in same:
		m.mesh = same[m][n]
	level = n
