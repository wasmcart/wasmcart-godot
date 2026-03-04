# Godot Engine as a wasmcart Runtime

## Vision

Port the **Godot 4 engine** to wasmcart as a reusable runtime cart. A single `godot-runtime.wasm`
is compiled once, and then any Godot game's `.pck` export is packaged as a `.wasc` archive.
The game runs on any wasmcart host — retroemu, Batocera, KNULLI, ROCKNIX, native hosts, and browsers.

This is the **first time Godot games could run on retro handhelds** like RG40XX, Miyoo, TrimUI,
or any device running KNULLI/Batocera/ROCKNIX. These devices can't run a browser, and Godot has
no native export for ARM Linux handhelds. But they CAN run wasmcart carts.

### Key Properties

- **One runtime, many games**: Build `godot-runtime.wasm` once. Different games are just different `.pck` files
- **Sandboxed**: WASM memory isolation — game code cannot access host filesystem, network, or processes
- **Portable**: Runs on any wasmcart host — terminal, native, embedded, browser
- **No toolchain for game authors**: Export `.pck` from Godot editor, pack with `wasmcart-pack`, done
- **Beats Godot's web export**: Godot's current WASM export requires a browser (DOM, WebGL canvas,
  AudioWorklet, JS glue). This is standalone WASM — no browser, no JS, no DOM

### Comparison with jsgamelauncher_wasmcart

Same "universal runtime cart" pattern, different engine:

| | jsgamelauncher_wasmcart | Godot wasmcart |
|--|--|--|
| **Engine** | QuickJS + browser API shims | Godot 4 C++ engine |
| **Game code** | JavaScript (main.js) | GDScript (.pck) |
| **cart.wasm** | JS runtime (built once) | Godot runtime (built once) |
| **Game data** | JS + assets in .wasc | .pck in .wasc |
| **Rendering** | WebGL shim → GL imports | GLES3 Compatibility renderer → GL imports |
| **Audio** | webaudio-node → ring buffer | Godot AudioServer → ring buffer |
| **Input** | Gamepad API shim → wc_pads | Godot Input → wc_pads |
| **Reach** | Any HTML5/JS game | Any Godot 4 game |

Both can coexist as different runtime carts in the wasmcart ecosystem.

## Architecture

```
┌─────────────────────────────────────────────────────┐
│  .wasc archive                                      │
│  ├── manifest.json                                  │
│  ├── cart.wasm  (Godot runtime — same for all games)│
│  └── assets/                                        │
│      └── game.pck  (Godot project export)           │
└─────────────────────────────────────────────────────┘

┌─ cart.wasm internals ──────────────────────────────────────────┐
│                                                                │
│  Godot Engine (C++, compiled to WASM via Emscripten)           │
│    ├── GDScript VM (pure bytecode interpreter, no JIT)         │
│    ├── Scene system, Resource loader, Physics                  │
│    ├── Compatibility Renderer (GLES3 direct calls)             │
│    ├── AudioServer (PCM mixer)                                 │
│    └── Input singleton                                         │
│                                                                │
│  platform/wasmcart/ (NEW — replaces platform/web/)             │
│    ├── os_wasmcart.cpp        → OS lifecycle, paths, time      │
│    ├── display_server_wc.cpp  → GL context, input polling      │
│    ├── audio_driver_wc.cpp    → PCM → wc_audio ring buffer    │
│    ├── wasmcart_main.cpp      → wc_get_info/wc_init/wc_render │
│    ├── wasmcart_gl.c          → GL function import bridge      │
│    ├── wasm_memfs.c           → In-memory filesystem           │
│    └── emstubs.c              → Emscripten linker stubs        │
│                                                                │
│  Cart ABI glue                                                 │
│    ├── wc_get_info  → exports buffer pointers                  │
│    ├── wc_init      → load .pck, Main::setup(), Main::start()  │
│    └── wc_render    → process_events(), Main::iteration()      │
└────────────────────────────────────────────────────────────────┘
```

## Why This Works

### Godot's Compatibility Renderer = Direct GLES3 Calls

Godot 4 has two rendering paths:
1. **RenderingDevice** (Vulkan/D3D12/Metal) — NOT viable for wasmcart
2. **Compatibility Renderer** (GLES3) — direct `glDrawArrays`, `glTexImage2D`, etc.

The Compatibility renderer lives in `drivers/gles3/` and issues the exact same GLES3 calls
that wasmcart's `gl_imports.js` + `native-gles` already provide. No translation layer needed.
This is the same renderer Godot uses for its web export and mobile targets.

### GDScript VM Has Zero Platform Dependencies

The GDScript VM (`modules/gdscript/gdscript_vm.cpp`) is:
- A pure bytecode interpreter (switch-dispatch loop)
- No JIT compilation — no need for `mprotect`/`mmap`
- No threading required — single-threaded execution with cooperative coroutines
- No platform syscalls — only needs file I/O (through PCK/resource system)
- Coroutines via `OPCODE_AWAIT` — serializes VM state, no OS threads

This means GDScript works in WASM with zero modifications.

### PCK Format Is Self-Contained

Godot's `.pck` is a simple binary archive:
```
Header (100 bytes): magic "GDPC", version, flags, offsets
Directory: file count + entries (path, offset, size, MD5)
File data: sequential, 32-byte aligned
```

No OS dependencies — just `open`, `read`, `seek`. Can be loaded entirely from
`wc_load_asset` into memory, then Godot's built-in `PackedData` reader handles the rest.

### Godot 4.3+ Supports Single-Threaded Mode

Since Godot 4.3, the web export supports non-threaded builds (no SharedArrayBuffer required).
The audio server, normally on a dedicated thread, has a synchronous fallback path.
This aligns with wasmcart's single-threaded WASM execution model.

### Main Loop Is Already Frame-Based

Godot's `Main::iteration()` processes exactly one frame. The web platform already calls it
from `emscripten_set_main_loop()` — we just call it from `wc_render()` instead.
No loop inversion needed (unlike GZDoom which required splitting `D_DoomLoop()`).

## Existing Pieces (What We Have)

### wasmcart Infrastructure (fully built)
- Cart ABI: `wc_get_info`, `wc_init`, `wc_render` lifecycle
- GL imports: ~100 GLES3 functions bridged from WASM → host (`gl_imports.js`)
- Audio: F32/S16 PCM ring buffer with format flag negotiation
- Gamepad: 4-player pad state (buttons, axes, triggers)
- Assets: `wc_asset_size` / `wc_load_asset` for loading from .wasc ZIP
- Save data: persistent storage via `wc_save_ptr` / `wc_save_size`
- Time: frame-accurate `wc_time_t` (time_ms, delta_ms, frame count)
- Host info: preferred resolution, audio sample rate
- .wasc format: ZIP archive with manifest.json + cart.wasm + assets/
- Hosts: retroemu (terminal), native-gles (EGL pbuffer), headless screenshot tool

### GZDoom Port (proven reference — same scale of effort)
- 14 custom platform files replacing SDL2 platform layer
- `wasmcart_gl.c`: ~100 GL function imports + `glGetString` override + `GetProcAddress`
- `wasm_memfs.c`: complete in-memory filesystem overriding WASI syscalls
- `emstubs.c`: ~200+ stubs for emscripten functions
- 256 MB initial memory, `-sSTANDALONE_WASM=1`, `-fwasm-exceptions`
- Final: ~23 MB .wasm, ~43 MB .wasc
- Proves: large C++ engine → wasmcart is viable

### native-gles (fully built)
- EGL pbuffer context + GLES3 bindings for Node.js
- Prebuilts for all 6 targets (linux x64/arm64, darwin x64/arm64, win32 x64/arm64)
- State query functions added for neverball port (glIs*, glGetParameteriv, etc.)

## Godot Web Platform — What We're Replacing

Godot's `platform/web/` has ~35 files. The C++ side:

| File | Purpose | wasmcart Equivalent |
|------|---------|-------------------|
| `web_main.cpp` | Entry point, `emscripten_set_main_loop` | `wasmcart_main.cpp` — `wc_init`/`wc_render` |
| `os_web.cpp/h` | OS layer (extends OS_Unix) | `os_wasmcart.cpp/h` — paths, time, stubs |
| `display_server_web.cpp/h` | WebGL2 context, DOM events, input | `display_server_wc.cpp/h` — GL setup, pad polling |
| `audio_driver_web.cpp/h` | Web Audio API (worklet/scriptprocessor) | `audio_driver_wc.cpp/h` — PCM → ring buffer |
| `http_client_web.cpp/h` | Fetch API | Remove (no network in sandbox) |
| `javascript_bridge_singleton.cpp` | `eval()` bridge | Remove |
| `webmidi_driver.cpp/h` | Web MIDI | Remove |
| `godot_js.h` | JS bridge declarations | Remove (replaced by C wasmcart calls) |
| `godot_audio.h` | Audio JS bridge | Remove |
| `js/libs/*.js` (13 files) | Browser API implementations | Remove entirely — no JS runtime |

The JavaScript side (`js/` directory) is eliminated completely. No JS glue, no library files,
no engine loader. The entire browser bridge is replaced with direct C wasmcart API calls.

## New Pieces Needed

### 1. `platform/wasmcart/wasmcart_main.cpp` — Entry Point

Replaces `web_main.cpp`. The simplest and most critical file.

```cpp
#include "main/main.h"
#include "os_wasmcart.h"

static OS_Wasmcart *os = nullptr;
static bool engine_initialized = false;

// wasmcart ABI structs and buffers
#define WC_ABI_VERSION 2

static uint32_t framebuffer[1]; // GL cart — fb unused but ABI requires it
static float audio_ring[4096 * 2];
static uint32_t audio_write_cursor = 0;
static wc_pad_t pads[4];
static wc_time_t time_info;
static wc_host_info_t host_info;
static uint8_t save_data[65536]; // 64KB save
static wc_info_t info;

// Exported for audio driver
float *wc_audio_ring_ptr = audio_ring;
uint32_t *wc_audio_write_cursor_ptr = &audio_write_cursor;
uint32_t wc_audio_cap = 4096;
uint32_t wc_audio_sample_rate = 0;

__attribute__((export_name("wc_get_info")))
extern "C" wc_info_t *wc_get_info(void) {
    info.version = WC_ABI_VERSION;
    info.width = 640;
    info.height = 480;
    info.fb_ptr = (uint32_t)(uintptr_t)framebuffer;
    info.audio_ptr = (uint32_t)(uintptr_t)audio_ring;
    info.audio_cap = 4096;
    info.audio_write_ptr = (uint32_t)(uintptr_t)&audio_write_cursor;
    info.flags = WC_FLAG_AUDIO_F32;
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
    if (host_info.preferred_width > 0)
        info.width = host_info.preferred_width;
    if (host_info.preferred_height > 0)
        info.height = host_info.preferred_height;
    if (host_info.audio_sample_rate > 0)
        wc_audio_sample_rate = host_info.audio_sample_rate;
}

__attribute__((export_name("wc_render")))
extern "C" void wc_render(void) {
    if (!engine_initialized) {
        // Deferred init — GL context ready by now
        os = new OS_Wasmcart(info.width, info.height);

        // Load .pck from .wasc assets
        // ... wc_asset_size/wc_load_asset ...

        const char *argv[] = { "godot", "--main-pack", "/game.pck", NULL };
        OS::get_singleton()->set_cmdline(3, (char **)argv);
        Main::setup("wasmcart", 3, (char **)argv);
        Main::start();
        engine_initialized = true;
        return;
    }

    // Feed wasmcart time into Godot
    os->set_time(time_info.time_ms, time_info.delta_ms);

    // Feed wasmcart pads into Godot input
    os->process_wasmcart_input(pads);

    // Run one engine frame
    Main::iteration();
}
```

### 2. `platform/wasmcart/os_wasmcart.cpp/h` — OS Layer

Extends `OS_Unix` (POSIX stubs available via Emscripten). Key overrides:

| Method | Implementation |
|--------|---------------|
| `initialize()` | Register audio driver, init display server |
| `get_name()` | `"wasmcart"` |
| `get_processor_count()` | `1` |
| `get_user_data_dir()` | `"/userfs"` |
| `get_cache_path()` | `"/tmp/cache"` |
| `get_config_path()` | `"/tmp/config"` |
| `get_data_path()` | `"/tmp/data"` |
| `alert()` | No-op (or wc_log) |
| `execute()` | No-op (sandboxed) |
| `shell_open()` | No-op |
| `vibrate_handheld()` | No-op |
| `get_ticks_usec()` | `wc_time.time_ms * 1000` |
| `delay_usec()` | No-op (cooperative scheduling) |

### 3. `platform/wasmcart/display_server_wc.cpp/h` — Display + Input

Replaces `DisplayServerWeb`. This is the largest new file.

**Rendering:**
- No context creation needed — host provides the GL context
- `swap_buffers()`: no-op — host reads GL framebuffer after `wc_render()` returns
- `screen_get_size()`: return wasmcart resolution from `wc_info`
- `screen_get_dpi()`: return 96
- `window_get_size()`: return wasmcart resolution
- Always "fullscreen"

**Input (in `process_events()`):**
```cpp
void DisplayServerWasmcart::process_events() {
    for (int joy = 0; joy < 4; joy++) {
        wc_pad_t &pad = wc_pads[joy];

        if (pad.connected != prev_pads[joy].connected) {
            Input::get_singleton()->joy_connection_changed(
                joy, pad.connected, "wasmcart pad", "");
        }
        if (!pad.connected) continue;

        // Buttons — compare with previous frame
        uint16_t changed = pad.buttons ^ prev_pads[joy].buttons;
        for (int btn = 0; btn < 16; btn++) {
            if (changed & (1 << btn)) {
                Ref<InputEventJoypadButton> ev;
                ev.instantiate();
                ev->set_device(joy);
                ev->set_button_index((JoyButton)wc_to_godot_button[btn]);
                ev->set_pressed(!!(pad.buttons & (1 << btn)));
                Input::get_singleton()->parse_input_event(ev);
            }
        }

        // Axes — left stick, right stick, triggers
        auto send_axis = [&](JoyAxis axis, float value) {
            Ref<InputEventJoypadMotion> ev;
            ev.instantiate();
            ev->set_device(joy);
            ev->set_axis(axis);
            ev->set_axis_value(value);
            Input::get_singleton()->parse_input_event(ev);
        };
        send_axis(JOY_AXIS_LEFT_X, pad.left_x / 32767.0f);
        send_axis(JOY_AXIS_LEFT_Y, pad.left_y / 32767.0f);
        send_axis(JOY_AXIS_RIGHT_X, pad.right_x / 32767.0f);
        send_axis(JOY_AXIS_RIGHT_Y, pad.right_y / 32767.0f);
        send_axis(JOY_AXIS_TRIGGER_LEFT, pad.left_trigger / 255.0f);
        send_axis(JOY_AXIS_TRIGGER_RIGHT, pad.right_trigger / 255.0f);

        prev_pads[joy] = pad;
    }
}
```

**Features to stub/remove:**
- Mouse: Not needed for gamepad-first carts. Could optionally emulate mouse from right stick.
- Keyboard: Not directly available. Could optionally map pad buttons to keys.
- Touch: Remove
- IME, Virtual Keyboard: Remove
- Clipboard: Stub
- TTS: Remove
- Cursor management: Remove
- File drag-and-drop: Remove

### 4. `platform/wasmcart/audio_driver_wc.cpp/h` — Audio Output

Replaces `AudioDriverWeb`. Much simpler — no Web Audio API, no worklets.

```cpp
class AudioDriverWasmcart : public AudioDriver {
    int mix_rate = 44100;
    int buffer_frames = 1024;
    Vector<int32_t> mix_buffer; // Godot's internal format

public:
    const char *get_name() const override { return "wasmcart"; }
    Error init() override {
        mix_rate = wc_audio_sample_rate > 0 ? wc_audio_sample_rate : 44100;
        mix_buffer.resize(buffer_frames * 2); // stereo
        return OK;
    }
    void start() override {}
    int get_mix_rate() const override { return mix_rate; }
    SpeakerMode get_speaker_mode() const override { return SPEAKER_MODE_STEREO; }
    void lock() override {} // single-threaded
    void unlock() override {}
    void finish() override {}

    // Called each frame from wc_render, after Main::iteration()
    void pump_audio(float delta_ms) {
        int frames = (int)(mix_rate * delta_ms / 1000.0);
        if (frames <= 0) frames = mix_rate / 60;
        if (frames > buffer_frames) frames = buffer_frames;

        // Ask Godot's audio server to mix
        audio_server_process(frames, mix_buffer.ptrw());

        // Write float32 stereo to wasmcart ring buffer
        uint32_t cap = wc_audio_cap;
        uint32_t cursor = *wc_audio_write_cursor_ptr;
        float *ring = wc_audio_ring_ptr;

        for (int i = 0; i < frames; i++) {
            // Godot internal: 32-bit int, shift right 16 for normalized range
            float l = (float)(mix_buffer[i * 2 + 0] >> 16) / 32768.0f;
            float r = (float)(mix_buffer[i * 2 + 1] >> 16) / 32768.0f;
            uint32_t pos = ((cursor + i) % cap) * 2;
            ring[pos + 0] = l;
            ring[pos + 1] = r;
        }
        *wc_audio_write_cursor_ptr = cursor + frames;
    }
};
```

### 5. `platform/wasmcart/wasmcart_gl.c` — GL Function Import Bridge

Same pattern as GZDoom's `wasmcart_gl.c`. Declares GLES3 functions as WASM imports:

```c
// Each GL function is an import from the "gl" module
__attribute__((import_module("gl"), import_name("glActiveTexture")))
extern void _wc_glActiveTexture(unsigned int texture);

__attribute__((import_module("gl"), import_name("glBindBuffer")))
extern void _wc_glBindBuffer(unsigned int target, unsigned int buffer);

// ... ~100+ functions ...

// Override glGetString — strings can't cross JS/WASM boundary normally
const unsigned char *_wc_glGetString_local(unsigned int name) {
    switch (name) {
        case 0x1F00: return (const unsigned char *)"wasmcart";  // GL_VENDOR
        case 0x1F01: return (const unsigned char *)"wasmcart GLES3"; // GL_RENDERER
        case 0x1F02: return (const unsigned char *)"OpenGL ES 3.0 wasmcart"; // GL_VERSION
        case 0x1F03: return (const unsigned char *)"...extensions...";
        case 0x8B8C: return (const unsigned char *)"OpenGL ES GLSL ES 3.00"; // GL_SHADING_LANGUAGE_VERSION
        default: return (const unsigned char *)"";
    }
}

// Proc address lookup for Godot's GL loader
void *WasmCartGetProcAddress(const char *name) {
    // String-to-function-pointer table (~100+ entries)
    if (strcmp(name, "glActiveTexture") == 0) return (void *)_wc_glActiveTexture;
    if (strcmp(name, "glBindBuffer") == 0) return (void *)_wc_glBindBuffer;
    // ...
}
```

**Additional GL functions Godot may need beyond current gl_imports.js:**
- Uniform Buffer Objects: `glBindBufferBase`, `glBindBufferRange`, `glGetUniformBlockIndex`,
  `glUniformBlockBinding`
- Instancing: `glDrawArraysInstanced`, `glDrawElementsInstanced`, `glVertexAttribDivisor`
- Multiple Render Targets: `glDrawBuffers`
- 3D Textures: `glTexImage3D`, `glTexSubImage3D`
- Transform Feedback: `glBeginTransformFeedback`, `glEndTransformFeedback` (maybe)
- Integer textures: `glTexImage2D` with integer formats
- Sync objects: `glFenceSync`, `glClientWaitSync`
- Queries: `glBeginQuery`, `glEndQuery`, `glGetQueryObjectuiv`

These would need to be added to both `native-gles` and `gl_imports.js`.

### 6. `platform/wasmcart/wasm_memfs.c` — In-Memory Filesystem

Reuse and adapt from GZDoom port. Provides:
- `memfs_register_file(path, data, size)` — register a file in memory
- WASI syscall overrides: `__wasi_fd_read`, `__wasi_fd_seek`, `__wasi_fd_close`, `__wasi_fd_write`
- POSIX overrides: `__syscall_openat`, `__syscall_stat64`, `__syscall_fstat64`
- C-level overrides: `read`, `write`, `lseek`, `close`, `access`

For Godot specifically:
- Load the `.pck` file via `wc_load_asset("game.pck")` → register as `/game.pck`
- Godot's `PackedData` opens `/game.pck`, reads directory, serves files from memory
- `/tmp/` paths for config, saves (backed by wasmcart save data)
- Pretend standard directories exist (`/tmp`, `/userfs`, etc.)

### 7. `platform/wasmcart/emstubs.c` — Emscripten Linker Stubs

Largest boilerplate file. GZDoom needed ~200+ stubs. Godot will need more because it uses
more emscripten facilities. Categories:

```c
// Emscripten runtime stubs (~30+)
void emscripten_set_main_loop(void (*)(void), int, int) {}
void emscripten_cancel_main_loop(void) {}
int emscripten_set_keydown_callback_on_thread(...) { return 0; }
// ... all DOM event callbacks ...

// EGL stubs (~20)
void *eglGetDisplay(void *) { return (void *)1; } // pretend success
int eglInitialize(void *, int *, int *) { return 1; }
int eglMakeCurrent(void *, void *, void *, void *) { return 1; }
// ... context already exists, so EGL is just ceremony ...

// Emscripten GL stubs (~170+)
// Godot's web build links emscripten's GL library which generates emscripten_gl* calls.
// We use wasmcart_gl.c imports instead, so these must be stubbed to prevent
// unwanted env:: imports in the .wasm
#define GL_VOID_STUB(name) void name() {}
GL_VOID_STUB(emscripten_glActiveTexture)
GL_VOID_STUB(emscripten_glBindBuffer)
// ...

// Network stubs
int getaddrinfo(...) { return -1; }
int socket(int, int, int) { return -1; }
// ...

// Syscall stubs
int __syscall_socket(int, int, int) { return -1; }
// ...
```

### 8. `platform/wasmcart/detect.py` — SCons Build Config

Tells Godot's build system how to compile for wasmcart:

```python
def can_build():
    # Check for emcc in PATH
    return os.system("emcc --version > /dev/null 2>&1") == 0

def get_opts():
    return [
        BoolVariable("threads", "Enable threading (requires WASI threads)", False),
    ]

def get_flags():
    return {
        "arch": "wasm32",
        "target": "template_release",
        "builtin_pcre2_with_jit": False,   # No JIT in WASM
        "vulkan": False,                    # No Vulkan
        "opengl3": True,                    # Compatibility renderer
        "use_volk": False,
        "disable_3d": False,                # Keep 3D (can disable per-game)
        "module_mono_enabled": False,       # No C#
        "module_text_server_adv_enabled": False,  # Smaller text server
    }

def configure(env):
    env["CC"] = "emcc"
    env["CXX"] = "em++"
    env["AR"] = "emar"
    env["RANLIB"] = "emranlib"

    env.Append(CPPDEFINES=["WASMCART_ENABLED", "GLES3_ENABLED", "UNIX_ENABLED"])

    env.Append(CCFLAGS=["-Os", "-fwasm-exceptions"])
    env.Append(LINKFLAGS=[
        "-sSTANDALONE_WASM=1",
        "-sALLOW_MEMORY_GROWTH=1",
        "-sINITIAL_MEMORY=268435456",  # 256 MB
        "-sSTACK_SIZE=1048576",         # 1 MB stack
        "-sERROR_ON_UNDEFINED_SYMBOLS=0",
        "--no-entry",
        "-fwasm-exceptions",
        "-sEXPORTED_FUNCTIONS=_wc_get_info,_wc_init,_wc_render",
    ])
```

## Build & Packaging Workflow

### Building the Godot Runtime (once)

```bash
# Clone Godot 4.x (e.g., 4.4 stable)
git clone --depth 1 --branch 4.4-stable https://github.com/godotengine/godot.git
cd godot

# Copy wasmcart platform files
cp -r /path/to/platform/wasmcart/ platform/wasmcart/

# Build minimal export template
scons platform=wasmcart target=template_release \
  optimize=size \
  module_mono_enabled=no \
  module_text_server_adv_enabled=no \
  disable_3d=no \
  vulkan=no \
  opengl3=yes \
  -j$(nproc)

# Output: bin/godot.web.template_release.wasm32.wasm
cp bin/godot.web.template_release.wasm32.wasm godot-runtime.wasm
```

### Packaging a Game

```bash
# 1. Game developer exports .pck from Godot editor
#    (Project → Export → Web → Export PCK/ZIP → game.pck)

# 2. Create .wasc archive
wasmcart-pack \
  --wasm godot-runtime.wasm \
  --assets game.pck \
  -o mygame.wasc

# 3. Play on any wasmcart host
retroemu mygame.wasc          # Terminal
node cli.js mygame.wasc       # Node.js host
# Drop into ~/roms/wasmcart/  # KNULLI/Batocera
```

### Size Estimates

| Component | Estimated Size |
|-----------|---------------|
| `godot-runtime.wasm` (minimal, -Os, LTO) | 13–20 MB |
| `godot-runtime.wasm` (2D only, aggressive strip) | 10–15 MB |
| Typical game `.pck` (small 2D game) | 1–10 MB |
| Typical `.wasc` archive | 14–30 MB |
| Compressed `.wasc` (ZIP) | 4–8 MB |

For reference: GZDoom wasmcart is 23 MB .wasm / 43 MB .wasc. Godot is in the same ballpark.

## GL Function Coverage Gap Analysis

### Currently Available in native-gles + gl_imports.js (~100 functions)

Core draw, buffer, texture, shader, framebuffer, state, uniform operations.
Covers: neverball (gl4es → GLES2), GZDoom (GLES backend), ETR, Chromium BSU.

### Additional Functions Godot Compatibility Renderer Likely Needs

**High priority (almost certainly required):**
- `glBindBufferBase`, `glBindBufferRange` — Uniform Buffer Objects
- `glGetUniformBlockIndex`, `glUniformBlockBinding` — UBO binding
- `glDrawArraysInstanced`, `glDrawElementsInstanced` — Instanced rendering
- `glVertexAttribDivisor` — Per-instance attributes
- `glDrawBuffers` — Multiple render targets
- `glTexImage3D`, `glTexSubImage3D` — 3D textures (lightmaps)
- `glBlitFramebuffer` — Framebuffer resolve/copy
- `glRenderbufferStorageMultisample` — MSAA
- `glReadBuffer` — Read from specific color attachment
- `glVertexAttribIPointer` — Integer vertex attributes
- `glClearBufferfv`, `glClearBufferiv`, `glClearBufferuiv` — Per-buffer clear
- `glInvalidateFramebuffer` — Optimization hint

**Medium priority (may be needed):**
- `glBeginTransformFeedback`, `glEndTransformFeedback` — Particle systems
- `glFenceSync`, `glClientWaitSync`, `glDeleteSync` — Synchronization
- `glBeginQuery`, `glEndQuery`, `glGetQueryObjectuiv` — Occlusion queries
- `glMapBufferRange`, `glUnmapBuffer`, `glFlushMappedBufferRange` — Buffer mapping
- `glTexStorage2D`, `glTexStorage3D` — Immutable textures
- `glSamplerParameteri`, `glBindSampler` — Sampler objects
- `glGetProgramBinary`, `glProgramBinary` — Shader cache

**Estimate: 25–40 additional GL functions** in native-gles + gl_imports.js.

## Implementation Phases

### Phase 0: Preparation (1–2 days)

- [ ] Clone Godot 4.4-stable, study `platform/web/` in detail
- [ ] Inventory all `godot_js_*` calls in the web platform — each one needs a C replacement
- [ ] Inventory GL functions used by `drivers/gles3/` — compare against gl_imports.js
- [ ] Set up build environment: Emscripten + SCons + Godot dependencies

### Phase 1: Skeleton Platform — Build & Boot (3–5 days)

- [ ] Create `platform/wasmcart/` with all required files
- [ ] `detect.py` + `SCsub` — get `scons platform=wasmcart` to compile
- [ ] `wasmcart_main.cpp` — three ABI exports, deferred init
- [ ] `os_wasmcart.cpp` — minimal OS layer (paths, time, stubs)
- [ ] `display_server_wc.cpp` — stub rendering, no input yet
- [ ] `audio_driver_wc.cpp` — dummy audio driver
- [ ] `wasmcart_gl.c` — GL import bridge (start with GZDoom's, extend)
- [ ] `emstubs.c` — iteratively stub unresolved symbols until it links
- [ ] `wasm_memfs.c` — reuse from GZDoom port
- [ ] **Goal**: `.wasm` builds and exports `wc_get_info`/`wc_init`/`wc_render`
- [ ] **Goal**: Engine boots in retroemu without crashing (even if screen is black)

### Phase 2: Rendering — First Pixels (3–5 days)

- [ ] Add missing GL functions to `native-gles` + `gl_imports.js`
- [ ] Verify Compatibility renderer initializes (shader compilation, FBO setup)
- [ ] Get a Godot project to render its first frame (even if just a clear color)
- [ ] Debug GL errors — run with `glGetError` checks after each call
- [ ] Iterate until a simple 2D scene (ColorRect, Sprite2D) renders correctly
- [ ] Take screenshots with `wasmcart-screenshot` to verify
- [ ] **Goal**: Simple 2D Godot project renders correctly in retroemu

### Phase 3: Input — Playable (1–2 days)

- [ ] Implement `process_events()` in display server — pad → InputEvent translation
- [ ] Button mapping: wasmcart buttons → Godot JoyButton enum
- [ ] Axis mapping: sticks → JoyAxis, triggers → JoyAxis
- [ ] Test with a simple Godot project that responds to gamepad
- [ ] **Goal**: Can navigate menus and play a simple game

### Phase 4: Audio — Sound (2–3 days)

- [ ] Implement `AudioDriverWasmcart::pump_audio()` — mix → ring buffer
- [ ] Verify sample rate negotiation (host → `wc_audio_sample_rate` → Godot mix rate)
- [ ] Test with a Godot project that plays sound effects and music
- [ ] Tune buffer sizes for latency vs. glitching
- [ ] **Goal**: Audio plays cleanly without clicks or distortion

### Phase 5: PCK Loading — Real Games (2–3 days)

- [ ] Implement `.pck` loading from `.wasc` assets via `wc_load_asset`
- [ ] Register PCK data with memfs, let Godot's PackedData reader handle it
- [ ] Test with a real Godot game export (Tanks of Freedom II or Turbo Fat)
- [ ] Handle asset-heavy games (many textures, audio files)
- [ ] **Goal**: A real published Godot game runs as a `.wasc` cart

### Phase 6: Polish & Optimization (ongoing)

- [ ] Reduce binary size: module stripping, LTO, `-Os`, `wasm-opt`
- [ ] Profile performance: frame time, GL call overhead, audio latency
- [ ] Test on ARM (emulated or real handheld) for KNULLI/Batocera target
- [ ] Handle edge cases: games that assume mouse, games that assume keyboard
- [ ] Optional: emulate mouse cursor from right stick for point-and-click games
- [ ] Optional: virtual keyboard overlay for games that need text input
- [ ] Document the packaging workflow for game developers
- [ ] **Goal**: Polished, documented, works on retro handhelds

## Test Games (Priority Order)

### 1. Godot Demo Projects (godotengine/godot-demo-projects)
- Official demos: 2D Platformer, Dodge the Creeps, Pong
- Known-good projects, simple, well-documented
- Best for initial bring-up and debugging

### 2. Tanks of Freedom II
- Turn-based strategy with beautiful isometric voxel art
- Gamepad-friendly (no mouse required for strategy games with cursor)
- Complete, polished game
- Good showcase for "Godot on KNULLI"

### 3. Turbo Fat
- Block-dropping puzzle game
- Simple 2D, gamepad-perfect
- Complete and polished

### 4. Librerama
- Mini-game arcade collection
- Variety tests many engine features
- Fun demo showcase

## Technical Risks

### 1. GL Function Coverage (Medium Risk)
Godot's Compatibility renderer may use GLES3 features not yet in native-gles.
**Mitigation**: Inventory GL calls in `drivers/gles3/` before starting. Add functions
incrementally. The GZDoom port already pushed native-gles to ~100 functions;
Godot needs ~130–140.

### 2. Binary Size (Low Risk)
13–20 MB WASM is large but acceptable. GZDoom is already 23 MB.
**Mitigation**: Aggressive module stripping, LTO, `-Os`, `wasm-opt`.
Consider a "2D-only" build that disables 3D for smaller carts.

### 3. Single-Threaded Audio (Medium Risk)
Godot's audio server normally runs on a dedicated thread. Single-threaded mode
is supported since 4.3 but may have edge cases.
**Mitigation**: Test early. If audio glitches, increase buffer size or adjust
pump timing.

### 4. Emscripten Stub Count (Low-Medium Risk)
Godot uses more emscripten facilities than GZDoom. May need 300+ stubs.
**Mitigation**: Iterative — link, find unresolved symbols, stub, repeat.
GZDoom proved this approach works, just takes patience.

### 5. Memory Usage (Low Risk)
Godot needs 256+ MB. Most wasmcart hosts support ALLOW_MEMORY_GROWTH.
**Mitigation**: Start with 256 MB initial memory. Test with real games.
Retro handhelds typically have 1–4 GB RAM — plenty.

### 6. Game Compatibility (Medium Risk)
Not all Godot games are gamepad-friendly. Many assume mouse/keyboard.
**Mitigation**: Start with games designed for gamepad. Optional mouse
emulation from right stick for broader compatibility.

## Success Criteria

1. A published Godot 4 game runs as a `.wasc` cart in retroemu
2. Rendering is correct (no visual artifacts)
3. Audio plays cleanly
4. Gamepad input works for navigation and gameplay
5. The same `.wasc` runs on a KNULLI/Batocera device
6. A second game works with zero changes to `godot-runtime.wasm`
7. Game developer workflow is simple: export .pck → wasmcart-pack → done
