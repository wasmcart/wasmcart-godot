/**************************************************************************/
/*  display_server_wasmcart.h                                             */
/**************************************************************************/
/*                    wasmcart platform for Godot Engine                   */
/**************************************************************************/

#ifndef DISPLAY_SERVER_WASMCART_H
#define DISPLAY_SERVER_WASMCART_H

#include "servers/display_server.h"

#include <stdint.h>

// wasmcart pad structure — must match wasmcart ABI exactly (v4, 20 bytes).
//
// EVERY ANALOG AXIS IS int16: sticks -32768..32767, triggers 0..32767. The
// triggers were uint8 through ABI v3, and `connected` sat at offset 12 rather
// than 16, so reading a v4 host's pad array with the old layout misreads both
// triggers AND lands every pad after the first on the wrong offset.
//
// The static assert is the point: the host writes this array by offset, so a
// comment claiming a size proves nothing while an assertion does.
#define WC_TRIGGER_MAX 32767

struct WCPad {
	uint32_t buttons;
	int16_t left_x;
	int16_t left_y;
	int16_t right_x;
	int16_t right_y;
	int16_t left_trigger; // 0..WC_TRIGGER_MAX, never negative
	int16_t right_trigger; // 0..WC_TRIGGER_MAX, never negative
	uint8_t connected;
	uint8_t _pad[3];
};

static_assert(sizeof(WCPad) == 20, "WCPad must be exactly 20 bytes (wasmcart ABI v4)");

// Shared with wasmcart_main.cpp
extern WCPad *wc_pads_ptr;
extern int wc_screen_w;
extern int wc_screen_h;

class DisplayServerWasmcart : public DisplayServer {
	WindowMode window_mode = WINDOW_MODE_WINDOWED;
	ObjectID window_attached_instance_id = {};

	Callable rect_changed_callback;
	Callable window_event_callback;
	Callable input_event_callback;
	Callable input_text_callback;
	Callable drop_files_callback;

	WCPad prev_pads[4] = {};

	NativeMenu *native_menu = nullptr;

	void process_joypads();

	static Vector<String> get_rendering_drivers_func();
	static DisplayServer *create_func(const String &p_rendering_driver, WindowMode p_window_mode, VSyncMode p_vsync_mode, uint32_t p_flags, const Vector2i *p_position, const Vector2i &p_resolution, int p_screen, Context p_context, int64_t p_parent_window, Error &r_error);

public:
	static DisplayServerWasmcart *get_singleton();
	static void register_wasmcart_driver();

	// DisplayServer interface
	virtual bool has_feature(Feature p_feature) const override;
	virtual String get_name() const override;

	// cursor
	virtual void cursor_set_shape(CursorShape p_shape) override {}
	virtual CursorShape cursor_get_shape() const override { return CURSOR_ARROW; }
	virtual void cursor_set_custom_image(const Ref<Resource> &p_cursor, CursorShape p_shape = CURSOR_ARROW, const Vector2 &p_hotspot = Vector2()) override {}

	// mouse
	virtual void mouse_set_mode(MouseMode p_mode) override {}
	virtual MouseMode mouse_get_mode() const override { return MOUSE_MODE_VISIBLE; }
	virtual Point2i mouse_get_position() const override { return Point2i(); }

	// touch
	virtual bool is_touchscreen_available() const override { return false; }

	// clipboard
	virtual void clipboard_set(const String &p_text) override {}
	virtual String clipboard_get() const override { return String(); }

	// screen
	virtual int get_screen_count() const override { return 1; }
	virtual int get_primary_screen() const override { return 0; }
	virtual Point2i screen_get_position(int p_screen = SCREEN_OF_MAIN_WINDOW) const override { return Point2i(); }
	virtual Size2i screen_get_size(int p_screen = SCREEN_OF_MAIN_WINDOW) const override;
	virtual Rect2i screen_get_usable_rect(int p_screen = SCREEN_OF_MAIN_WINDOW) const override;
	virtual int screen_get_dpi(int p_screen = SCREEN_OF_MAIN_WINDOW) const override { return 96; }
	virtual float screen_get_scale(int p_screen = SCREEN_OF_MAIN_WINDOW) const override { return 1.0f; }
	virtual float screen_get_refresh_rate(int p_screen = SCREEN_OF_MAIN_WINDOW) const override { return 60.0f; }
	virtual void screen_set_keep_on(bool p_enable) override {}

	// virtual keyboard
	virtual void virtual_keyboard_show(const String &p_existing_text, const Rect2 &p_screen_rect = Rect2(), VirtualKeyboardType p_type = KEYBOARD_TYPE_DEFAULT, int p_max_input_length = -1, int p_cursor_start = -1, int p_cursor_end = -1) override {}
	virtual void virtual_keyboard_hide() override {}

	// windows
	virtual Vector<DisplayServer::WindowID> get_window_list() const override;
	virtual WindowID get_window_at_screen_position(const Point2i &p_position) const override { return MAIN_WINDOW_ID; }

	virtual void window_attach_instance_id(ObjectID p_instance, WindowID p_window = MAIN_WINDOW_ID) override;
	virtual ObjectID window_get_attached_instance_id(WindowID p_window = MAIN_WINDOW_ID) const override;

	virtual void window_set_rect_changed_callback(const Callable &p_callable, WindowID p_window = MAIN_WINDOW_ID) override;
	virtual void window_set_window_event_callback(const Callable &p_callable, WindowID p_window = MAIN_WINDOW_ID) override;
	virtual void window_set_input_event_callback(const Callable &p_callable, WindowID p_window = MAIN_WINDOW_ID) override;
	virtual void window_set_input_text_callback(const Callable &p_callable, WindowID p_window = MAIN_WINDOW_ID) override;
	virtual void window_set_drop_files_callback(const Callable &p_callable, WindowID p_window = MAIN_WINDOW_ID) override;

	virtual void window_set_title(const String &p_title, WindowID p_window = MAIN_WINDOW_ID) override {}

	virtual int window_get_current_screen(WindowID p_window = MAIN_WINDOW_ID) const override { return 0; }
	virtual void window_set_current_screen(int p_screen, WindowID p_window = MAIN_WINDOW_ID) override {}

	virtual Point2i window_get_position(WindowID p_window = MAIN_WINDOW_ID) const override { return Point2i(); }
	virtual Point2i window_get_position_with_decorations(WindowID p_window = MAIN_WINDOW_ID) const override { return Point2i(); }
	virtual void window_set_position(const Point2i &p_position, WindowID p_window = MAIN_WINDOW_ID) override {}

	virtual void window_set_transient(WindowID p_window, WindowID p_parent) override {}

	virtual void window_set_max_size(const Size2i p_size, WindowID p_window = MAIN_WINDOW_ID) override {}
	virtual Size2i window_get_max_size(WindowID p_window = MAIN_WINDOW_ID) const override;

	virtual void window_set_min_size(const Size2i p_size, WindowID p_window = MAIN_WINDOW_ID) override {}
	virtual Size2i window_get_min_size(WindowID p_window = MAIN_WINDOW_ID) const override { return Size2i(); }

	virtual void window_set_size(const Size2i p_size, WindowID p_window = MAIN_WINDOW_ID) override;
	virtual Size2i window_get_size(WindowID p_window = MAIN_WINDOW_ID) const override;
	virtual Size2i window_get_size_with_decorations(WindowID p_window = MAIN_WINDOW_ID) const override;

	virtual void window_set_mode(WindowMode p_mode, WindowID p_window = MAIN_WINDOW_ID) override;
	virtual WindowMode window_get_mode(WindowID p_window = MAIN_WINDOW_ID) const override;

	virtual bool window_is_maximize_allowed(WindowID p_window = MAIN_WINDOW_ID) const override { return false; }

	virtual void window_set_flag(WindowFlags p_flag, bool p_enabled, WindowID p_window = MAIN_WINDOW_ID) override {}
	virtual bool window_get_flag(WindowFlags p_flag, WindowID p_window = MAIN_WINDOW_ID) const override { return false; }

	virtual void window_request_attention(WindowID p_window = MAIN_WINDOW_ID) override {}
	virtual void window_move_to_foreground(WindowID p_window = MAIN_WINDOW_ID) override {}
	virtual bool window_is_focused(WindowID p_window = MAIN_WINDOW_ID) const override { return true; }

	virtual bool window_can_draw(WindowID p_window = MAIN_WINDOW_ID) const override { return true; }
	virtual bool can_any_window_draw() const override { return true; }

	virtual void window_set_vsync_mode(VSyncMode p_vsync_mode, WindowID p_window = MAIN_WINDOW_ID) override {}
	virtual DisplayServer::VSyncMode window_get_vsync_mode(WindowID p_window) const override { return VSyncMode::VSYNC_ENABLED; }

	// events
	virtual void process_events() override;

	// icon
	virtual void set_icon(const Ref<Image> &p_icon) override {}

	// others
	virtual bool get_swap_cancel_ok() override { return false; }
	virtual void swap_buffers() override {} // No-op — host reads GL framebuffer after wc_render

	DisplayServerWasmcart(const String &p_rendering_driver, WindowMode p_window_mode, VSyncMode p_vsync_mode, uint32_t p_flags, const Point2i *p_position, const Size2i &p_resolution, int p_screen, Context p_context, int64_t p_parent_window, Error &r_error);
	~DisplayServerWasmcart();
};

#endif // DISPLAY_SERVER_WASMCART_H
