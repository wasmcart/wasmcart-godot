/**************************************************************************/
/*  display_server_wasmcart.cpp                                           */
/**************************************************************************/
/*                    wasmcart platform for Godot Engine                   */
/**************************************************************************/

#include "display_server_wasmcart.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include <cstdio>

#ifdef GLES3_ENABLED
#include "drivers/gles3/rasterizer_gles3.h"
#endif

// wasmcart button bit positions (matching wasmcart ABI)
enum WCButton {
	WC_BTN_A = 0,
	WC_BTN_B = 1,
	WC_BTN_X = 2,
	WC_BTN_Y = 3,
	WC_BTN_L = 4,
	WC_BTN_R = 5,
	WC_BTN_SELECT = 6,
	WC_BTN_START = 7,
	WC_BTN_L3 = 8,
	WC_BTN_R3 = 9,
	WC_BTN_UP = 10,
	WC_BTN_DOWN = 11,
	WC_BTN_LEFT = 12,
	WC_BTN_RIGHT = 13,
	WC_BTN_HOME = 14,
	WC_BTN_MISC = 15,
};

// Map wasmcart buttons to Godot JoyButton
static const JoyButton wc_to_godot_button[] = {
	JoyButton::A,            // WC_BTN_A
	JoyButton::B,            // WC_BTN_B
	JoyButton::X,            // WC_BTN_X
	JoyButton::Y,            // WC_BTN_Y
	JoyButton::LEFT_SHOULDER,  // WC_BTN_L
	JoyButton::RIGHT_SHOULDER, // WC_BTN_R
	JoyButton::BACK,         // WC_BTN_SELECT
	JoyButton::START,        // WC_BTN_START
	JoyButton::LEFT_STICK,   // WC_BTN_L3
	JoyButton::RIGHT_STICK,  // WC_BTN_R3
	JoyButton::DPAD_UP,      // WC_BTN_UP
	JoyButton::DPAD_DOWN,    // WC_BTN_DOWN
	JoyButton::DPAD_LEFT,    // WC_BTN_LEFT
	JoyButton::DPAD_RIGHT,   // WC_BTN_RIGHT
	JoyButton::GUIDE,        // WC_BTN_HOME
	JoyButton::MISC1,        // WC_BTN_MISC
};

// Registration

Vector<String> DisplayServerWasmcart::get_rendering_drivers_func() {
	Vector<String> drivers;
#ifdef GLES3_ENABLED
	drivers.push_back("opengl3");
#endif
	return drivers;
}

DisplayServer *DisplayServerWasmcart::create_func(const String &p_rendering_driver, WindowMode p_window_mode, VSyncMode p_vsync_mode, uint32_t p_flags, const Vector2i *p_position, const Vector2i &p_resolution, int p_screen, Context p_context, int64_t p_parent_window, Error &r_error) {
	return memnew(DisplayServerWasmcart(p_rendering_driver, p_window_mode, p_vsync_mode, p_flags, p_position, p_resolution, p_screen, p_context, p_parent_window, r_error));
}

void DisplayServerWasmcart::register_wasmcart_driver() {
	register_create_function("wasmcart", create_func, get_rendering_drivers_func);
}

// Constructor / Destructor

DisplayServerWasmcart::DisplayServerWasmcart(const String &p_rendering_driver, WindowMode p_window_mode, VSyncMode p_vsync_mode, uint32_t p_flags, const Point2i *p_position, const Size2i &p_resolution, int p_screen, Context p_context, int64_t p_parent_window, Error &r_error) {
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

// Feature support

bool DisplayServerWasmcart::has_feature(Feature p_feature) const {
	switch (p_feature) {
		case FEATURE_SWAP_BUFFERS:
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

Vector<DisplayServer::WindowID> DisplayServerWasmcart::get_window_list() const {
	Vector<WindowID> list;
	list.push_back(MAIN_WINDOW_ID);
	return list;
}

void DisplayServerWasmcart::window_attach_instance_id(ObjectID p_instance, WindowID p_window) {
	window_attached_instance_id = p_instance;
}

ObjectID DisplayServerWasmcart::window_get_attached_instance_id(WindowID p_window) const {
	return window_attached_instance_id;
}

void DisplayServerWasmcart::window_set_rect_changed_callback(const Callable &p_callable, WindowID p_window) {
	rect_changed_callback = p_callable;
}

void DisplayServerWasmcart::window_set_window_event_callback(const Callable &p_callable, WindowID p_window) {
	window_event_callback = p_callable;
}

void DisplayServerWasmcart::window_set_input_event_callback(const Callable &p_callable, WindowID p_window) {
	input_event_callback = p_callable;
}

void DisplayServerWasmcart::window_set_input_text_callback(const Callable &p_callable, WindowID p_window) {
	input_text_callback = p_callable;
}

void DisplayServerWasmcart::window_set_drop_files_callback(const Callable &p_callable, WindowID p_window) {
	drop_files_callback = p_callable;
}

Size2i DisplayServerWasmcart::window_get_max_size(WindowID p_window) const {
	return Size2i(wc_screen_w, wc_screen_h);
}

void DisplayServerWasmcart::window_set_size(const Size2i p_size, WindowID p_window) {
	if (p_size.x > 0 && p_size.y > 0) {
		wc_screen_w = p_size.x;
		wc_screen_h = p_size.y;
	}
}

Size2i DisplayServerWasmcart::window_get_size(WindowID p_window) const {
	return Size2i(wc_screen_w, wc_screen_h);
}

Size2i DisplayServerWasmcart::window_get_size_with_decorations(WindowID p_window) const {
	return window_get_size(p_window);
}

void DisplayServerWasmcart::window_set_mode(WindowMode p_mode, WindowID p_window) {
	window_mode = p_mode;
}

DisplayServer::WindowMode DisplayServerWasmcart::window_get_mode(WindowID p_window) const {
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

		// Button changes
		uint16_t changed = pad.buttons ^ prev.buttons;
		for (int btn = 0; btn < 16; btn++) {
			if (changed & (1 << btn)) {
				input->joy_button(joy, wc_to_godot_button[btn], !!(pad.buttons & (1 << btn)));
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

		// Triggers — deadzone prevents noise/drift from triggering actions
		float lt = pad.left_trigger / 255.0f;
		float rt = pad.right_trigger / 255.0f;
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
