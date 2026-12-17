# wasmcart-godot

**Write games in GDScript. Ship them as wasmcart cartridges.**

The [Godot 4](https://godotengine.org) engine compiled to standalone
WebAssembly as a [wasmcart](https://github.com/wasmcart/wasmcart) runtime.
One `godot.wasm` is built once; any Godot game becomes a cart by packing its
`.pck` export beside it. Use a wasmcart host with GLES3 and the ABI v4 action imports.

This is Godot without a browser. Godot's own web export needs a DOM, a WebGL
canvas, AudioWorklet and JS glue; this is standalone WASM with none of that,
which is why it reaches devices Godot has no export for.

```bash
npx wasmcart roboblast.wasc
```

## What works

Five example carts render and play, all rebuilt against Godot 4.8-stable:

| Cart | Resolution | What it is |
|---|---|---|
| `roboblast` | 1920x1080 | a 3D action game: character controller, enemies, terrain |
| `kenney_platformer` | 1280x720 | 3D platformer with Kenney art |
| `shiny_orbits` | 640x480 | 3D scene: reflective floor, lit geometry, particles |
| `warring_lords` | 640x360 | four-player 3D arcade game |
| `hello_godot` | 640x480 | hold the indicated button to boost |

## Renderer and WebGPU support

The v0.3.0 runtime uses Godot’s **Compatibility** renderer
(GLES3 on native hosts, WebGL 2 in browsers). **WebGPU rendering is
unavailable in this release.** A host that supports both APIs runs these
carts through GL. A WebGPU-only host cannot run them.

The [runtime](https://github.com/wasmcart/wasmcart-godot/blob/v0.3.0/platform/wasmcart/wasmcart_main.cpp)
requests `opengl3` and reports `gpu_api = 1`. A WebGPU cart would need
a renderer that calls wasmcart’s WebGPU imports and reports `gpu_api = 2`.
Changing a launcher setting or repacking the same runtime cannot switch APIs.

The examples live in
[wasmcart-godot-examples](https://github.com/wasmcart/wasmcart-godot-examples).

## Making a game

You need the Godot editor to author and export a `.pck`, but nothing else:
no Emscripten, no C++ toolchain, no engine build. Download [godot.wasm](https://github.com/wasmcart/wasmcart-godot/releases/latest/download/godot.wasm) and keep the accompanying licenses with your distribution.

1. Build your game in Godot 4.8, setting **Rendering > Renderer** to
   **Compatibility** (GLES3). Forward+ and Mobile use Vulkan, which a cart
   has no path to.
2. Export a `.pck` (or use `make_pck.mjs` from the examples repo, which
   builds one straight from a project directory with no editor involved).
3. Make the cart's art in an `art/` directory beside the project: an
   `icon.png` (square, 512 x 512), a `cover.png` (portrait 2:3, 600 x 900 or
   more, with the game's name on it) and three to six `screenshot-N.png` of
   real play. A cart carries its own pictures, and without them it is a blank
   tile in every launcher. Sizes and the rest of the set are in wasmcart's
   [art guide](https://github.com/wasmcart/wasmcart/blob/main/docs/art.md).
4. Pack it, with the art and the words a launcher shows, then check it:

```bash
npx wasmcart pack --wasm godot.wasm --assets assets --art art/ \
  --name my-game --title "My Game" --description "What the game is, in a sentence." \
  --author "Your Name" --width 1280 --height 720 -o my-game.wasc
npx wasmcart check my-game.wasc     # lists what the cart still lacks
```

`assets` holds the one file `game.pck`. Take the screenshots from the cart
itself (`npx wasmcart my-game.wasc --frames 600 --shot art/screenshot-1.png`)
and pack again. [AGENTS.md](AGENTS.md) is the whole loop as a checklist, for
an agent making a cart: copy it into your game's project.

Declare `--width`/`--height` to match your project's viewport size. A host
sizes its window and GL context *before* the cart runs, so without the
declaration the runtime falls back to 640x480 no matter what the project
asks for. Use a current wasmcart host with the ABI v4 action imports.

## Optional controller prompts

Existing games can keep their own labels and Godot input code. The runtime
leaves UI strings alone. For prompts that follow host remaps, copy
[`addons/wasmcart/prompt.gd`](addons/wasmcart/prompt.gd) into your project
and bind an Input Map action such as `jump` to one face button.

```gdscript
var jump := preload("res://addons/wasmcart/prompt.gd").new()

func _ready() -> void:
    jump.action = "jump"
    jump.caption = tr("Jump")
    jump.player = 0
    $HUD.add_child(jump)

func _physics_process(_delta: float) -> void:
    if jump.is_pressed() and is_on_floor():
        velocity.y = -400.0
```

This example assumes a CharacterBody2D with a HUD child. Use the same
component to read the held action and display it. Godot's raw `Input`
continues to read the original pad mapping. The component uses the first
matching face binding at setup. Set the player and action before adding it.

The four dots show the physical button position. This is a GDScript port of
[Cartwheel Engine’s face-button drawing code](https://github.com/monteslu/cartwheel-engine/blob/b5589f421a57b1d5cbd1b37cf117ba589f48ba56/src/ui/prompt.c#L547-L558).
Godot draws the circles directly, with no Cartwheel dependency. The helper uses a host
label for a key or another control, hides unbound prompts and falls back
to the Input Map position when the host has no answer or in the stock
editor. It refreshes on host input revision changes. See
[Hello Godot](https://github.com/wasmcart/wasmcart-godot-examples/tree/main/hello_godot)
for a working example.

Custom interfaces can get `Engine.get_singleton("WasmCartInput")` after
checking `Engine.has_singleton("WasmCartInput")`. Call
`add_face_action(name, button)` once per action to get an ID (negative on
refusal). Use `pressed(player, id)`, `origin(player, id)` (known, label,
packed glyph), `device(player)` and `revision()`. Player indices start at
zero. The singleton only declares a host action set on first use.

## Building the runtime

Game authors never need this. To rebuild the engine itself:

```bash
source /path/to/emsdk/emsdk_env.sh   # emcc must be on PATH
pipx install scons                    # or pip install --user scons
bash build.sh
```

That fetches Godot 4.8-stable into `godot/` (gitignored), overlays
`platform/wasmcart/`, applies `patches/godot-4.8-wasmcart.patch`, and
compiles with eight jobs by default. Set `JOBS` to change that. The release
uses Emscripten 4.0.18. If you still have a 4.4 checkout, use a fresh
directory with `GODOT_SRC=/path/to/godot48 bash build.sh`. The build enables
path overrides so Godot can open the embedded pack through `--main-pack`.

Run `node tests/runtime.mjs` for the ABI check and
`godot --headless --script tests/prompt.gd` with the 4.8 editor for prompt tests.

## How the port is organised

`godot/` is a vendored upstream checkout and is **not** tracked. What this
repo owns is the part that makes Godot a cart:

| Path | What it is |
|---|---|
| `platform/wasmcart/` | the platform port: OS layer, display server, audio driver, `wc_*` ABI entry points, and a read-only memfs the `.pck` is mounted into |
| `patches/godot-4.8-wasmcart.patch` | GLES3 and Unix changes across four upstream files, all guarded by `WASMCART_ENABLED` |
| `build.sh` | fetch, overlay, patch, compile |
| `PLAN.md` | the original design notes |

The patch uses RGBA8 render targets, expands luminance textures for hosts
without channel swizzles, disables disk shader caching and handles the Unix
clock and file attributes. The platform directory contains the rest of the
port. The fallback text server supports basic text rendering. Projects that
depend on complex script shaping should test their fonts and locales.

## ABI

The runtime exports `wc_get_info`, `wc_init`, `wc_render`, `wc_alloc` and `wc_free`, and reports
**ABI v4** with `gpu_api = 1`. The `.pck` is loaded through `wc_load_asset`
and mounted at `/game.pck` in an in-memory filesystem, so the engine's
resource loader works unchanged without any host filesystem access.

Input is gamepad-first, as wasmcart carts should be: Godot's `Input` reads
the host's pad state directly. The v4 pad is 20 bytes: a `u32` button mask
(bits 14-20 map to Godot's `GUIDE`, `MISC1`, `PADDLE1`-`PADDLE4` and
`TOUCHPAD`) and six `i16` axes, with the triggers in 0..32767 and normalized
to 0..1 for `JoyAxis::TRIGGER_LEFT/RIGHT`. Pointer and keyboard remain opt-out.

## License

The port in `platform/` and `patches/` is MIT, matching wasmcart. Godot
itself is MIT, © Juan Linietsky, Ariel Manzur and contributors — see
`godot/LICENSE.txt` after a build.

## Release checks

The manual **Build standalone Godot** workflow produces a clean runtime
artifact. To check the embedded project path with a sibling examples
checkout, run the following before testing real frames on a GPU.

```bash
node ../wasmcart-godot-examples/hello_godot/make_pck.mjs /tmp/hello.pck
node tests/startup.mjs godot/bin/godot.wasmcart.template_release.wasm32.nothreads.wasm /tmp/hello.pck
```
