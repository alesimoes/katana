extends CanvasLayer
# Tudo o que aparece sobre a imagem: objetivo, marca, falas, escolhas, avisos, vida, cartao de capitulo e menu.

signal picked(index: int)
signal menu(what: String)

const Words := preload("res://scripts/words.gd")
const Chart := preload("res://scripts/chart.gd")

var root := Control.new()
var goal := Label.new()
var clock := Label.new()
var hint := Label.new()
var note := Label.new()
var money := Label.new()
var life := ProgressBar.new()
var mark := Label.new()
var talk := PanelContainer.new()
var who := Label.new()
var line := Label.new()
var options := VBoxContainer.new()
var source := Label.new()
var credits := ""
var card := ColorRect.new()
var card_title := Label.new()
var card_text := Label.new()
var sheet := ColorRect.new()
var sheet_box := VBoxContainer.new()
var tip := PanelContainer.new()      # como usar a arma, na primeira vez
var tip_text := Label.new()
var tip_left := 0.0
var card_tween: Tween
var note_tween: Tween
var small := Chart.new()      # o mapa do canto
var large := Chart.new()      # o mapa inteiro, com M


func _label(l: Label, size: int, color := Color.WHITE) -> Label:
	l.add_theme_font_size_override("font_size", size)
	l.add_theme_color_override("font_color", color)
	l.add_theme_color_override("font_outline_color", Color(0, 0, 0, 0.75))
	l.add_theme_constant_override("outline_size", 6)
	l.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return l


func _place(c: Control, preset: int, box: Rect2) -> void:
	root.add_child(c)
	c.set_anchors_preset(preset)
	c.offset_left = box.position.x
	c.offset_top = box.position.y
	c.offset_right = box.position.x + box.size.x
	c.offset_bottom = box.position.y + box.size.y


func _ready() -> void:
	add_child(root)
	root.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_place(_label(goal, 24), Control.PRESET_TOP_LEFT, Rect2(32, 28, 760, 70))
	goal.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_place(_label(clock, 30, Color(1, 0.85, 0.5)), Control.PRESET_CENTER_TOP, Rect2(-100, 26, 200, 40))
	clock.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_place(_label(money, 24, Color(0.75, 0.95, 0.75)), Control.PRESET_TOP_RIGHT, Rect2(-280, 28, 250, 34))
	money.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	life.show_percentage = false
	for k in ["fill", "background"]:
		var bar := StyleBoxFlat.new()
		bar.bg_color = Color(0.86, 0.3, 0.24) if k == "fill" else Color(0, 0, 0, 0.55)
		life.add_theme_stylebox_override(k, bar)
	_place(_label(source, 13, Color(1, 1, 1, 0.7)), Control.PRESET_BOTTOM_RIGHT, Rect2(-330, -28, 320, 22))
	source.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	_place(small, Control.PRESET_BOTTOM_LEFT, Rect2(32, -300, 236, 236))
	_place(life, Control.PRESET_BOTTOM_LEFT, Rect2(32, -44, 236, 12))
	_place(_label(hint, 24), Control.PRESET_CENTER_BOTTOM, Rect2(-400, -110, 800, 36))
	hint.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_place(_label(note, 30), Control.PRESET_CENTER_TOP, Rect2(-600, 130, 1200, 90))
	note.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	root.add_child(_label(mark, 20, Color(1, 0.86, 0.45)))
	mark.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	mark.size = Vector2(160, 52)
	var skin := StyleBoxFlat.new()
	skin.bg_color = Color(0.04, 0.05, 0.07, 0.86)
	skin.set_corner_radius_all(6)
	skin.set_content_margin_all(22)
	talk.add_theme_stylebox_override("panel", skin)
	_place(talk, Control.PRESET_CENTER_BOTTOM, Rect2(-520, -270, 1040, 190))
	talk.grow_vertical = Control.GROW_DIRECTION_BEGIN
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 10)
	talk.add_child(box)
	box.add_child(_label(who, 20, Color(1, 0.86, 0.45)))
	box.add_child(_label(line, 26))
	line.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	box.add_child(options)
	talk.visible = false
	tip.add_theme_stylebox_override("panel", skin)
	tip.add_child(_label(tip_text, 22))
	tip_text.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_place(tip, Control.PRESET_CENTER_BOTTOM, Rect2(-430, -290, 860, 130))
	tip.visible = false
	_place(large, Control.PRESET_CENTER, Rect2(-390, -390, 780, 780))
	large.whole = true
	large.visible = false
	_cover(card, Color(0, 0, 0, 1), [_label(card_title, 58), _label(card_text, 26, Color(0.8, 0.8, 0.8))])
	card.mouse_filter = Control.MOUSE_FILTER_IGNORE
	card.visible = false
	root.add_child(sheet)
	sheet.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	sheet.color = Color(0.02, 0.025, 0.035, 0.82)
	sheet_box.add_theme_constant_override("separation", 14)
	sheet.add_child(sheet_box)
	sheet_box.set_anchors_and_offsets_preset(Control.PRESET_CENTER)
	sheet_box.grow_horizontal = Control.GROW_DIRECTION_BOTH
	sheet_box.grow_vertical = Control.GROW_DIRECTION_BOTH
	sheet.visible = false


func _cover(back: ColorRect, color: Color, labels: Array) -> void:
	root.add_child(back)
	back.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	back.color = color
	var box := VBoxContainer.new()
	back.add_child(box)
	box.set_anchors_and_offsets_preset(Control.PRESET_CENTER)
	box.grow_horizontal = Control.GROW_DIRECTION_BOTH
	box.grow_vertical = Control.GROW_DIRECTION_BOTH
	box.mouse_filter = Control.MOUSE_FILTER_IGNORE
	for l in labels:
		l.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		box.add_child(l)


func open_menu(title: String, about: String, entries: Array) -> void:
	for c in sheet_box.get_children():
		c.queue_free()
	var head := _label(Label.new(), 64)
	head.text = title
	head.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	sheet_box.add_child(head)
	if about != "":
		var text := _label(Label.new(), 22, Color(0.8, 0.8, 0.8))
		text.text = about
		text.custom_minimum_size.x = 760
		text.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		text.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		sheet_box.add_child(text)
	var first := true
	for e in entries:
		var b := Button.new()
		b.text = Words.say(e)
		b.add_theme_font_size_override("font_size", 26)
		b.pressed.connect(func(): menu.emit(e))
		sheet_box.add_child(b)
		if first:
			b.grab_focus.call_deferred()
		first = false
	var about_keys := _label(Label.new(), 24, Color(1, 0.86, 0.45))
	about_keys.text = Words.say("commands")
	about_keys.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	sheet_box.add_child(about_keys)
	var keys := GridContainer.new()      # duas colunas de tecla e acao
	keys.columns = 4
	keys.add_theme_constant_override("h_separation", 16)
	keys.add_theme_constant_override("v_separation", 5)
	keys.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
	var rows := Words.say("keys").split("\n")
	var half := ceili(rows.size() / 2.0)
	for i in half * 2:
		var at := i / 2 + (i % 2) * half
		var pair := rows[at].split("|") if at < rows.size() else PackedStringArray(["", ""])
		for k in 2:
			var cell := _label(Label.new(), 18, Color.WHITE if k == 0 else Color(0.72, 0.72, 0.72))
			cell.text = pair[k]
			cell.custom_minimum_size.x = 210 if k == 0 else 330
			cell.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT if k == 0 else HORIZONTAL_ALIGNMENT_LEFT
			keys.add_child(cell)
	sheet_box.add_child(keys)
	if credits != "":
		var roll := ScrollContainer.new()
		roll.custom_minimum_size = Vector2(760, 130)
		var small := _label(Label.new(), 13, Color(0.65, 0.65, 0.65))
		small.text = credits
		small.custom_minimum_size.x = 740
		small.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		roll.add_child(small)
		sheet_box.add_child(roll)
	sheet.visible = true
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE


func close_menu() -> void:
	sheet.visible = false
	if not talk.visible or options.get_child_count() == 0:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func show_line(name_: String, text: String) -> void:
	who.text = name_
	who.visible = name_ != ""
	line.text = text
	talk.visible = true


func show_options(ask: String, list: Array) -> void:
	show_line("", ask)
	for i in list.size():
		var b := Button.new()
		b.text = "%d. %s" % [i + 1, list[i].text]
		b.add_theme_font_size_override("font_size", 24)
		b.alignment = HORIZONTAL_ALIGNMENT_LEFT
		b.pressed.connect(func(): picked.emit(i))
		options.add_child(b)
		if i == 0:
			b.grab_focus.call_deferred()
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE


func close_talk() -> void:
	talk.visible = false
	var had := options.get_child_count() > 0
	for c in options.get_children():
		options.remove_child(c)
		c.queue_free()
	if had:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func show_note(text: String, seconds := 4.0) -> void:
	note.text = text
	note.modulate.a = 1
	if note_tween:
		note_tween.kill()
	note_tween = create_tween()
	note_tween.tween_interval(seconds)
	note_tween.tween_property(note, "modulate:a", 0.0, 0.8)


func show_tip(text: String, seconds := 16.0) -> void:
	tip_text.text = text
	tip_left = seconds


func hide_tip() -> void:
	tip_left = 0.0


func _process(delta: float) -> void:      # nao tapa uma fala, o menu nem o mapa, e o tempo dela so corre a vista
	tip.visible = tip_left > 0.0 and not (talk.visible or sheet.visible or large.visible or card.visible)
	if tip.visible:
		tip_left -= delta


func show_card(title: String, text: String) -> void:
	card_title.text = title
	card_text.text = text
	card.visible = true
	card.modulate.a = 1
	if card_tween:
		card_tween.kill()
	card_tween = create_tween()
	card_tween.tween_interval(2.6)
	card_tween.tween_property(card, "modulate:a", 0.0, 1.2)
	card_tween.tween_callback(func(): card.visible = false)


func point(eye: Camera3D, at: Vector3, on: bool) -> void:      # a marca do objetivo, presa a borda quando ele esta fora da imagem
	mark.visible = on
	if not on:
		return
	var view := root.size
	var p := eye.unproject_position(at)
	if eye.is_position_behind(at):
		p = Vector2(view.x - p.x, view.y - 70)
	p = p.clamp(Vector2(90, 110), view - Vector2(90, 150))
	mark.position = p - Vector2(80, 52)
	mark.text = "%s\n▼" % Words.say("metres", int(eye.global_position.distance_to(at)))
