## Optional prompt for one digital InputMap action. Assign action before
## adding to the tree. Use is_pressed() for the same host binding shown here.
extends HBoxContainer

@export var action: StringName
@export var caption := ""
@export_range(0, 3) var player := 0
var _host: Object
var _id := -1
var _revision := -1
var _default := -1
var _face := Face.new()
var _label := Label.new()

class Face extends Control:
	var button := -1
	const POSITIONS := [Vector2.DOWN, Vector2.RIGHT, Vector2.LEFT, Vector2.UP]

	# Port of pen_of and draw_face in Cartwheel Engine src/ui/prompt.c
	# (MIT, Copyright (c) 2026 Luis Montes). Use the normal blended pen.
	func _draw() -> void:
		var side := minf(size.x, size.y)
		var center := size * 0.5
		var fill := get_theme_color("font_color", "Label")
		var stroke := maxf(side * 0.075, 1.25)
		var radius := side * 0.115
		draw_circle(center, side * 0.5, Color(0.03, 0.03, 0.06, 0.82 * fill.a), true, -1, true)
		for i in 4:
			var point: Vector2 = center + POSITIONS[i] * (side * 0.29)
			if i == button:
				draw_circle(point, radius + stroke * 0.5, fill, true, -1, true)
			else:
				draw_circle(point, radius, fill, false, stroke, true)

func _ready() -> void:
	_face.custom_minimum_size = Vector2(32, 32)
	add_child(_face)
	add_child(_label)
	if Engine.has_singleton("WasmCartInput"):
		_host = Engine.get_singleton("WasmCartInput")
	if InputMap.has_action(action):
		for event in InputMap.action_get_events(action):
			if event is InputEventJoypadButton and event.button_index in range(4) and event.device in [-1, player]:
				_default = event.button_index
				break
	if _host and _default >= 0:
		_id = _host.add_face_action(action, _default)
	set_process(_id >= 0)
	_process(0.0)

func _process(_delta: float) -> void:
	var revision: int = _host.revision() if _id >= 0 else 0
	if revision == _revision:
		return
	_revision = revision
	var origin: Dictionary = _host.origin(player, _id) if _id >= 0 else {}
	_show_origin(origin)

func _show_origin(origin: Dictionary) -> void:
	var button := _default
	var text := ""
	if origin.get("known", false):
		text = origin.label
		button = -1
		var family: int = origin.glyph >> 8
		var element: int = origin.glyph & 255
		if family in range(1, 5) and element < 4 and not text.is_empty():
			button = element
			text = ""
	visible = button >= 0 or not text.is_empty()
	_face.visible = button >= 0
	_face.button = button
	_face.queue_redraw()
	_label.text = (text + "  " if text else "") + (caption if caption else str(action))

func is_pressed() -> bool:
	if _id >= 0:
		return _host.pressed(player, _id)
	return Input.is_joy_button_pressed(player, _default) if _default >= 0 else false
