/**************************************************************************/
/*  wasmcart_main.cpp                                                     */
/**************************************************************************/
/*                    wasmcart platform for Godot Engine                   */
/*  Entry point: exports wc_get_info, wc_init, wc_render for the ABI     */
/**************************************************************************/

#include "os_wasmcart.h"
#include "display_server_wasmcart.h"
#include "wasmcart_input.h"

#include "core/config/engine.h"
#include "core/io/resource_loader.h"
#include "main/main.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ===== wasmcart ABI structures =====

#define WC_ABI_VERSION 4
#define WC_FLAG_AUDIO_F32 (1 << 0)

// ABI v4 pad, 20 bytes. This declaration and WCPad in
// display_server_wasmcart.h describe the SAME memory: wc_pads_ptr below
// reinterpret-casts this array to WCPad*, so the two layouts must change
// together or the display server reads the host's bytes at wrong offsets.
// Both carry a size assertion so a divergence fails the build instead of
// producing a pad array that silently drifts after element 0.
typedef struct {
	uint32_t buttons;
	int16_t left_x;
	int16_t left_y;
	int16_t right_x;
	int16_t right_y;
	int16_t left_trigger; // 0..32767, never negative
	int16_t right_trigger; // 0..32767, never negative
	uint8_t connected;
	uint8_t _pad[3];
} wc_pad_t;

static_assert(sizeof(wc_pad_t) == 20, "wc_pad_t must be exactly 20 bytes (ABI v4)");
static_assert(sizeof(wc_pad_t) == sizeof(WCPad), "wc_pad_t and WCPad must stay the same size");

typedef struct {
	double time_ms;
	double delta_ms;
	uint32_t frame;
} wc_time_t;

typedef struct {
	uint32_t preferred_width;
	uint32_t preferred_height;
	uint32_t _reserved0;
	uint32_t audio_sample_rate;
	uint32_t flags;
} wc_host_info_t;

typedef struct {
	uint32_t version;
	uint32_t width;
	uint32_t height;
	uint32_t fb_ptr;
	uint32_t audio_ptr;
	uint32_t audio_cap;
	uint32_t audio_write_ptr;
	uint32_t input_ptr;
	uint32_t save_ptr;
	uint32_t save_size;
	uint32_t time_ptr;
	uint32_t host_info_ptr;
	uint32_t flags;
	// ABI v3 tail. The host reads these by offset, so they have to be present
	// and in this order even when the values are zero.
	uint32_t audio_sample_rate; // 0 = host decides (typically 48000)
	uint32_t pointer_ptr; // -> wc_pointer_t[10], 0 = unused
	uint32_t keys_ptr; // -> uint8_t[32] key bitmask, 0 = unused
	uint32_t gpu_api; // 0 = 2D framebuffer, 1 = GLES3/WebGL2
	// ABI v3.1: -> wc_wheel_t, 0 = unused. The host reads index 17 whatever
	// the cart is, so without this field it reads whichever static follows
	// `info` as a wheel pointer. Zero-initialized and never set: Godot does
	// not ask for pointer input, so the wheel is not wired up.
	uint32_t wheel_ptr;
} wc_info_t;

static_assert(sizeof(wc_info_t) == 72, "wc_info_t must be 72 bytes (18 u32 fields)");

// ===== Static buffers =====

#define AUDIO_CAP 4096

static float audio_ring[AUDIO_CAP * 2];
static uint32_t audio_write_cursor = 0;
static wc_pad_t pads[4];
wc_time_t time_info; // Non-static: accessed by OS_Wasmcart for get_ticks_usec()
static wc_host_info_t host_info;
static uint8_t save_data[65536]; // 64KB save
static wc_info_t info;

// ===== Exported globals for other platform files =====

float *wc_audio_ring_ptr = audio_ring;
uint32_t *wc_audio_write_cursor_ptr = &audio_write_cursor;
uint32_t wc_audio_cap = AUDIO_CAP;
uint32_t wc_audio_sample_rate = 0;

WCPad *wc_pads_ptr = (WCPad *)pads;
int wc_screen_w = 640;
int wc_screen_h = 480;
static bool host_set_resolution = false;

// ===== Asset API imports =====

#ifdef __wasm__
__attribute__((import_module("env"), import_name("wc_asset_size")))
extern int wc_asset_size(const char *name, unsigned int name_len);

__attribute__((import_module("env"), import_name("wc_load_asset")))
extern int wc_load_asset(const char *name, unsigned int name_len, void *buf, unsigned int buf_size);
#else
static int wc_asset_size(const char *name, unsigned int name_len) { return -1; }
static int wc_load_asset(const char *name, unsigned int name_len, void *buf, unsigned int buf_size) { return -1; }
#endif

// memfs registration
extern "C" int memfs_register_file(const char *name, const uint8_t *data, uint32_t size);

// ===== Engine state =====

static OS_Wasmcart *os = nullptr;
static bool engine_initialized = false;
static bool engine_started = false;

// ===== wasmcart ABI exports =====

__attribute__((export_name("wc_get_info")))
extern "C" wc_info_t *wc_get_info(void) {
	info.version = WC_ABI_VERSION;
	info.width = wc_screen_w;
	info.height = wc_screen_h;
	info.fb_ptr = 0; // GL cart — host should use glReadPixels, not WASM framebuffer
	info.audio_ptr = (uint32_t)(uintptr_t)audio_ring;
	info.audio_cap = AUDIO_CAP;
	info.audio_write_ptr = (uint32_t)(uintptr_t)&audio_write_cursor;
	info.flags = WC_FLAG_AUDIO_F32;
	// ABI v3 tail. Godot renders through GLES3, so gpu_api is 1; pointer and
	// keyboard input stay opt-out (0) because a cart is gamepad-first.
	info.audio_sample_rate = wc_audio_sample_rate;
	info.pointer_ptr = 0;
	info.keys_ptr = 0;
	info.gpu_api = 1;
	info.wheel_ptr = 0;
	info.input_ptr = (uint32_t)(uintptr_t)pads;
	info.save_ptr = (uint32_t)(uintptr_t)save_data;
	info.save_size = sizeof(save_data);
	info.time_ptr = (uint32_t)(uintptr_t)&time_info;
	info.host_info_ptr = (uint32_t)(uintptr_t)&host_info;
	return &info; // MUST return pointer, not copy
}

__attribute__((export_name("wc_init")))
extern "C" void wc_init(void) {
	audio_write_cursor = 0;

	// Read host preferences
	if (host_info.preferred_width > 0 && host_info.preferred_height > 0) {
		wc_screen_w = host_info.preferred_width;
		wc_screen_h = host_info.preferred_height;
		host_set_resolution = true;
	}
	if (host_info.audio_sample_rate > 0) {
		wc_audio_sample_rate = host_info.audio_sample_rate;
	}

	// Update info struct so host re-read sees correct dimensions
	info.width = wc_screen_w;
	info.height = wc_screen_h;
}

static void godot_init(void) {
	// Load game.pck from .wasc archive
	{
		const char *pck_name = "game.pck";
		unsigned int name_len = strlen(pck_name);
		int pck_size = wc_asset_size(pck_name, name_len);

		if (pck_size > 0) {
			uint8_t *pck_buf = (uint8_t *)malloc(pck_size);
			if (pck_buf) {
				int loaded = wc_load_asset(pck_name, name_len, pck_buf, pck_size);
				if (loaded == pck_size) {
					memfs_register_file("/game.pck", pck_buf, pck_size);
				} else {
					free(pck_buf);
				}
			}
		} else {
			fprintf(stderr, "[wasmcart] ERROR: game.pck not found in .wasc assets!\n");
		}
	}

	os = new OS_Wasmcart();

	// Build args — only pass --resolution if the host explicitly provided one.
	// Otherwise let Godot use the project.godot viewport_width/viewport_height.
	static char resolution_str[32];

	const char *argv_with_res[] = {
		"godot",
		"--main-pack", "/game.pck",
		"--rendering-driver", "opengl3",
		"--display-driver", "wasmcart",
		"--audio-driver", "wasmcart",
		"--resolution", resolution_str,
		nullptr
	};
	const char *argv_no_res[] = {
		"godot",
		"--main-pack", "/game.pck",
		"--rendering-driver", "opengl3",
		"--display-driver", "wasmcart",
		"--audio-driver", "wasmcart",
		nullptr
	};

	const char **argv;
	if (host_set_resolution) {
		snprintf(resolution_str, sizeof(resolution_str), "%dx%d", wc_screen_w, wc_screen_h);
		argv = argv_with_res;
	} else {
		argv = argv_no_res;
	}

	int argc = 0;
	while (argv[argc]) {
		argc++;
	}

	Error err = Main::setup(argv[0], argc - 1, (char **)&argv[1]);
	if (err != OK) {
		fprintf(stderr, "[wasmcart] Main::setup failed with error %d\n", (int)err);
		return;
	}

	ResourceLoader::set_abort_on_missing_resources(false);

	GDREGISTER_CLASS(WasmCartInput);
	Engine::get_singleton()->add_singleton(Engine::Singleton("WasmCartInput", memnew(WasmCartInput)));
	if (Main::start() != EXIT_SUCCESS || !os->get_main_loop()) {
		fprintf(stderr, "[wasmcart] Godot failed to start the project\n");
		return;
	}
	os->get_main_loop()->initialize();
	engine_started = true;

	// DisplayServer constructor updates wc_screen_w/h from the resolution
	// Godot calculated (from project.godot or --resolution flag).
	// Update the info struct so the host sees the correct dimensions.
	info.width = wc_screen_w;
	info.height = wc_screen_h;
}

__attribute__((export_name("wc_render")))
extern "C" void wc_render(void) {
	// Deferred heavy init — GL context is ready by now
	if (!engine_initialized) {
		engine_initialized = true;
		godot_init();
		return;
	}

	if (!engine_started) {
		return; // Init failed
	}

	// Run one frame of the Godot engine
	os->main_loop_iterate();

	// Pump audio
	os->get_audio_driver()->pump_audio((float)time_info.delta_ms);
}

// The host stores GL strings and buffer mappings in cart-owned memory.
// Use the same alignment and overflow contract as wasmcart.h.
extern "C" {
__attribute__((export_name("wc_alloc")))
void *wc_alloc(size_t p_size, size_t p_align) {
	if (p_align < sizeof(void *)) {
		p_align = sizeof(void *);
	}
	if ((p_align & (p_align - 1)) || p_size > SIZE_MAX - p_align) {
		return nullptr;
	}
	size_t rounded = p_size ? (p_size + p_align - 1) & ~(p_align - 1) : p_align;
	return aligned_alloc(p_align, rounded);
}

__attribute__((export_name("wc_free")))
void wc_free(void *p_ptr) {
	free(p_ptr);
}
}
