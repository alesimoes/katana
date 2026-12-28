extends Node2D
# Junta teclas, regras, camera, gravacao, rede e desenho. As regras moram em scripts/mech e nas tabelas de data/.
# Rede (rollback, UDP direto): godot --path . -- me=0 port=7000 peer=192.168.0.2:7001 seed=5   e o contrario na outra maquina.

const Loader := preload("res://scripts/game.gd")
const Core := preload("res://scripts/mech/core.gd")
const Control_ := preload("res://scripts/mech/control.gd")
const World := preload("res://scripts/mech/world.gd")
const Cam := preload("res://scripts/mech/camera.gd")
const Save := preload("res://scripts/mech/save.gd")
const Net := preload("res://scripts/mech/net.gd")
const KEYS := { KEY_LEFT: 1, KEY_A: 1, KEY_RIGHT: 2, KEY_D: 2, KEY_UP: 4, KEY_W: 4, KEY_DOWN: 8, KEY_S: 8, KEY_SPACE: 16, KEY_J: 32, KEY_X: 32, KEY_E: 64, KEY_ENTER: 64, KEY_SHIFT: 128, KEY_K: 128, KEY_I: 256, KEY_TAB: 256 }
const COLORS := { "collect": "ffd678", "key": "ff9de2", "door": "a86f3c", "hazard": "ff5d5d", "heal": "7dffa1", "boost": "7de3ff", "goal": "ffffff", "npc": "9fb4ff", "shop": "ffc46b", "chest": "c98f4a", "checkpoint": "5f7fbf", "enemy": "ff7a59" }

var game: Dictionary
var world: Dictionary
var cam: Dictionary = Cam.create()
var me := 0
var stage := -1
var net := {}
var udp: PacketPeerUDP


func _ready() -> void:
	game = Loader.load_game()
	world = World.create(game, randi(), 1, 0)
	var args := {}
	for a in OS.get_cmdline_user_args():
		if "=" in a:
			args[a.get_slice("=", 0)] = a.get_slice("=", 1)
	if args.has("peer"):
		me = int(args.get("me", "0"))
		udp = PacketPeerUDP.new()
		if udp.bind(int(args.get("port", "7000"))) != OK:
			push_error("cannot open the UDP port")
		udp.set_dest_address(args.peer.get_slice(":", 0), int(args.peer.get_slice(":", 1)))
		net = Net.create(game, int(args.get("seed", "1")), 2, me, 2, 10)
		world = net.w


func keys() -> int:
	var m := 0
	for k in KEYS:
		if Input.is_physical_key_pressed(k):
			m |= KEYS[k]
	return m


func _unhandled_key_input(event: InputEvent) -> void:
	if not event.pressed or event.is_echo() or not net.is_empty():
		return
	if event.physical_keycode == KEY_ENTER and (world.over or world.won):
		world = World.create(game, randi(), 1, 0)
	elif event.physical_keycode == KEY_F5:
		Save.write("slot1", world, game.def)
	elif event.physical_keycode == KEY_F9:
		var r := Save.read("slot1", game.def)
		if r.has("state"):
			world = r.state


func _physics_process(_delta: float) -> void:
	if net.is_empty():
		World.step(world, [keys()], game)
	else:
		while udp.get_available_packet_count() > 0:
			var msg: Variant = Core.whole(JSON.parse_string(udp.get_packet().get_string_from_utf8()))
			if msg is Dictionary:
				Net.receive(net, msg)
		var r := Net.advance(net, keys())
		udp.put_packet(JSON.stringify(r.send).to_utf8_buffer())
		world = net.w
	if "hit" in world.events or "crit" in world.events:
		Cam.hit(cam, 0.35)
	if world.stage != stage:
		stage = world.stage
		cam = Cam.create()
	var p: Dictionary = world.players[me]
	var lv: Dictionary = game.levels[world.stage]
	var tile: int = game.def.camera.tile
	var k := float(tile) / Core.CELL
	Cam.step(cam, Control_.cx(p) * k, Control_.cy(p) * k, p.face, get_viewport_rect().size, Vector2(lv.w, lv.h) * tile, game.def.camera)
	queue_redraw()


func box(b: Dictionary, color: Color, k: float) -> void:
	draw_rect(Rect2(b.x * k, b.y * k, b.w * k, b.h * k), color)


func _draw() -> void:
	var lv: Dictionary = game.levels[world.stage]
	var t: int = game.def.camera.tile
	var k := float(t) / Core.CELL
	draw_rect(Rect2(Vector2.ZERO, get_viewport_rect().size), Color("141827"))
	draw_set_transform(Vector2(-cam.x - cam.sx, -cam.y - cam.sy).round())
	for r in lv.h:
		for c in lv.w:
			if lv.rows[r][c] == "#":
				draw_rect(Rect2(c * t, r * t, t, t), Color("39435f"))
			elif lv.rows[r][c] == "-":
				draw_rect(Rect2(c * t, r * t, t, t / 4.0), Color("5b6a91"))
	for o in world.props:
		var d: Dictionary = game.def.things[o.id]
		if not o.on or d.role == "spawn":
			continue
		var color := Color(d.color if d.color != "" else COLORS[d.role])
		if d.role in ["door", "npc", "shop", "chest", "goal"]:
			draw_rect(Rect2(o.x * t + t * 0.15, o.y * t + t * 0.1, t * 0.7, t * 0.9), color)
		elif d.role == "hazard":
			draw_colored_polygon(PackedVector2Array([Vector2(o.x * t + 2, o.y * t + t), Vector2((o.x + 0.5) * t, (o.y + 0.3) * t), Vector2(o.x * t + t - 2, o.y * t + t)]), color)
		else:
			draw_circle(Vector2(o.x + 0.5, o.y + 0.5) * t, t * 0.24, color)
	if world.z != null:
		for i in world.z.goals:
			draw_rect(Rect2(i % int(lv.w) * t + 5, i / int(lv.w) * t + 5, t - 10, t - 10), Color("54607f"), false, 3)
		for i in world.z.boxes:
			draw_rect(Rect2(i % int(lv.w) * t + 3, i / int(lv.w) * t + 3, t - 6, t - 6), Color("7dffa1") if i in world.z.goals else Color("c9a06b"))
	for d in world.drops:
		box(d, Color("ffd678"), k)
	for e in world.foes:
		var own: String = game.def.things[e.id].color
		box(e, Color.WHITE if e.hurt > 0 else Color("ffe14d") if e.wind > 0 else Color(own if own != "" else COLORS.enemy), k)
	for i in world.players.size():
		var p: Dictionary = world.players[i]
		if p.hp > 0 and not (p.hurt > 0 and world.tick % 8 < 4):
			box(p, Color("ffe9b0") if i == me else Color("9fe0b0"), k)
			draw_circle(Vector2(Control_.cx(p) + p.fx * 8, Control_.cy(p) + p.fy * 8) * k, 3, Color("222222"))
	for s in world.shots:
		box(s, Color.WHITE, k)
	draw_set_transform(Vector2.ZERO)
	hud(world.players[me])


func write(x: float, y: float, text: String, color := Color("e8ecf8"), size := 13) -> void:
	draw_string(ThemeDB.fallback_font, Vector2(x, y), text, HORIZONTAL_ALIGNMENT_LEFT, 560, size, color)


func hud(p: Dictionary) -> void:
	draw_rect(Rect2(10, 10, 120.0 * p.hp / p.stats.hp, 8), Color("7dffa1"))
	write(140, 19, ("moves %d" % world.z.moves if world.z != null else "x%d  $%d  Lv %d" % [p.lives, p.money, p.level]) + "   %d/%d   %d" % [world.stage + 1, game.levels.size(), world.score])
	var y := 40
	for id in world.quests:
		if world.quests[id].is == "active":
			var parts := []
			for i in game.def.quests[id].goals.size():
				parts.append("%d/%d" % [world.quests[id].at[i], game.def.quests[id].goals[i].n])
			write(10, y, game.def.quests[id].name + "  " + "  ".join(parts))
			y += 16
	var m: Variant = World.menu(world, p, game)
	if m != null:
		draw_rect(Rect2(60, 210, 520, 180), Color("0b0d14ee"))
		write(76, 230, m.title, Color("ffd678"))
		write(76, 250, m.text)
		var first := maxi(0, mini(p.ui.at - 3, m.options.size() - 7))
		for i in range(first, mini(first + 7, m.options.size())):
			write(76, 274 + (i - first) * 16, ("> " if i == p.ui.at else "  ") + m.options[i].text, Color.WHITE if i == p.ui.at else Color("8d97b5"))
	if world.over or world.won:
		write(230, 170, "You won!" if world.won else "Game over", Color.WHITE, 24)
		write(230, 196, "Press Enter")
