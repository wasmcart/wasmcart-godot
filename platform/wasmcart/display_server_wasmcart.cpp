/**************************************************************************/
/*  display_server_wasmcart.cpp                                           */
/**************************************************************************/
/*                    wasmcart platform for Godot Engine                   */
/**************************************************************************/

#include "display_server_wasmcart.h"
#include "servers/display/native_menu.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include <cstdio>

#ifdef GLES3_ENABLED
#include "drivers/gles3/rasterizer_gles3.h"
#endif

// wasmcart button bit positions. These MUST match wasmcart.h, and the set
// below did not: it had SELECT and START transposed and placed L3/R3 at bits
// 8-9, which pushed the whole d-pad up by two. The result was that pressing
// START reported BACK, and D-pad up reported a left-stick click. Bits 0-13
// are fixed by ABI v1 and unchanged in v4; 14-20 are the v4 additions.
enum WCButton {
	WC_BTN_A = 0,
	WC_BTN_B = 1,
	WC_BTN_X = 2,
	WC_BTN_Y = 3,
	WC_BTN_L = 4,
	WC_BTN_R = 5,
	WC_BTN_START = 6,
	WC_BTN_SELECT = 7,
	WC_BTN_UP = 8,
	WC_BTN_DOWN = 9,
	WC_BTN_LEFT = 10,
	WC_BTN_RIGHT = 11,
	WC_BTN_L3 = 12,
	WC_BTN_R3 = 13,
	// ABI v4 additions, completing SDL2's controller button set.
	WC_BTN_GUIDE = 14,
	WC_BTN_MISC1 = 15,
	WC_BTN_PADDLE1 = 16,
	WC_BTN_PADDLE2 = 17,
	WC_BTN_PADDLE3 = 18,
	WC_BTN_PADDLE4 = 19,
	WC_BTN_TOUCHPAD = 20,
	WC_BTN_COUNT = 21, // bits 21-31 are reserved; never dispatch them
};

// Map wasmcart buttons to Godot JoyButton, indexed by bit position.
static const JoyButton wc_to_godot_button[WC_BTN_COUNT] = {
	JoyButton::A, // WC_BTN_A
	JoyButton::B, // WC_BTN_B
	JoyButton::X, // WC_BTN_X
	JoyButton::Y, // WC_BTN_Y
	JoyButton::LEFT_SHOULDER, // WC_BTN_L
	JoyButton::RIGHT_SHOULDER, // WC_BTN_R
	JoyButton::START, // WC_BTN_START
	JoyButton::BACK, // WC_BTN_SELECT
	JoyButton::DPAD_UP, // WC_BTN_UP
	JoyButton::DPAD_DOWN, // WC_BTN_DOWN
	JoyButton::DPAD_LEFT, // WC_BTN_LEFT
	JoyButton::DPAD_RIGHT, // WC_BTN_RIGHT
	JoyButton::LEFT_STICK, // WC_BTN_L3
	JoyButton::RIGHT_STICK, // WC_BTN_R3
	JoyButton::GUIDE, // WC_BTN_GUIDE
	JoyButton::MISC1, // WC_BTN_MISC1
	JoyButton::PADDLE1, // WC_BTN_PADDLE1
	JoyButton::PADDLE2, // WC_BTN_PADDLE2
	JoyButton::PADDLE3, // WC_BTN_PADDLE3
	JoyButton::PADDLE4, // WC_BTN_PADDLE4
	JoyButton::TOUCHPAD, // WC_BTN_TOUCHPAD
};

// Registration

Vector<String> DisplayServerWasmcart::get_rendering_drivers_func() {
	Vector<String> drivers;
#ifdef GLES3_ENABLED
	drivers.push_back("opengl3");
#endif
	return drivers;
}

DisplayServer *DisplayServerWasmcart::create_func(const String &p_rendering_driver, DisplayServerEnums::WindowMode p_window_mode, DisplayServerEnums::VSyncMode p_vsync_mode, uint32_t p_flags, const Vector2i *p_position, const Vector2i &p_resolution, int p_screen, DisplayServerEnums::Context p_context, int64_t p_parent_window, Error &r_error) {
	return memnew(DisplayServerWasmcart(p_rendering_driver, p_window_mode, p_vsync_mode, p_flags, p_position, p_resolution, p_screen, p_context, p_parent_window, r_error));
}

void DisplayServerWasmcart::register_wasmcart_driver() {
	register_create_function("wasmcart", create_func, get_rendering_drivers_func);
}

// Constructor / Destructor

DisplayServerWasmcart::DisplayServerWasmcart(const String &p_rendering_driver, DisplayServerEnums::WindowMode p_window_mode, DisplayServerEnums::VSyncMode p_vsync_mode, uint32_t p_flags, const Point2i *p_position, const Size2i &p_resolution, int p_screen, DisplayServerEnums::Context p_context, int64_t p_parent_window, Error &r_error) {
	r_error = OK;

	// Use the resolution Godot calculated from project.godot or --resolution flag
	if (p_resolution.x > 0 && p_resolution.y > 0) {
		wc_screen_w = p_resolution.x;
		wc_screen_h = p_resolution.y;
	}

	// Native menu required by some Godot code paths
	native_menu = memnew(NativeMenu);

#ifdef GLES3_ENABLED
	if (p_rendering_driver == "opengl3") {
		RasterizerGLES3::make_current(false);
	}
#endif

	// Initialize input
	Input::get_singleton()->set_event_dispatch_function(nullptr);

	memset(prev_pads, 0, sizeof(prev_pads));
}

DisplayServerWasmcart::~DisplayServerWasmcart() {
	if (native_menu) {
		memdelete(native_menu);
		native_menu = nullptr;
	}
}

DisplayServerWasmcart *DisplayServerWasmcart::get_singleton() {
	return static_cast<DisplayServerWasmcart *>(DisplayServer::get_singleton());
}

// DisplayServerEnums::Feature support

bool DisplayServerWasmcart::has_feature(DisplayServerEnums::Feature p_feature) const {
	switch (p_feature) {
		case DisplayServerEnums::FEATURE_SWAP_BUFFERS:
			return true;
		default:
			return false;
	}
}

String DisplayServerWasmcart::get_name() const {
	return "wasmcart";
}

// Screen

Size2i DisplayServerWasmcart::screen_get_size(int p_screen) const {
	return Size2i(wc_screen_w, wc_screen_h);
}

Rect2i DisplayServerWasmcart::screen_get_usable_rect(int p_screen) const {
	return Rect2i(Point2i(), screen_get_size(p_screen));
}

// Window

Vector<DisplayServerEnums::WindowID> DisplayServerWasmcart::get_window_list() const {
	Vector<DisplayServerEnums::WindowID> list;
	list.push_back(DisplayServerEnums::MAIN_WINDOW_ID);
	return list;
}

void DisplayServerWasmcart::window_attach_instance_id(ObjectID p_instance, DisplayServerEnums::WindowID p_window) {
	window_attached_instance_id = p_instance;
}

ObjectID DisplayServerWasmcart::window_get_attached_instance_id(DisplayServerEnums::WindowID p_window) const {
	return window_attached_instance_id;
}

void DisplayServerWasmcart::window_set_rect_changed_callback(const Callable &p_callable, DisplayServerEnums::WindowID p_window) {
	rect_changed_callback = p_callable;
}

void DisplayServerWasmcart::window_set_window_event_callback(const Callable &p_callable, DisplayServerEnums::WindowID p_window) {
	window_event_callback = p_callable;
}

void DisplayServerWasmcart::window_set_input_event_callback(const Callable &p_callable, DisplayServerEnums::WindowID p_window) {
	input_event_callback = p_callable;
}

void DisplayServerWasmcart::window_set_input_text_callback(const Callable &p_callable, DisplayServerEnums::WindowID p_window) {
	input_text_callback = p_callable;
}

void DisplayServerWasmcart::window_set_drop_files_callback(const Callable &p_callable, DisplayServerEnums::WindowID p_window) {
	drop_files_callback = p_callable;
}

Size2i DisplayServerWasmcart::window_get_max_size(DisplayServerEnums::WindowID p_window) const {
	return Size2i(wc_screen_w, wc_screen_h);
}

void DisplayServerWasmcart::window_set_size(const Size2i p_size, DisplayServerEnums::WindowID p_window) {
	if (p_size.x > 0 && p_size.y > 0) {
		wc_screen_w = p_size.x;
		wc_screen_h = p_size.y;
	}
}

Size2i DisplayServerWasmcart::window_get_size(DisplayServerEnums::WindowID p_window) const {
	return Size2i(wc_screen_w, wc_screen_h);
}

Size2i DisplayServerWasmcart::window_get_size_with_decorations(DisplayServerEnums::WindowID p_window) const {
	return window_get_size(p_window);
}

void DisplayServerWasmcart::window_set_mode(DisplayServerEnums::WindowMode p_mode, DisplayServerEnums::WindowID p_window) {
	window_mode = p_mode;
}

DisplayServerEnums::WindowMode DisplayServerWasmcart::window_get_mode(DisplayServerEnums::WindowID p_window) const {
	return window_mode;
}

// Input processing

void DisplayServerWasmcart::process_joypads() {
	if (!wc_pads_ptr) {
		return;
	}

	Input *input = Input::get_singleton();

	for (int joy = 0; joy < 4; joy++) {
		WCPad &pad = wc_pads_ptr[joy];
		WCPad &prev = prev_pads[joy];

		// Connection changes
		if (pad.connected != prev.connected) {
			input->joy_connection_changed(joy, pad.connected, "wasmcart pad", "");
		}
		if (!pad.connected) {
			prev = pad;
			continue;
		}

		// Button changes. `changed` must be 32-bit: buttons is a u32 in ABI v4
		// and a 16-bit local would truncate bits 16-20 (the paddles and the
		// touchpad click) to zero, so those presses would never dispatch.
		uint32_t changed = pad.buttons ^ prev.buttons;
		for (int btn = 0; btn < WC_BTN_COUNT; btn++) {
			if (changed & (1u << btn)) {
				input->joy_button(joy, wc_to_godot_button[btn], !!(pad.buttons & (1u << btn)));
			}
		}

		// Axes — apply deadzone since "wasmcart pad" has no controller DB mapping
		float lx = pad.left_x / 32767.0f;
		float ly = pad.left_y / 32767.0f;
		float rx = pad.right_x / 32767.0f;
		float ry = pad.right_y / 32767.0f;
		const float STICK_DEADZONE = 0.15f;
		if (lx > -STICK_DEADZONE && lx < STICK_DEADZONE) lx = 0.0f;
		if (ly > -STICK_DEADZONE && ly < STICK_DEADZONE) ly = 0.0f;
		if (rx > -STICK_DEADZONE && rx < STICK_DEADZONE) rx = 0.0f;
		if (ry > -STICK_DEADZONE && ry < STICK_DEADZONE) ry = 0.0f;
		input->joy_axis(joy, JoyAxis::LEFT_X, lx);
		input->joy_axis(joy, JoyAxis::LEFT_Y, ly);
		input->joy_axis(joy, JoyAxis::RIGHT_X, rx);
		input->joy_axis(joy, JoyAxis::RIGHT_Y, ry);

		// Triggers — deadzone prevents noise/drift from triggering actions.
		// ABI v4 triggers are int16 0..32767, not a 0..255 byte: dividing by
		// 255 here would saturate at the slightest press and report 128.0
		// instead of 1.0 at full travel.
		float lt = pad.left_trigger / (float)WC_TRIGGER_MAX;
		float rt = pad.right_trigger / (float)WC_TRIGGER_MAX;
		const float TRIGGER_DEADZONE = 0.2f;
		if (lt < TRIGGER_DEADZONE) lt = 0.0f;
		if (rt < TRIGGER_DEADZONE) rt = 0.0f;
		input->joy_axis(joy, JoyAxis::TRIGGER_LEFT, lt);
		input->joy_axis(joy, JoyAxis::TRIGGER_RIGHT, rt);

		prev = pad;
	}
}

void DisplayServerWasmcart::process_events() {
	process_joypads();
	Input::get_singleton()->flush_buffered_events();
}
