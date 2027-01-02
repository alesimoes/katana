extends CharacterBody3D
# O cavalo em que se monta: anda, trota, galopa e salta pelos andamentos do proprio modelo, e leva o cavaleiro preso a sela.
# As mesmas regras de horse.js (navegador). Cavalo e cavaleiro tem a mesma origem; tocar o mesmo andamento no mesmo instante os mantem juntos. Frente em -Z.

const RULES := preload("res://scripts/mover.gd").RULES
const Far := preload("res://scripts/far.gd")      # as copias leves, de longe
const OF := {"ready": "ride_bow_ready", "nock": "ride_bow_nock", "aim": "ride_bow_draw", "hold": "ride_bow_aim", "shoot": "ride_bow_release"}

var id := ""
var info := {}
var rider: Node3D
var gas := 0.0
var turn := 0.0
var brakes := 0.0
var horse := {}
var k := 1.0
var saddle := 1.58
var gaits := {}
var times := {}
var speed := 0.0
var steer := 0.0
var clip := "idle"
var t := 0.0
var once := ""
var jumping := false
var phase := ""             # "", walk (indo ate o lado do cavalo), on, off
var phase_t := 0.0
var phase_len := 0.0
var arc := {}
var arms := {}
var order: Array[String] = []
var wait := 3.0
var fast := false
var fall := 0.0
var model: Node3D
var anim: AnimationPlayer
var names := {}
var shape := CollisionShape3D.new()
var shown := ""
var shown_rider := ""
var linear_velocity: Vector3:
	get:
		return -global_basis.z * speed
	set(v):
		speed = -v.dot(global_basis.z)
var angular_velocity := Vector3.ZERO


static func v3(a: Array) -> Vector3:
	return Vector3(a[0], a[1], a[2])


func build(key: String, data: Dictionary, show_model: bool) -> void:
	id = key
	info = data
	name = key
	horse = data.horse
	k = float(horse.height) / 1.6
	saddle = float(horse.get("seat", [0, 1.58 * k, 0])[1])
	for g in horse.gaits:
		gaits[g[0]] = float(g[1])
	times = horse.clips
	motion_mode = CharacterBody3D.MOTION_MODE_FLOATING
	var box := BoxShape3D.new()      # do peito a garupa, acima do degrau: o chao e sentido pelos cascos
	box.size = Vector3(0.62, 0.9, 1.9) * k
	shape.shape = box
	shape.position = Vector3(0, 1.17 * k, -0.1 * k)
	add_child(shape)
	var path := "res://assets/%s.glb" % key
	if show_model and data.get("model", false) and ResourceLoader.exists(path):
		model = load(path).instantiate()
		model.rotation.y = PI
		add_child(model)
		Far.attach(model)
		for n in model.find_children("*", "AnimationPlayer", true, false):
			anim = n
		if anim:
			for full in anim.get_animation_list():
				var short: String = full.get_slice("/", full.get_slice_count("/") - 1)
				names[short] = full
			anim.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL
			_show("idle", 0.0)


func speed_ahead() -> float:
	return speed


func upright() -> void:
	pass


func lights(_on: bool) -> void:
	pass


func ridden() -> bool:
	return rider != null and phase == ""


func _life() -> Node:
	return rider.life if rider else null


func _name(n: String) -> String:
	var l := _life()
	return n + "@" + id if l and l.clips.has(n + "@" + id) else n


func _has(n: String) -> bool:
	var l := _life()
	return l != null and l.clips.has(_name(n))


# ---- montar e desmontar ---- da esquerda do cavalo, onde a animacao comeca
func local(p: Vector3) -> Vector3:
	return (p - global_position).rotated(Vector3.UP, -rotation.y)


func world(p: Vector3) -> Vector3:
	return global_position + p.rotated(Vector3.UP, rotation.y)


func spot() -> Vector3:
	var a: Array = horse.get("mount", {}).get("at", [0.8, 0, 0.12])
	return world(Vector3(-a[0], 0, -a[2]))


func mount(p: Node3D) -> void:
	rider = p
	p.car = self
	p.collision_layer = 0
	p.collision_mask = 0
	speed = 0.0
	phase = "walk"
	phase_t = 0.0
	p.velocity = Vector3.ZERO
	if p.life:
		p.life.block(false)
		p.life.stand()
		p.life.held = {}
		p.life._wear()
	var a := local(p.global_position)
	var b := local(spot())
	var by := wrapf(atan2(b.x, b.z) - atan2(a.x, a.z), -PI, PI)      # da a volta pelo lado mais curto, sem passar por dentro do cavalo
	arc = {"a0": atan2(a.x, a.z), "by": by, "r0": Vector2(a.x, a.z).length(), "r1": Vector2(b.x, b.z).length(), "wide": 1.35 * k}
	phase_len = maxf(0.15, (absf(by) * maxf(0.95 * k, 0.8) + absf(arc.r0 - arc.r1)) / 2.4)


func dismount() -> void:
	if phase != "" or rider == null:
		return
	disarm()
	speed = 0.0
	if not _has("dismount"):
		rider.main.let_down()
		return
	phase = "off"
	phase_t = 0.0


func _step_mount(delta: float) -> void:
	var p := rider
	phase_t += delta
	if phase == "walk":
		var u := clampf(phase_t / phase_len, 0, 1)
		var th: float = arc.a0 + arc.by * u
		var r := lerpf(arc.r0, arc.r1, u) + sin(PI * u) * maxf(0.0, arc.wide * absf(cos(th)) - 0.6)
		var was := p.global_position
		var q := world(Vector3(sin(th) * r, 0, cos(th) * r))
		var y := _floor(q, 1.0, 1.0)
		p.global_position = Vector3(q.x, global_position.y if is_nan(y) else y, q.z)
		p.velocity = (p.global_position - was) / delta
		p.velocity.y = 0
		if p.velocity.length() > 0.2:
			p.rotation.y = lerp_angle(p.rotation.y, rotation.y - PI / 2 if u > 0.75 else atan2(-p.velocity.x, -p.velocity.z), 1.0 - exp(-14.0 * delta))
		p._animate(Vector2(p.velocity.x, p.velocity.z).length())
		if u >= 1.0:
			p.velocity = Vector3.ZERO
			if _has("mount"):
				phase = "on"
				phase_t = 0.0
			else:
				_sit()
		return
	p.global_position = global_position
	p.rotation.y = rotation.y
	if phase_t >= float(p.life.clips[_name("mount" if phase == "on" else "dismount")].time):
		if phase == "on":
			_sit()
		else:
			p.main.let_down()


func _sit() -> void:
	phase = ""
	_arm()


func _arm() -> void:      # montado, a espada e o arco usam os movimentos feitos para a sela; as outras armas ficam guardadas
	var l := _life()
	if l == null:
		return
	l.mounted = self
	if not _has("ride_sword_right"):
		return
	arms = l.arms
	order = l.order.duplicate()
	var mine := {}
	for n in l.arms:
		var w: Dictionary = l.arms[n].duplicate()
		w.erase("block")
		w.erase("cancel")
		if w.kind == "bow":
			for x in OF:
				w[x] = _name(OF[x])
		elif int(w.get("hands", 1)) != 2 and not w.get("attacks", []).is_empty() and not w.has("shot") and not w.has("with"):
			w["ready"] = _name("ride_sword_ready")
			w["attacks"] = [_name("ride_sword_right")]
		else:
			continue
		mine[n] = w
	l.arms = mine
	l.order.assign(l.order.filter(func(x): return mine.has(x)))


func disarm() -> void:
	var l := _life()
	if l == null or l.mounted != self:
		return
	l.mounted = null
	if not arms.is_empty():
		l.arms = arms
		for n in l.order:
			if not n in order:
				order.append(n)
		l.order.assign(order)
		l.held = arms.get(l.held.get("name", ""), {})
	if l.state != "dead":
		l.state = "free"
		l.then = ""
	l.now = ""
	arms = {}
	if l.touch:
		l.touch.upper = ""


# ---- cada passo ----
func _physics_process(delta: float) -> void:
	if rider and phase != "":
		_gait(delta, 0.0)
		_step_mount(delta)
		_ground(delta)
		_draw(delta)
		return
	var jump := false
	if rider == null:
		gas = 0.0
		turn = 0.0
		fast = false
	elif not rider.driven:
		var mine: bool = rider.main.can_act()
		gas = Input.get_axis("back", "forward") if mine else 0.0
		turn = Input.get_axis("right", "left") if mine else 0.0
		fast = mine and Input.is_action_pressed("run")
		jump = mine and Input.is_action_just_pressed("jump")
		brakes = 0.0 if mine else 1.0
		if mine and Input.is_action_just_pressed("throw") and speed < 0.3 and _has("ride_rear"):
			play("rear")
	ride(delta, jump)
	if rider:
		rider.global_position = global_position
		rider.velocity = linear_velocity
		rider.rotation.y = rotation.y
		if rider.life:
			_fight(delta)
			rider.rotation.y = rotation.y
	_draw(delta)
	if global_position.y < -60.0 and rider:
		rider.main.car_home(self)


func play(what: String) -> void:
	once = what
	jumping = what == "jump"
	clip = what
	t = 0.0


func ride(delta: float, jump: bool) -> void:
	var H: Dictionary = RULES.horse
	var v := speed
	var want := 0.0
	if once != "" and not jumping:
		want = 0.0
	elif gas > 0.05 and brakes < 0.05:
		want = gaits.canter * gas if rider.driven else gaits.gallop if fast else gaits.trot * gas
	elif gas < -0.05:
		want = 0.0 if v > 0.3 else -0.95 * k
	elif absf(turn) > 0.1 and rider and brakes < 0.05:
		want = gaits.walk * 0.7
	if jumping:
		speed = lerpf(v, 5.6 * k, 1.0 - exp(-5.0 * delta))
	else:
		var rate := float(H.gain)
		if absf(want) < absf(v):
			rate = float(H.stop) * (1.5 if gas < 0.0 or brakes > 0.05 else 0.6)
		speed = move_toward(v, want, rate * delta)
		if jump and v > 2.2:
			play("jump")
	steer = move_toward(steer, turn, 4.0 * delta)
	rotation.y += steer * lerpf(float(H.turn), float(H.turn_fast), clampf(absf(v) / gaits.gallop, 0, 1)) * (0.2 if jumping else 1.0) * (signf(v) if v != 0.0 else 1.0) * clampf(absf(v), 0, 1) * delta
	shape.position.y = (1.17 + 0.75 * air()) * k      # no salto, o que for baixo passa por baixo
	var was := global_position
	velocity = -Basis(Vector3.UP, rotation.y).z * speed
	move_and_slide()
	global_position.y = was.y
	var went := Vector2(global_position.x - was.x, global_position.z - was.z).length() / maxf(delta, 0.0001)
	if get_slide_collision_count() > 0 and went < absf(speed):      # bate na parede: para, nao patina
		speed = signf(speed) * went
	_gait(delta, speed)
	_ground(delta)


func air() -> float:
	var x := t / float(times.get("jump", 1.6)) * 1.6
	return sin(PI * (x - 0.36) / 0.68) if jumping and x > 0.36 and x < 1.04 else 0.0


func _floor(p: Vector3, up: float, down: float) -> float:
	var q := PhysicsRayQueryParameters3D.create(Vector3(p.x, global_position.y + up, p.z), Vector3(p.x, global_position.y - down, p.z))
	q.exclude = [get_rid(), rider.get_rid()] if rider else [get_rid()]
	var hit := get_world_3d().direct_space_state.intersect_ray(q)
	return NAN if hit.is_empty() else hit.position.y


func _ground(delta: float) -> void:      # altura e inclinacao pelo chao sob cada casco
	var y := {}
	var sum := 0.0
	var n := 0
	for w in info.wheels:
		var h := _floor(world(v3(info.wheels[w])), 0.7, 0.9)
		y[w] = h
		if not is_nan(h):
			sum += h
			n += 1
	if n < 2:
		fall -= 18.0 * delta
		global_position.y += fall * delta
		return
	var mid := sum / n
	if global_position.y > mid + 0.35:
		fall -= 18.0 * delta
		global_position.y = maxf(mid, global_position.y + fall * delta)
		return
	fall = 0.0
	for w in y:
		if is_nan(y[w]):
			y[w] = mid
	var soft := 1.0 - exp(-14.0 * delta)
	global_position.y = lerpf(global_position.y, mid, soft)
	var tilt := atan2((y.wheel_lf + y.wheel_rf - y.wheel_lr - y.wheel_rr) / 2.0, 1.18 * k) * 0.8
	if model:
		model.rotation.x = lerp_angle(model.rotation.x, -tilt, soft)


func _gait(delta: float, v: float) -> void:      # que andamento o cavalo toca, no ritmo do chao: o casco nao patina
	if once != "":
		t += delta
		if t < float(times[once]):
			return
		once = ""
		jumping = false
	var list := ["idle", "walk", "trot", "canter", "gallop"]
	var up := [0.15, sqrt(gaits.walk * gaits.trot), sqrt(gaits.trot * gaits.canter), sqrt(gaits.canter * gaits.gallop)]
	var i := 0
	while i < 4 and v > up[i] * (0.9 if list.find(clip) > i else 1.08):
		i += 1
	var want: String = "back" if v < -0.05 else list[i]
	if want == "idle" and rider == null:      # sozinho, pasta e descansa
		wait -= delta
		if clip in ["rest", "graze"]:
			want = clip if wait > 0.0 else "idle"
		elif wait < 0.0:
			want = "graze" if randf() < 0.6 else "rest"
		if want != clip:
			wait = 4.0 + 8.0 * randf() if want == "idle" else 2.0 * float(times.get(want, 5.0))
	if want != clip:
		t = t / float(times.get(clip, 1.0)) * float(times.get(want, 1.0)) if gaits.has(clip) and gaits.has(want) else 0.0
		clip = want
	var own: float = 0.95 * k if want == "back" else gaits.get(want, 0.0)
	t = fmod(t + delta * (clampf(absf(v) / own, 0.55, 1.4) if own > 0.0 else 1.0), float(times.get(want, 1.0)))


# ---- o que se ve ----
func _show(what: String, blend: float) -> void:
	if anim and names.has(what):
		anim.play(names[what], blend)
	shown = what


func _draw(delta: float) -> void:
	if anim:
		if clip != shown:
			_show(clip, 0.25)
		anim.advance(delta)      # so para a mistura de um andamento no outro
		anim.seek(minf(t, anim.current_animation_length), true)
	var l := _life()
	if l == null or l.player == null or phase == "walk":
		return
	if model and rider.model:
		rider.model.rotation.x = model.rotation.x
	l.player.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL
	var base := "idle" if clip in ["rest", "graze", "kick", "die"] else clip
	var want := _name("ride_" + base if phase == "" else "mount" if phase == "on" else "dismount")
	if want != shown_rider and l.names.has(want):
		l.player.speed_scale = 1.0
		l.player.play(l.names[want], 0.25 if phase == "" else 0.2)
		shown_rider = want
	l.player.advance(delta)
	l.player.seek(minf(t if phase == "" else phase_t, l.player.current_animation_length), true)
	var over := ""
	var at := 0.0
	if phase == "":
		if l.state != "free" and l.clips.has(l.act):
			over = l.act
			at = minf(l.t, l.span)
		elif not l.held.is_empty() and l.clips.has(l.held.ready):
			over = l.held.ready
			at = fmod(l.clock, float(l.clips[l.held.ready].time))
	l.touch.upper = over
	l.touch.upper_at = at


func let_go() -> void:      # o cavaleiro volta a andar com as proprias pernas
	disarm()
	phase = ""
	shown_rider = ""
	var l := _life()
	if rider and rider.model:
		rider.model.rotation.x = 0.0
	if l and l.player:
		l.player.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_PHYSICS
		l.now = ""


# ---- lutar montado ---- as mesmas regras de quem esta a pe; so as armas da sela
func _fight(delta: float) -> void:
	var p := rider
	var l: Node = p.life
	if arms.is_empty():
		l.state = "free"
		return
	if p.main.can_act() and not p.driven:
		l.foe = p._ahead(7.0)
		if l.ranged():
			l.aim(Input.is_action_pressed("block") or Input.is_action_pressed("attack"), p.looks_at())
			if Input.is_action_pressed("attack"):
				l.shoot()
		elif Input.is_action_just_pressed("attack") or Input.is_action_just_pressed("heavy"):
			cut()
		if Input.is_action_just_pressed("weapon"):
			l.next_weapon()
	l.tick(Vector3.ZERO, 0.0, delta)
	if not l.held.is_empty() and not l.arms.has(l.held.name):
		l.held = {}


func cut() -> void:      # o corte sai para o lado em que o inimigo esta
	var l := _life()
	var f: Node3D = l.foe
	if l.held.is_empty() and not l.order.is_empty():
		l.equip(l.order[0])
		return
	if l.held.is_empty():
		return
	l.held["attacks"] = [_name("ride_sword_left" if f and local(f.global_position).x < 0.0 else "ride_sword_right")]
	l.foe = null
	l.attack(false)
	l.foe = f


func body_shape() -> PackedVector3Array:
	return PackedVector3Array([world(Vector3(0, 0.95 * k, 0)), world(Vector3(0, saddle + 0.1, 0)), world(Vector3(0, saddle + 0.8, -0.08))])
