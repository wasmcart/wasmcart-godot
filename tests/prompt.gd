extends SceneTree

class TestHost extends RefCounted:
	var generation := 1
	var reads := 0

	func revision() -> int:
		return generation

	func origin(player: int, id: int) -> Dictionary:
		assert(player == 0 and id == 7)
		reads += 1
		return {"known": true, "label": "B", "glyph": (3 << 8) | (generation - 1)}

	func pressed(player: int, id: int) -> bool:
		return player == 0 and id == 7 and generation == 2

func _initialize() -> void:
	var prompt := preload("../addons/wasmcart/prompt.gd").new()
	var event := InputEventJoypadButton.new()
	event.device = -1
	event.button_index = JOY_BUTTON_Y
	InputMap.add_action("test")
	InputMap.action_add_event("test", event)
	prompt.action = "test"
	root.add_child.call_deferred(prompt)
	await process_frame
	assert(prompt.visible and prompt._face.button == 3)
	for family in range(1, 5):
		for element in 4:
			prompt._show_origin({"known": true, "label": "B", "glyph": family << 8 | element})
			assert(prompt.visible and prompt._face.button == element and prompt._label.text == "test")
	prompt._show_origin({"known": true, "label": "Space", "glyph": 5 << 8})
	assert(not prompt._face.visible and prompt._label.text == "Space  test")
	prompt._show_origin({"known": true, "label": "", "glyph": 0})
	assert(not prompt.visible)
	prompt._show_origin({"known": false})
	assert(prompt.visible and prompt._face.button == 3)
	var host := TestHost.new()
	prompt._host = host
	prompt._id = 7
	prompt._process(0)
	prompt._process(0)
	assert(host.reads == 1 and prompt._face.button == 0 and not prompt.is_pressed())
	host.generation = 2
	prompt._process(0)
	assert(host.reads == 2 and prompt._face.button == 1 and prompt.is_pressed())
	print("Prompt tests passed")
	quit()
