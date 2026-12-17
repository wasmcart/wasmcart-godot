// Optional access to the wasmcart host's digital actions. Raw Godot input
// stays independent, so a project that never registers actions is unchanged.
#ifndef WASMCART_INPUT_H
#define WASMCART_INPUT_H

#include "core/object/class_db.h"

extern "C" {
int wc_action_set_add(const char *, int);
int wc_action_add(int, int, int, const char *, int);
int wc_action_digital(int, int);
int wc_action_origin(int, int, char *, int);
int wc_action_glyph(int, int);
int wc_input_device(int);
uint32_t wc_input_revision();
}

class WasmCartInput : public Object {
	GDCLASS(WasmCartInput, Object);

	int action_set = -1;

protected:
	static void _bind_methods() {
		ClassDB::bind_method(D_METHOD("add_face_action", "action", "button"), &WasmCartInput::add_face_action);
		ClassDB::bind_method(D_METHOD("pressed", "player", "id"), &WasmCartInput::pressed);
		ClassDB::bind_method(D_METHOD("origin", "player", "id"), &WasmCartInput::origin);
		ClassDB::bind_method(D_METHOD("device", "player"), &WasmCartInput::device);
		ClassDB::bind_method(D_METHOD("revision"), &WasmCartInput::revision);
	}

public:
	int add_face_action(const String &p_action, int p_button) {
		// Godot and ABI v4 both number the four face positions S/E/W/N.
		if (p_button < 0 || p_button > 3) {
			return -1;
		}
		if (action_set < 0) {
			action_set = wc_action_set_add("Gameplay", 8);
		}
		const CharString name = p_action.utf8();
		return action_set < 0 ? -1 : wc_action_add(action_set, 0, p_button, name.get_data(), name.length());
	}

	bool pressed(int p_player, int p_id) const {
		return wc_action_digital(p_player, p_id) > 0;
	}

	Dictionary origin(int p_player, int p_id) const {
		char label[128] = {};
		const int length = wc_action_origin(p_player, p_id, label, sizeof(label));
		Dictionary result;
		result["known"] = length >= 0;
		result["label"] = length > 0 ? String::utf8(label) : String();
		result["glyph"] = wc_action_glyph(p_player, p_id);
		return result;
	}

	int device(int p_player) const { return wc_input_device(p_player); }
	uint32_t revision() const { return wc_input_revision(); }
};

#endif
