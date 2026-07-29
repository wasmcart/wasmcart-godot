/**************************************************************************/
/*  godot_js.h                                                            */
/**************************************************************************/
/*  wasmcart platform — stub replacements for all godot_js_* functions    */
/*  The web platform calls these to reach browser JS APIs.                */
/*  We provide no-op stubs since wasmcart has no JS runtime.              */
/**************************************************************************/

#ifndef GODOT_JS_H
#define GODOT_JS_H

#define WASM_EXPORT __attribute__((visibility("default")))

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Config
static inline void godot_js_config_locale_get(char *p_ptr, int p_ptr_max) {
	strncpy(p_ptr, "en", p_ptr_max);
}
static inline void godot_js_config_canvas_id_get(char *p_ptr, int p_ptr_max) {
	strncpy(p_ptr, "#canvas", p_ptr_max);
}

// OS
static inline void godot_js_os_finish_async(void (*p_callback)()) { if (p_callback) p_callback(); }
static inline void godot_js_os_request_quit_cb(void (*p_callback)()) { (void)p_callback; }
static inline int godot_js_os_fs_is_persistent() { return 0; }
static inline void godot_js_os_fs_sync(void (*p_callback)()) { if (p_callback) p_callback(); }
static inline int godot_js_os_execute(const char *p_json) { return 1; /* fail */ }
static inline void godot_js_os_shell_open(const char *p_uri) {}
static inline int godot_js_os_hw_concurrency_get() { return 1; }
static inline int godot_js_os_has_feature(const char *p_ftr) { return 0; }
static inline int godot_js_pwa_cb(void (*p_callback)()) { return 1; }
static inline int godot_js_pwa_update() { return 1; }

// Input
static inline void godot_js_input_mouse_button_cb(int (*p_callback)(int, int, double, double, int)) {}
static inline void godot_js_input_mouse_move_cb(void (*p_callback)(double, double, double, double, int)) {}
static inline void godot_js_input_mouse_wheel_cb(int (*p_callback)(double, double)) {}
static inline void godot_js_input_touch_cb(void (*p_callback)(int, int), uint32_t *r_ids, double *r_coords) {}
static inline void godot_js_input_key_cb(void (*p_callback)(int, int, int), char r_code[32], char r_key[32]) {}
static inline void godot_js_input_vibrate_handheld(int p_duration_ms) {}

static inline void godot_js_set_ime_active(int p_active) {}
static inline void godot_js_set_ime_position(int p_x, int p_y) {}
static inline void godot_js_set_ime_cb(void (*p_input)(int, const char *), void (*p_callback)(int, int, int), char r_code[32], char r_key[32]) {}
static inline int godot_js_is_ime_focused() { return 0; }

// Input gamepad — wasmcart handles gamepad via wc_pads, not JS gamepad API
static inline void godot_js_input_gamepad_cb(void (*p_on_change)(int, int, const char *, const char *)) {}
static inline int godot_js_input_gamepad_sample() { return 0; }
static inline int godot_js_input_gamepad_sample_count() { return 0; }
static inline int godot_js_input_gamepad_sample_get(int p_idx, float r_btns[16], int32_t *r_btns_num, float r_axes[10], int32_t *r_axes_num, int32_t *r_standard) { return -1; }
static inline void godot_js_input_paste_cb(void (*p_callback)(const char *)) {}
static inline void godot_js_input_drop_files_cb(void (*p_callback)(const char **, int)) {}

// TTS — not available
static inline int godot_js_tts_is_speaking() { return 0; }
static inline int godot_js_tts_is_paused() { return 0; }
static inline int godot_js_tts_get_voices(void (*p_callback)(int, const char **)) { return 0; }
static inline void godot_js_tts_speak(const char *p_text, const char *p_voice, int p_volume, float p_pitch, float p_rate, int p_utterance_id, void (*p_callback)(int, int, int)) {}
static inline void godot_js_tts_pause() {}
static inline void godot_js_tts_resume() {}
static inline void godot_js_tts_stop() {}

// Display
static inline int godot_js_display_screen_dpi_get() { return 96; }
static inline double godot_js_display_pixel_ratio_get() { return 1.0; }
static inline void godot_js_display_alert(const char *p_text) {}
static inline int godot_js_display_touchscreen_is_available() { return 0; }
static inline int godot_js_display_is_swap_ok_cancel() { return 0; }
static inline void godot_js_display_setup_canvas(int p_width, int p_height, int p_fullscreen, int p_hidpi) {}

static inline void godot_js_display_canvas_focus() {}
static inline int godot_js_display_canvas_is_focused() { return 1; }

static inline void godot_js_display_desired_size_set(int p_width, int p_height) {}
static inline int godot_js_display_size_update() { return 0; }
static inline void godot_js_display_window_size_get(int32_t *p_x, int32_t *p_y) { *p_x = 640; *p_y = 480; }
static inline void godot_js_display_screen_size_get(int32_t *p_x, int32_t *p_y) { *p_x = 640; *p_y = 480; }
static inline int godot_js_display_fullscreen_request() { return 0; }
static inline int godot_js_display_fullscreen_exit() { return 0; }
static inline void godot_js_display_window_title_set(const char *p_text) {}
static inline void godot_js_display_window_icon_set(const uint8_t *p_ptr, int p_len) {}
static inline int godot_js_display_has_webgl(int p_version) { return (p_version <= 2) ? 1 : 0; }

static inline int godot_js_display_clipboard_set(const char *p_text) { return 1; }
static inline int godot_js_display_clipboard_get(void (*p_callback)(const char *)) { return 1; }

static inline void godot_js_display_cursor_set_shape(const char *p_cursor) {}
static inline int godot_js_display_cursor_is_hidden() { return 0; }
static inline void godot_js_display_cursor_set_custom_shape(const char *p_shape, const uint8_t *p_ptr, int p_len, int p_hotspot_x, int p_hotspot_y) {}
static inline void godot_js_display_cursor_set_visible(int p_visible) {}
static inline void godot_js_display_cursor_lock_set(int p_lock) {}
static inline int godot_js_display_cursor_is_locked() { return 0; }

static inline void godot_js_display_fullscreen_cb(void (*p_callback)(int)) {}
static inline void godot_js_display_window_blur_cb(void (*p_callback)()) {}
static inline void godot_js_display_notification_cb(void (*p_callback)(int), int p_enter, int p_exit, int p_in, int p_out) {}

static inline int godot_js_display_vk_available() { return 0; }
static inline int godot_js_display_tts_available() { return 0; }
static inline void godot_js_display_vk_cb(void (*p_input)(const char *, int)) {}
static inline void godot_js_display_vk_show(const char *p_text, int p_type, int p_start, int p_end) {}
static inline void godot_js_display_vk_hide() {}

#ifdef __cplusplus
}
#endif

#endif // GODOT_JS_H
