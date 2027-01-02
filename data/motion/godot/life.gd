extends Node
# O corpo que se move e luta: anda, corre, pula, agacha, rola, golpeia, defende, esquiva, apanha, cai, levanta, mira e atira.
# Fica dentro de um CharacterBody3D (scripts/mover.gd). Os numeros (tempo do golpe, por onde ele passa, combos, armas) vem de
# data/motion/<id>.json, medidos nas proprias animacoes: sem modelo na tela a luta e a mesma, e os testes jogam sem tela.
# Espaco dos dados: metros, frente +Z, esquerda +X. Frente do no: -Z.

signal struck(who: Node, damage: float)      # acertou alguem
signal did(what: String)                     # attack, block, dodge, shoot, stunned, down, up, equip, guard (parou um golpe): os testes ouvem

const Touch := preload("res://scripts/life_touch.gd")
const Shot := preload("res://scripts/life_shot.gd")
const Sway := preload("res://scripts/sway.gd")
const Far := preload("res://scripts/far.gd")      # as copias leves, de longe
static var R: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://data/rules.json"))      # as regras, iguais em todo motor

static var everyone: Array[Node] = []

var body: CharacterBody3D
var clips := {}
var facts := {}
var style := {}
var arms := {}              # nome -> dados da arma
var order: Array[String] = []
var held := {}              # a arma na mao; vazio = maos livres
var state := "free"         # free, act, block, aim, stun, down, dead
var act := ""
var t := 0.0
var span := 1.0
var gone := Vector3.ZERO    # quanto do deslocamento do movimento ja foi andado
var hit_already: Array[Node] = []
var queued := ""
var stamina := 100.0
var rest := 0.0
var slow := 0.0
var crouched := false
var scale_ := 1.0           # o dano desta pessoa: 1 = o que esta nos dados
var side := ""              # quem e do mesmo lado nao se acerta
var steer := Vector3.ZERO   # lado para onde a esquiva vai, no mundo
var foe: Node3D             # quem esta na frente
var goal := Vector3.ZERO    # onde mira
var loaded := false
var rounds := {}             # arma de fogo: quantos tiros restam em cada uma
var aiming := false
var last_way := Vector3.ZERO      # o ultimo golpe que levou: de onde veio e com o que
var last_by := ""
var shown_ammo := false
var then := ""              # o que fazer quando o movimento acabar
var air := 0.0
var top := 0.0      # o ponto mais alto desde que saiu do chao
var clock := 0.0
var brain := 0.0            # inimigo: tempo ate decidir de novo
var plan := ""
var last_hit := 0.0
var gear := {}              # coisa usada nos movimentos (moto, bola, corda): modelo e animacoes
var folk := ""              # o id desta pessoa: os arquivos dela
var firm := 0.0             # ate quando um golpe nao o faz parar
var tried := -9.0          # quando atacou por ultimo
var spent: Array[String] = []      # armas arremessadas
var strength := {}          # arma achada no jogo: o dano que o projeto deu a ela, 1 = o comum

var player: AnimationPlayer
var names := {}             # nome do dado -> nome no AnimationPlayer
var skeleton: Skeleton3D
var touch: Touch
var now := ""
var mounted: Node3D         # o cavalo em que esta (scripts/horse.gd)
var models := {}            # arma -> {hand, back, mesh, ammo}


static func has_data(id: String) -> bool:
	return FileAccess.file_exists("res://data/motion/%s.json" % id)


static func keys() -> void:
	var want := {"heavy": [KEY_Q], "dodge": [KEY_ALT], "crouch": [KEY_C], "weapon": [KEY_TAB], "block": [], "throw": [KEY_G]}
	var pads := {"heavy": JOY_BUTTON_Y, "dodge": JOY_BUTTON_B, "crouch": JOY_BUTTON_RIGHT_STICK, "weapon": JOY_BUTTON_DPAD_UP, "throw": JOY_BUTTON_DPAD_RIGHT}
	for a in want:
		if InputMap.has_action(a):
			continue
		InputMap.add_action(a, 0.3)
		for k in want[a]:
			var e := InputEventKey.new()
			e.physical_keycode = k
			InputMap.action_add_event(a, e)
		if pads.has(a):
			var b := InputEventJoypadButton.new()
			b.button_index = pads[a]
			InputMap.action_add_event(a, b)
		if a == "block":
			var m := InputEventMouseButton.new()
			m.button_index = MOUSE_BUTTON_RIGHT
			InputMap.action_add_event(a, m)
			var x := InputEventJoypadMotion.new()
			x.axis = JOY_AXIS_TRIGGER_LEFT
			x.axis_value = 1.0
			InputMap.action_add_event(a, x)


func setup(owner_body: CharacterBody3D, id: String, model: Node3D) -> bool:
	body = owner_body
	folk = id
	var d: Variant = JSON.parse_string(FileAccess.get_file_as_string("res://data/motion/%s.json" % id))
	if not d is Dictionary or not d.has("motion") or not d.has("life"):
		push_error("data/motion/%s.json is damaged: build the project again" % id)
		return false
	clips = d.motion
	facts = d.life
	style = facts.style
	for w in facts.weapons:
		arms[w.name] = w
		if w.name in facts.get("own", []) and not _is_partner(w.name):
			order.append(w.name)
	everyone = everyone.filter(func(n): return is_instance_valid(n))
	everyone.append(self)
	if model:
		Far.attach(model, id)      # antes das armas e da moto: so o corpo tem copias para longe
		_dress(model)
	return true


func _exit_tree() -> void:
	everyone.erase(self)


func _is_partner(n: String) -> bool:      # a espada que so acompanha o escudo
	for w in facts.weapons:
		if w.get("with", "") == n:
			return true
	return false


# ---- modelo, esqueleto e armas ----
func _dress(model: Node3D) -> void:
	for n in model.find_children("*", "AnimationPlayer", true, false):
		player = n
	for n in model.find_children("*", "Skeleton3D", true, false):
		skeleton = n
	if player == null or skeleton == null:
		return
	for full in player.get_animation_list():
		var short: String = full.get_slice("/", full.get_slice_count("/") - 1)
		if clips.has(short):
			names[short] = full
			player.get_animation(full).loop_mode = Animation.LOOP_LINEAR if clips[short].loop else Animation.LOOP_NONE
	player.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_PHYSICS
	touch = Touch.new()
	touch.life = self
	skeleton.add_child(touch)
	touch.setup(facts.bones, skeleton)
	for n in arms:
		_forge(arms[n])
	for n in facts.get("gear", []):
		_fetch(n, model)
	for w in facts.get("worn", []):      # aljava: sempre no corpo, presa no osso
		var path := "res://assets/gear/%s/%s.glb" % [folk, w.name]
		if ResourceLoader.exists(path):
			_holder(w.bone, w.at, load(path))
	_wear()
	Sway.attach(model, body, facts.get("sway", {}))      # por ultimo: capa, saia e cabelo seguem o corpo ja ajustado


# moto, bola, corda...: a coisa tem as mesmas animacoes da pessoa; as duas tocam juntas, no mesmo lugar
func _fetch(n: String, model: Node3D) -> void:
	var path := "res://assets/gear/%s/%s.glb" % [folk, n]
	if not ResourceLoader.exists(path):
		return
	var g: Node3D = load(path).instantiate()
	model.add_child(g)
	g.visible = false
	for p in g.find_children("*", "AnimationPlayer", true, false):
		p.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL
		var list := {}
		for full in p.get_animation_list():
			list[full.get_slice("/", full.get_slice_count("/") - 1)] = full
		gear[n] = {"node": g, "player": p, "names": list}


func _process(_delta: float) -> void:
	if not gear.is_empty():
		_haul()


func _haul() -> void:
	var on: String = player.current_animation if player else ""
	var short: String = on.get_slice("/", on.get_slice_count("/") - 1)
	for n in gear:
		var g: Dictionary = gear[n]
		g.node.visible = short != "" and clips.get(short, {}).get("gear", "") == n and g.names.has(short)
		if g.node.visible:
			if g.player.current_animation != g.names[short]:
				g.player.play(g.names[short])
			g.player.seek(player.current_animation_position, true)


static func _place(a: Array) -> Transform3D:
	return Transform3D(Basis(Quaternion(a[3], a[4], a[5], a[6]).normalized()), Vector3(a[0], a[1], a[2]))


func _holder(bone: String, at: Array, scene: PackedScene) -> Node3D:
	var b := BoneAttachment3D.new()
	b.bone_name = bone
	skeleton.add_child(b)
	var n: Node3D = scene.instantiate()
	b.add_child(n)
	# o osso pode vir com escala (Unreal, Mixamo): a arma fica no tamanho real
	var s := skeleton.get_bone_global_rest(skeleton.find_bone(bone)).basis.get_scale()
	n.transform = _place(at) * Transform3D(Basis.from_scale(Vector3.ONE / s), Vector3.ZERO)
	return n


func _forge(w: Dictionary) -> void:
	var path := "res://assets/weapons/%s.glb" % w.name
	if not ResourceLoader.exists(path):
		return
	var scene: PackedScene = load(path)
	var m := {"hand": _holder(w.bone, w.hand, scene)}
	if w.has("holster"):
		m["back"] = _holder(w.holster_bone, w.holster, scene)
	for n in m.hand.find_children("*", "MeshInstance3D", true, false):
		if n.find_blend_shape_by_name("draw") >= 0:
			m["mesh"] = n
	var shot := "res://assets/weapons/%s.glb" % w.get("ammo", "")
	if w.has("ammo") and ResourceLoader.exists(shot):
		m["ammo"] = load(shot).instantiate()
		m.hand.add_child(m.ammo)
	models[w.name] = m


func _wear() -> void:
	var reaching: bool = state == "act" and act == held.get("draw", "-") and t < float(clips[act].get("event", 0.0))      # a mao ainda nao chegou nela
	for n in models:
		var on: bool = not held.is_empty() and not reaching and (held.name == n or held.get("with", "") == n)
		models[n].hand.visible = on
		if models[n].has("back"):
			models[n].back.visible = not on
	if held.get("ammo", "") == "" or not models.has(held.get("name", "")):
		return
	var m: Dictionary = models[held.name]
	var draw := drawn()
	if m.has("mesh"):
		var mesh: MeshInstance3D = m.mesh
		mesh.set_blend_shape_value(mesh.find_blend_shape_by_name("draw"), draw)
	if m.has("ammo"):
		m.ammo.visible = shown_ammo
		m.ammo.transform = _place(held.nock_at[0]).interpolate_with(_place(held.nock_at[1]), draw)


func drawn() -> float:      # quanto a corda esta puxada
	var c: Dictionary = clips.get(act, {})
	if state in ["act", "aim"] and c.has("draw"):
		return _sample(c.draw, t / span)
	return 1.0 if held.get("kind", "") == "crossbow" and loaded else 0.0


# ---- medidas ----
static func _sample(a: Array, x: float) -> Variant:      # valor no ponto x (0 a 1) de uma lista de amostras
	var f := clampf(x, 0.0, 1.0) * (a.size() - 1)
	var i := mini(int(f), a.size() - 2)
	if a[i] is Array:
		var o := []
		for k in a[i].size():
			o.append(lerpf(a[i][k], a[i + 1][k], f - i))
		return o
	return lerpf(a[i], a[i + 1], f - i)


func _world(p: Array, k := 0) -> Vector3:
	return body.global_transform * Vector3(-p[k], p[k + 1], -p[k + 2])


func shape() -> PackedVector3Array:      # pes, quadril e cabeca agora: e isto que um golpe acerta
	if mounted:
		return mounted.body_shape()
	var tall := float(facts.who.tall)
	var at := [0.0, tall * 0.53, 0.0, 0.0, tall * 0.92, 0.02]
	if state != "free" and clips.has(act) and clips[act].has("body"):
		at = _sample(clips[act].body, t / span)
	elif crouched and clips.has("crouch") and clips.crouch.has("body"):
		at = clips.crouch.body[0]
	elif crouched:
		at = [0.0, tall * 0.33, -0.05, 0.0, tall * 0.66, 0.2]
	return PackedVector3Array([body.global_position + Vector3.UP * minf(0.15, at[1]), _world(at, 0), _world(at, 3)])


func reach() -> float:      # ate onde o proximo golpe chega, do centro do corpo
	var list: Array = held.attacks if not held.is_empty() and not held.attacks.is_empty() else style.light
	var far := 9.0
	for n in list:
		if clips.has(n) and clips[n].has("hit"):
			far = minf(far, float(clips[n].hit.reach))
	return far if far < 9.0 else 0.8


func ranged() -> bool:
	return held.get("kind", "") in ["bow", "crossbow", "gun"]


func busy() -> bool:
	return state in ["act", "stun", "down", "dead"]


func against(other: Node) -> bool:      # so quem luta, e nunca os do mesmo lado
	return side != "" and other.side != "" and side != other.side


func label(language: String) -> String:
	return String(held.get("pt" if language == "pt" else "name", "-")).capitalize()


func carried(items: Dictionary, about: Dictionary) -> void:      # a arma que ele pegou no jogo entra na mao; a que ele nao tem mais, sai
	for i in facts.get("carry", {}):
		var w: String = facts.carry[i]
		var has := int(items.get(i, 0)) > 0
		if has and not w in order and not w in spent:
			order.append(w)
			strength[w] = float(about.get(i, {}).get("damage", 25)) / 25.0
			if state == "free":
				equip(w)
		elif not has and w in order and not w in facts.get("own", []):
			order.erase(w)
			if held.get("name", "") == w:
				held = {}
				_wear()


func stand() -> void:      # de volta, inteiro
	state = "free"
	then = ""
	stamina = R.stamina.full
	crouched = false
	now = ""


func alive() -> bool:
	return state != "dead"


# ---- pedidos ----
func _start(clip: String, what: String, after := "", blend := 0.12) -> bool:
	if not clips.has(clip):
		return false
	state = what
	act = clip
	t = 0.0
	span = maxf(float(clips[clip].time), 0.05)
	gone = Vector3.ZERO
	then = after
	hit_already.clear()
	queued = ""
	_play(clip, blend, true)
	return true


func attack(heavy := false, at: Node3D = null) -> bool:
	if at:
		foe = at
	if state == "act" and clips[act].has("hit"):      # combo: guarda o pedido ate o golpe poder virar o proximo
		if t > float(clips[act].hit.at[0]) * R.hit.combo:
			queued = "heavy" if heavy else "light"
		return false
	if state == "aim" or not (state in ["free", "block"]):
		return false
	if ranged():
		return false
	var pick := ""
	if not body.is_on_floor() and air > 0.05 and held.is_empty() and clips.has(style.get("air", "")):
		pick = style.air
	else:
		pick = _choice(heavy, "")
	return _swing(pick)


func _choice(heavy: bool, from: String) -> String:
	var list: Array = []
	if held.is_empty() or held.attacks.is_empty():
		list = style.heavy if heavy else style.light
	else:
		list = held.attacks.slice(-1) if heavy or held.attacks.size() < 2 else held.attacks.slice(0, -1)
	if from == "":
		return list[0] if heavy or randf() < 0.7 else list.pick_random()
	var next: Array = clips[from].hit.next.filter(func(n): return clips.has(n))
	var both := next.filter(func(n): return n in list)
	if not both.is_empty():
		return both.pick_random()
	return next.pick_random() if not heavy and not next.is_empty() else (list[0] if heavy else "")


func _swing(clip: String) -> bool:
	if not clips.has(clip) or not clips[clip].has("hit"):
		return false
	var cost := float(clips[clip].hit.cost)
	if stamina < cost * R.stamina.attack_least:
		return false
	stamina = maxf(0.0, stamina - cost)
	rest = R.stamina.attack_rest
	crouched = false
	did.emit("attack")
	return _start(clip, "act")


func block(on: bool) -> void:
	if on and state == "free" and not ranged():
		var clip: String = held.get("block", style.block)
		if _start(clip, "block", "", 0.08):
			did.emit("block")
	elif not on and state == "block":
		state = "free"


func dodge(dir: Vector3, side := 0.0) -> bool:      # dir no mundo; parado, esquiva para tras. Correndo, rola. side: rola de lado, -1 esquerda, 1 direita, sem deixar de olhar para a frente
	if not (state in ["free", "block"]) or stamina < R.stamina.dodge_least or not body.is_on_floor():
		return false
	var clip := "dodge_back"
	var local := body.global_basis.inverse() * dir
	var fast: bool = Vector2(body.velocity.x, body.velocity.z).length() > R.dodge.roll_speed
	if side != 0.0 and dir.length() > 0.1 and clips.has("roll_left"):
		var ahead := Vector3.UP.cross(dir * side)
		body.rotation.y = atan2(-ahead.x, -ahead.z)
		clip = "roll_left" if side < 0.0 else "roll_right"
	elif dir.length() > 0.1 and (fast or local.z < -0.6 or not held.is_empty() and local.z < 0.0):
		body.rotation.y = atan2(-dir.x, -dir.z)
		clip = "roll"
	elif dir.length() > 0.1 and absf(local.x) > 0.5:
		clip = "dodge_left" if local.x < 0.0 else "dodge_right"
		if held.is_empty() and style.name == "capoeira":
			clip = style.dodge.pick_random()
	elif held.is_empty() and style.name == "capoeira":
		clip = style.dodge.pick_random()
	if not clips.has(clip):
		return false
	stamina -= R.stamina.roll if clip.begins_with("roll") else R.stamina.dodge
	rest = R.stamina.dodge_rest
	crouched = false
	did.emit("dodge")
	return _start(clip, "act", "", 0.07)


func crouch(on: bool) -> void:
	crouched = on and clips.has("crouch") and state == "free"


func equip(what: String) -> bool:      # "" = guardar
	if state != "free" or what == held.get("name", "") or (what != "" and not arms.has(what)):
		return false
	if not held.is_empty():
		var clip: String = held.get("sheathe", "")
		if not _start(clip, "act", "equip:" + what):
			held = {}
			_wear()
			return equip(what) if what != "" else true
		if what == "":
			did.emit("equip")
		return true
	held = arms[what]
	loaded = held.kind == "crossbow"
	if not _start(held.get("draw", ""), "act"):
		_wear()
	did.emit("equip")
	return true


func next_weapon() -> void:
	if order.is_empty():
		return
	var i := order.find(held.get("name", "")) + 1
	equip(order[i] if i < order.size() else "")


func aim(on: bool, at: Vector3) -> void:      # segurar para mirar; a corda ou o virote vem antes, se faltar
	goal = at
	aiming = on
	if not ranged():
		return
	if on and state == "free":
		if held.kind == "crossbow":
			_start(held.nock if not loaded else held.aim, "aim")
		elif held.kind == "gun":
			_start(held.nock if left() <= 0 else held.aim, "aim")
		elif not _start(held.nock, "aim"):
			_start(held.aim, "aim")
	elif not on and state == "aim" and act != held.nock:
		_start(held.get("cancel", ""), "act")
	elif not on and state == "aim" and held.kind == "bow":
		state = "free"


func left() -> int:      # tiros que restam
	return int(rounds.get(held.get("name", ""), int(held.get("rounds", 1))))


func reload() -> bool:      # recarrega antes de acabar
	if held.get("kind", "") != "gun" or not (state in ["free", "aim"]) or left() >= int(held.get("rounds", 1)):
		return false
	return _start(held.nock, "aim")


func ready_to_shoot() -> bool:
	if held.has("rate") and state == "act" and act == held.shoot and t >= float(held.rate) and left() > 0:      # automatica: o proximo tiro sai no meio do coice
		return true
	return state == "aim" and act == held.get("hold", "")


func shoot() -> bool:
	if not ready_to_shoot():
		return false
	did.emit("shoot")
	loaded = false
	if held.kind == "gun":
		rounds[held.name] = left() - 1
	return _start(held.shoot, "act", "", 0.03)


func throw() -> bool:      # arremessa a faca ou a lanca que esta na mao
	if state != "free" or not held.has("throw"):
		return false
	did.emit("shoot")
	return _start(held.throw, "act")


# ---- apanhar ----
# devolve o dano que passou. from: direcao do golpe, no mundo
func take(amount: float, from: Vector3, hit: Dictionary, who: Node) -> float:
	if state in ["dead", "down"]:
		return 0.0
	if state == "act" and clips[act].group in ["dodge", "floor"] and t > R.dodge.from and t < span * R.dodge.to:
		return 0.0      # no meio da esquiva
	last_hit = clock
	last_way = from
	last_by = hit.get("effect", "") if hit.get("effect", "") in ["car", "blast"] else "head" if hit.get("level", "") == "high" else "body"
	var facing: bool = (-body.global_basis.z).dot(-from) > R.hit.front
	var effect: String = "" if mounted else hit.get("effect", "")
	if state == "block" and facing:
		var keep := float(held.get("guard", R.block.guard))
		if hit.get("level", "") == "low":
			keep *= R.block.low
		if t < R.block.parry and who and who.has_method("parried"):      # aparou na hora certa
			did.emit("guard")
			who.parried()
			return 0.0
		did.emit("guard")
		stamina -= amount * R.stamina.block
		rest = R.stamina.block_rest
		body.pushed += from * float(hit.get("push", 1.0)) * R.block.push
		if effect == "break" or stamina <= 0.0:
			stamina = maxf(stamina, 0.0)
			_stun("guard_break", R.block.broken)
		return amount * (1.0 - keep)
	body.pushed += from * float(hit.get("push", 1.0))
	if effect in ["knockdown", "trip"] and clips.has("knockdown"):
		did.emit("down")
		if facing:
			body.rotation.y = atan2(from.x, from.z)
		_topple(from, facing, effect)
		return amount
	if effect == "slow":
		slow = R.slow.time
	if effect == "launch":
		body.velocity.y = R.launch
	var where: String = {"low": "hit_leg", "mid": "hit_body"}.get(hit.get("level", "high"), "hit_head")
	if not (state == "act" and clips[act].has("hit") and amount < R.hit.light and t < float(clips[act].hit.at[0])):      # golpe leve nao corta um golpe que ja vem
		_stun(where, float(hit.get("stun", 0.3)))
	return amount


# de que jeito cai: de costas se o golpe veio de frente, de cara se veio de tras, de lado se veio de lado ou levou os pes
func _topple(from: Vector3, facing: bool, effect: String) -> void:
	var l := body.global_basis.inverse() * from
	var clip := "knockdown"
	if facing and effect == "trip" or not facing and absf(l.x) > absf(l.z):
		clip = "fall_left" if (l.x < 0.0 if absf(l.x) > 0.1 else randf() < 0.5) else "fall_right"
	elif not facing:
		clip = "fall_front"
	_drop(clip if clips.has(clip) else "knockdown")


func _drop(clip: String) -> void:      # vai ao chao e depois levanta do jeito que caiu
	_start(clip, "down", {"fall_front": "get_up_front", "fall_left": "get_up_left", "fall_right": "get_up_right"}.get(clip, "get_up"), 0.06)


# chegou ao chao depois de cair: tropeca, rola para gastar a queda, ou cai de cara
func _landed(fell: float) -> void:
	if state != "free" or fell < R.fall.stumble or not clips.has("fall_roll"):
		return
	var going := Vector2(body.velocity.x, body.velocity.z).length() > 1.0
	crouched = false
	if fell >= R.fall.hard or (fell >= R.fall.roll and not going):
		did.emit("down")
		_drop("fall_front")
	elif fell >= R.fall.roll:
		_start("fall_roll", "act", "", 0.05)
	elif going:
		_start("stumble", "act", "", 0.08)


func parried() -> void:
	_stun("guard_break", R.block.parried)


func _stun(clip: String, time: float) -> void:      # quem joga, logo depois de um tranco, sente o golpe mas nao para: dois inimigos nao o prendem
	if side == "player" and state != "block" and clock < firm:
		return
	did.emit("stunned")
	if _start(clip if clips.has(clip) else "hit_head", "stun", "", 0.05):
		span = maxf(span, time)
		firm = clock + span + float(R.hit.firm)


func die() -> void:
	if state == "dead":
		return
	if state == "down":
		state = "dead"
		return
	_start(_death(), "dead", "", 0.08)


func _death() -> String:      # cada causa derruba de um jeito
	var l := body.global_basis.inverse() * last_way
	var list := ["die"]
	if last_way != Vector3.ZERO and clock - last_hit < 0.5:
		if last_by == "blast":
			list = ["explosion_front" if l.z < -0.2 else "explosion_back"]
		elif last_by == "car":
			list = ["hit_by_car_back" if l.z < -0.5 else "hit_by_car_front"]
		elif l.z < -0.5:      # veio de tras
			list = ["die_sword_back"]
		elif absf(l.x) > 0.8:
			list = ["die_side"]
		elif last_by == "head":
			list = ["die_head", "die_blow", "die_back"]
		else:
			list = ["die", "die_back", "die_sword_front"]
	list = list.filter(func(n): return clips.has(n))
	return "die" if list.is_empty() else list.pick_random()


# ---- cada passo da fisica ----
# dir, speed: o que quem manda pediu. Devolve [dir, speed, giro livre] que o corpo deve fazer
func tick(dir: Vector3, speed: float, delta: float) -> Array:
	clock += delta
	rest -= delta
	slow -= delta
	if rest <= 0.0:
		stamina = minf(R.stamina.full, stamina + R.stamina.back * delta)
	if body.is_on_floor():
		if air > 0.3:
			_landed(minf(top - body.global_position.y, 0.5 * R.move.gravity * air * air + 1.1))
		air = 0.0
		top = body.global_position.y
	else:
		air += delta
		top = maxf(top, body.global_position.y)
	var free_turn := true
	if state != "free":
		var before := t
		t += delta
		var c: Dictionary = clips[act]
		var turns: bool = c.loop and not (state == "act" and act == held.get("shoot", ""))      # a rajada acaba quando o dedo solta: cada volta e um tiro pedido
		if turns and t >= span:
			t = fmod(t, span)
			before = minf(before, t)
		if c.has("hit") and state == "act":
			_blade(before, minf(t, span), c.hit)
			if queued != "" and t >= float(c.hit.cancel):
				var next := _choice(queued == "heavy", act)
				queued = ""
				if next != "" and _swing(next):
					before = 0.0
		if c.has("event") and before < float(c.event) and t >= float(c.event):
			_event(c)
		if state == "act":
			free_turn = false
			if foe and is_instance_valid(foe) and c.has("hit") and t < float(c.hit.at[0]):      # vira para quem vai acertar
				var d := foe.global_position - body.global_position
				body.face(body.global_position + d.rotated(Vector3.UP, -_slant(c.hit)), delta * 2.5)
		if t >= span and not turns:
			_done()
	shown_ammo = _ammo()
	var out := dir
	var v := speed
	match state:
		"act", "stun", "down", "dead":
			out = _root(delta)
			v = 1.0
			free_turn = false
		"block":
			v = minf(speed, R.states.block.speed)
			free_turn = false
		"aim":
			v = minf(speed, R.states.aim.speed)
			free_turn = false
			body.face(goal, delta * 3.0)
	if crouched and state == "free":
		v = minf(v, float(clips.crouch_walk.speed) if clips.has("crouch_walk") else R.move.crouch)
	if slow > 0.0 and state == "free":
		v *= R.slow.speed
	_wear()
	return [out, v, free_turn]


func _slant(hit: Dictionary) -> float:      # um corte passa de lado: para onde ele alcanca mais longe e que tem de apontar para o alvo
	var far: Array = hit.b[0]
	for p in hit.b:
		if p[2] > far[2]:
			far = p
	return clampf(atan2(far[0], far[2]), -0.45, 0.45)


func _root(delta: float) -> Vector3:      # o deslocamento do proprio movimento, e um passo a mais para alcancar o alvo
	var c: Dictionary = clips[act]
	var v := Vector3.ZERO
	if c.has("travel"):
		var p: Array = _sample(c.travel, t / span)
		var to := Vector3(-p[0], 0, -p[1])
		v = body.global_basis * (to - gone) / maxf(delta, 0.001)
		gone = to
	if c.has("hit") and state == "act" and t < float(c.hit.at[1]) and foe and is_instance_valid(foe):
		var d := foe.global_position - body.global_position
		d.y = 0
		var ends := 0.0
		if c.has("travel"):
			var e: Array = _sample(c.travel, float(c.hit.at[1]) / span)
			ends = Vector2(e[0], e[1]).length() - gone.length()
		var gap := d.length() - float(c.hit.reach) * 0.85 - ends
		if gap > 0.0 and gap < 1.0:
			v += d.normalized() * minf(gap / maxf(float(c.hit.at[1]) - t, 0.05), R.hit.lunge)
	return v


func _done() -> void:
	var after := then
	then = ""
	if state == "dead":
		t = span
		return
	if state == "aim":
		if act == held.nock and held.kind == "gun":
			if aiming:
				_start(held.aim, "aim")
			else:
				state = "free"
		elif act == held.nock and held.kind == "bow":
			_start(held.aim, "aim", "", 0.05)
		elif act == held.nock:
			loaded = true
			_start(held.aim, "aim")
		elif act == held.aim:
			_start(held.hold, "aim", "", 0.05)
		return
	if held.get("kind", "") == "gun" and act == held.shoot and aiming:      # a arma de fogo continua apontada
		_start(held.nock if left() <= 0 else held.hold, "aim", "", 0.08)
		return
	if after.begins_with("get_up"):
		if not _start(after, "act", "", 0.15):
			state = "free"
		else:
			did.emit("up")
		return
	state = "free"
	if after.begins_with("equip:"):
		held = {}
		if after != "equip:":
			equip(after.substr(6))


func _event(c: Dictionary) -> void:
	if c.group == "equip" and then.begins_with("equip:"):      # a arma volta para o corpo
		var keep := held
		held = {}
		_wear()
		held = keep
	elif c.group in ["shoot", "throw"]:
		_shoot(c.group == "throw")
	elif c.group == "reload":
		loaded = true
		if held.has("rounds"):
			rounds[held.name] = int(held.rounds)


func _ammo() -> bool:
	if held.get("ammo", "") == "":
		return false
	if held.kind == "crossbow":
		return loaded and not (state == "aim" and act == held.nock and t < float(clips[act].get("event", 0.0)))
	var c: Dictionary = clips.get(act, {})
	return state in ["act", "aim"] and c.has("ammo") and t >= float(c.ammo[0]) and t <= float(c.ammo[1])


# ---- golpes ----
func _blade(t0: float, t1: float, hit: Dictionary) -> void:      # o caminho da mao, do pe ou da lamina entre dois passos
	var a := maxf(t0, float(hit.at[0]))
	var b := minf(t1, float(hit.at[1]))
	if b <= a:
		return
	var wide := float(hit.at[1]) - float(hit.at[0])
	for i in 4:
		var x := (lerpf(a, b, i / 3.0) - float(hit.at[0])) / wide
		var p := _world(_sample(hit.a, x))
		var q := _world(_sample(hit.b, x))
		for other in everyone:
			if other == self or other.body == null or other in hit_already or not other.alive() or not against(other):
				continue
			if other.body.global_position.distance_to(body.global_position) > R.hit.far:
				continue
			var s: PackedVector3Array = other.shape()
			var d := INF
			for k in 2:
				var near := Geometry3D.get_closest_points_between_segments(p, q, s[k], s[k + 1])
				d = minf(d, near[0].distance_to(near[1]) + (R.hit.head_thin if k == 1 and near[1].distance_to(s[2]) < R.hit.head_near else 0.0))      # a cabeca e mais fina que o tronco
			if d < R.hit.body + R.hit.edge:
				hit_already.append(other)
				var way: Vector3 = other.body.global_position - body.global_position
				way.y = 0
				var power := float(hit.damage) * scale_ * float(facts.who.power) * (float(held.damage) * float(strength.get(held.name, 1.0)) if hit.part == "weapon" else 1.0)
				_hurt(other, power, way.normalized(), hit)


func _hurt(other: Node, power: float, way: Vector3, hit: Dictionary) -> void:
	var passed: float = other.take(power, way, hit, self)
	if passed > 0.0:
		struck.emit(other.body, passed)
		other.body.wound(passed)


# ---- flecha, virote, faca e lanca ----
func muzzle() -> Vector3:
	if mounted:
		return body.global_transform * Vector3(-0.2, mounted.saddle + 0.62, -0.45)
	return body.global_transform * Vector3(-0.05, float(facts.who.tall) * (0.86 if ranged() else 0.95), -0.45)


func _shoot(thrown: bool) -> void:
	if not held.has("shot"):
		return
	var s := Shot.new()
	s.owner_life = self
	s.data = held.shot
	s.power = scale_ * float(strength.get(held.name, 1.0))
	var file: String = held.name if thrown else held.get("ammo", "")
	body.get_parent().add_child(s)
	var from := muzzle()
	if foe and is_instance_valid(foe) and goal == Vector3.ZERO:
		goal = foe.global_position + Vector3.UP * 1.1
	var to := goal if goal != Vector3.ZERO else from - body.global_basis.z * 20.0
	s.launch(from, Shot.lob(from, to, float(held.shot.speed), float(held.shot.gravity)), "res://assets/weapons/%s.glb" % file if skeleton and file != "" else "")
	for i in int(held.get("pellets", 1)) - 1 if not thrown else 0:      # chumbo: cada grao sai um pouco para um lado
		var p := Shot.new()
		p.owner_life = self
		p.data = held.shot
		p.power = s.power
		body.get_parent().add_child(p)
		var wide := from.distance_to(to) * 0.035
		p.launch(from, Shot.lob(from, to + Vector3(randf_range(-wide, wide), randf_range(-wide, wide), randf_range(-wide, wide)), float(held.shot.speed), float(held.shot.gravity)), "")
	if thrown:      # a arma foi embora
		var gone_name: String = held.name
		spent.append(gone_name)
		arms.erase(gone_name)
		order.erase(gone_name)
		if models.has(gone_name):
			for k in ["hand", "back"]:
				if models[gone_name].has(k):
					models[gone_name][k].visible = false
			models.erase(gone_name)
		held = {}


# ---- animacao ----
func _play(clip: String, blend := 0.15, again := false, speed := 1.0) -> void:
	now = clip if not again else clip
	if player == null or mounted or not names.has(clip):      # montado, quem toca a animacao e o cavalo
		return
	if again:
		player.stop(true)
	player.play(names[clip], blend, speed)


func show_pose() -> void:      # chamado depois de andar: escolhe o passo pela velocidade de verdade
	if state in ["act", "stun", "down", "dead"] or player == null:
		return
	var flat := Vector3(body.velocity.x, 0, body.velocity.z)
	var v := flat.length()
	var local := body.global_basis.inverse() * flat
	var want := ""
	if state == "block" or state == "aim":
		touch.lower = "" if v < 0.25 else ("walk" if absf(local.z) > absf(local.x) and local.z < 0.0 else "walk_back" if absf(local.z) > absf(local.x) else "walk_left" if local.x < 0.0 else "walk_right")
		return
	touch.lower = ""
	if air > 0.22 and clips.has("fall"):
		want = "fall" if body.velocity.y < 1.5 or now == "fall" else "jump"
	elif crouched:
		want = "crouch" if v < 0.2 else "crouch_walk"
	elif v < 0.2:
		want = held.get("ready", "") if not held.is_empty() else (style.stance if _fighting() else "idle")
	elif v < 2.6:
		if _fighting() and local.z > 0.3:
			want = "walk_back"
		elif _fighting() and absf(local.x) > absf(local.z) * 1.4:
			want = "walk_left" if local.x < 0.0 else "walk_right"
		else:
			want = held.get("walk", "walk") if not held.is_empty() else ("guard_walk" if _fighting() and clips.has("guard_walk") and v < 1.6 else "walk")
	else:
		want = held.get("run", "sprint" if v > 4.6 and clips.has("sprint") else "run")
	if not clips.has(want):
		want = "idle"
	var speed := 1.0
	if clips[want].has("speed"):      # o passo acompanha o chao: o pe nao patina
		speed = clampf(v / float(clips[want].speed), 0.5, 1.7)
	if want != now or player.current_animation != names.get(want, ""):
		var phase := 0.0
		var keep: bool = clips.get(now, {}).has("speed") and clips[want].has("speed") and player.current_animation_length > 0.0 and player.is_playing()
		if keep:      # de um passo para outro: o mesmo pe continua na frente
			phase = player.current_animation_position / player.current_animation_length
		_play(want, 0.22 if keep else 0.18)
		if keep:
			player.seek(phase * float(clips[want].time))
	player.speed_scale = 1.0
	player.speed_scale = speed


func _fighting() -> bool:
	return clock - last_hit < 5.0 and last_hit > 0.0 or (foe != null and is_instance_valid(foe) and foe.global_position.distance_to(body.global_position) < 5.0)


# ---- o inimigo que luta sozinho ----
# devolve [direcao, velocidade]. Chega na distancia da arma, cerca, bate em combo, defende o que ve vindo, recua sem folego e atira de longe
func fight(who: Node3D, gap: float, speed: float, delta: float, along: Vector3) -> Array:
	foe = who
	brain -= delta
	var other: Node = who.get("life")
	var to := who.global_position - body.global_position
	to.y = 0
	var ahead := to.normalized()
	if state == "block" and brain <= 0.0:
		block(false)
	if state != "free" and state != "aim":
		return [Vector3.ZERO, 0.0]
	if held.is_empty() and not order.is_empty() and gap < 25.0:
		equip(order[0])
		return [Vector3.ZERO, 0.0]
	if ranged():
		return _snipe(who, gap, speed, along, ahead)
	var far := maxf(reach() * 0.8 + 0.12, 0.7)      # dois corpos encostados ficam a 0,56: menos que isto nunca chega
	if held.has("throw") and held.has("shot") and gap > 4.0 and gap < 11.0 and brain <= 0.0:
		brain = 2.5
		if randf() < 0.25:
			goal = who.global_position + Vector3.UP * 1.1
			throw()
			return [Vector3.ZERO, 0.0]
	if gap > far + 1.6:
		return [along, speed]
	body.face(who.global_position, delta * 1.6)
	if other and other.state == "act" and other.clips[other.act].has("hit") and other.t < float(other.clips[other.act].hit.at[0]) and plan != other.act:      # ve o golpe vindo, uma vez por golpe
		plan = other.act
		var r := randf()
		if r < 0.3:
			brain = 0.55
			block(true)
			return [Vector3.ZERO, 0.0]
		if r < 0.45 and dodge([body.global_basis.x, -body.global_basis.x, body.global_basis.z].pick_random()):
			return [Vector3.ZERO, 0.0]
	elif other and other.state != "act":
		plan = ""
	if stamina < 25.0:
		return [-ahead, 1.2]
	if gap > far:
		return [ahead, minf(speed, 1.9)]
	if brain <= 0.0 and _crowd():      # um de cada vez: os outros cercam
		brain = 0.3
	if brain <= 0.0:
		brain = randf_range(0.7, 1.5)
		if attack(randf() < 0.25, who):
			tried = clock
			if randf() < 0.55:
				_again()
		return [Vector3.ZERO, 0.0]
	return [ahead.cross(Vector3.UP) * (1.0 if int(clock * 0.4) % 2 == 0 else -1.0), 0.8]


func _crowd() -> bool:
	for n in everyone:
		if n != self and n.side == side and ((n.state == "act" and n.clips[n.act].has("hit")) or n.clock - n.tried < float(R.hit.apart)):
			return true
	return false


func _again() -> void:      # o inimigo tambem emenda
	if state == "act" and clips[act].has("hit"):
		var at := float(clips[act].hit.at[0]) * 0.7
		get_tree().create_timer(at, false, true).timeout.connect(func(): if state == "act": attack(false))


func _snipe(who: Node3D, gap: float, speed: float, along: Vector3, ahead: Vector3) -> Array:
	var at := who.global_position + Vector3.UP * 1.05
	var seen := _sees(at)
	if not seen or gap > 26.0:
		aim(false, at)
		return [along, speed]
	var flight := gap / maxf(float(held.shot.speed), 1.0)
	goal = at + Vector3(who.velocity.x, 0, who.velocity.z) * flight * 0.7
	if gap < 3.0 and state == "free":
		return [-ahead, speed * 0.7]
	aim(true, goal)
	if ready_to_shoot():
		if brain <= 0.0 and brain > -0.2:
			brain = -1.0
		if brain <= 0.0 and t > 0.35:
			goal += Vector3(randf_range(-1, 1), randf_range(-0.4, 0.5), randf_range(-1, 1)) * gap * 0.022
			shoot()
			brain = randf_range(0.8, 1.8)
	return [Vector3.ZERO, 0.0]


func _sees(at: Vector3) -> bool:
	var q := PhysicsRayQueryParameters3D.create(muzzle(), at)
	q.exclude = everyone.filter(func(n): return is_instance_valid(n) and n.body).map(func(n): return n.body.get_rid())
	return body.get_world_3d().direct_space_state.intersect_ray(q).is_empty()
