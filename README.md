# godot-wasmcart

**Write games in GDScript. Ship them as wasmcart cartridges.**

The [Godot 4](https://godotengine.org) engine compiled to standalone
WebAssembly as a [wasmcart](https://github.com/wasmcart/wasmcart) runtime.
One `godot.wasm` is built once; any Godot game becomes a cart by packing its
`.pck` export beside it. The same `.wasc` runs on every wasmcart host — Node,
browsers, RetroArch, native players, and ARM handhelds.

This is Godot without a browser. Godot's own web export needs a DOM, a WebGL
canvas, AudioWorklet and JS glue; this is standalone WASM with none of that,
which is why it reaches devices Godot has no export for.

```bash
npx wasmcart roboblast.wasc
```

## What works

Five example carts render and play, all rebuilt against Godot 4.4-stable:

| Cart | Resolution | What it is |
|---|---|---|
| `roboblast` | 1920x1080 | a 3D action game: character controller, enemies, terrain |
| `kenney_platformer` | 1280x720 | 3D platformer with Kenney art |
| `shiny_orbits` | 640x480 | 3D scene: reflective floor, lit geometry, particles |
| `warlords` | 640x360 | four-player 2D arcade game |
| `hello_godot` | 640x480 | the minimal cart |

Rendering goes through Godot's **GLES3 Compatibility** renderer, whose GL
calls become WASM imports the host satisfies — so draw calls reach the real
GPU rather than a software rasterizer.

The examples live in
[godot-wasmcart-examples](https://github.com/wasmcart/godot-wasmcart-examples).

## Making a game

You need the Godot editor to author and export a `.pck`, but nothing else:
no Emscripten, no C++ toolchain, no engine build. The runtime is prebuilt.

1. Build your game in Godot 4.4, setting **Rendering > Renderer** to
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
asks for. Needs wasmcart 0.10.2 or newer.

## Building the runtime

Game authors never need this. To rebuild the engine itself:

```bash
source /path/to/emsdk/emsdk_env.sh   # emcc must be on PATH
pipx install scons                    # or pip install --user scons
bash build.sh
```

That fetches Godot 4.4-stable into `godot/` (gitignored), overlays
`platform/wasmcart/`, applies `patches/godot-4.4-wasmcart.patch`, and
compiles. Roughly 6 minutes on 24 cores. Rerunning is safe — the patch step
detects that it is already applied.

## How the port is organised

`godot/` is a vendored upstream checkout and is **not** tracked. What this
repo owns is the part that makes Godot a cart:

| Path | What it is |
|---|---|
| `platform/wasmcart/` | the platform port: OS layer, display server, audio driver, `wc_*` ABI entry points, and a read-only memfs the `.pck` is mounted into |
| `patches/godot-4.4-wasmcart.patch` | 16 changed lines across 7 upstream files, all guarded by `WASMCART_ENABLED` |
| `build.sh` | fetch, overlay, patch, compile |
| `PLAN.md` | the original design notes |

The patch is deliberately tiny: a couple of GLES3 fixes (an EGL pbuffer
config that does not support `GL_RGB10_A2`, shader caching that a read-only
filesystem cannot do), and some includes. Everything else is confined to the
platform directory, the same way Godot's own platform ports are.

## ABI

The runtime exports `wc_get_info`, `wc_init` and `wc_render`, and reports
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
