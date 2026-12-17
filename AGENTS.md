# Making a Godot cart: notes for agents

For an agent building a Godot 4.8 game as a wasmcart cart (`.wasc`). Copy this
file into your game's project so it travels with the game. Adapted from the
language-neutral guide,
[wasmcart docs/AGENTS-cart.md](https://github.com/wasmcart/wasmcart/blob/main/docs/AGENTS-cart.md).

Working on the runtime itself (`platform/wasmcart/`, `patches/`, `build.sh`)
is a different job: see the README, "Building the runtime" and "How the port
is organised".

## The loop

A cart is the runtime (`godot.wasm`, built once from this repo) plus your
game's `game.pck` as its one asset.

```bash
# 0. once: build the runtime (needs emcc and scons on PATH, see the README)
bash build.sh    # -> godot/bin/godot.wasmcart.template_release.wasm32.nothreads.wasm

# 1. build the .pck: export it from the Godot 4.8 editor, or with make_pck.mjs
#    from https://github.com/wasmcart/wasmcart-godot-examples (no editor needed
#    for a project whose assets are already imported)
mkdir -p assets
node make_pck.mjs my_project/ assets/game.pck --patch-renderer

# 2. pack, with the art and the words a launcher shows
npx wasmcart-pack \
  --wasm godot/bin/godot.wasmcart.template_release.wasm32.nothreads.wasm \
  --assets assets --art art/ -o my-game.wasc \
  --name my-game --title "My Game" \
  --description "One or two sentences a player reads before starting it." \
  --author "Your Name" --controls dpad,left_stick,a,b,start \
  --width 1280 --height 720

# 3. check: what the cart still lacks (exit 0; --strict exits 1 for CI)
npx wasmcart check my-game.wasc

# 4. play it, and look at frames
npx wasmcart my-game.wasc                                # window, audio, gamepad
npx wasmcart my-game.wasc --frames 300 --shot out.png    # headless: 300 frames, then a PNG
```

## Optional controller prompts

For new face-button hints, consider `addons/wasmcart/prompt.gd`. Set
`action`, `player` and `caption` before adding it to the HUD and use its
`is_pressed()` for host remaps. See the README and Hello Godot. Preserve
existing UI and input unless the project opts in.

## Godot specifics

- **Use Godot’s Compatibility renderer.** The v0.3.0 runtime uses GLES3
  or WebGL 2 (`gpu_api = 1`). Test on the host’s GL path. WebGPU
  (`gpu_api = 2`), Forward+ and Mobile are unavailable in this port.
  Select Compatibility under Rendering > Renderer or use
  `make_pck.mjs --patch-renderer`.
- **The asset must be named `game.pck`.** The runtime loads it by that name
  and mounts it at `/game.pck`.
- **`--width`/`--height` must match the project's viewport size.** The host
  sizes its window and GL context before the cart runs; without them the
  runtime falls back to 640x480 whatever the project asks for.
- **No threads and no host filesystem.** Use the nothreads runtime; the
  `.pck` is mounted read-only in memory.
- **Gamepad first.** Godot's `Input` reads the host's pads directly
  (`Input.is_joy_button_pressed`, `Input.get_joy_axis`, or input map actions
  bound to joypad buttons). Bind every action to a pad button; keyboard and
  mouse are extras. The host draws any on-screen pad: never draw one.

## A cart is not done until

- [ ] it carries its art: `icon`, `cover`, 3 to 6 labelled `screenshots`
      (and ideally `background`, `logo`, `title`), packed with `--art art/`
- [ ] the manifest has `title`, `description` and `author`
- [ ] `npx wasmcart check my-game.wasc` shows no `[ ]` or `[!]` lines
- [ ] you have LOOKED at frames from the packed `.wasc`
- [ ] every screen, menus included, plays on a gamepad alone
- [ ] `--controls` names the pad parts the game reads, so on-screen pads match
- [ ] `--width`/`--height` equal the project's viewport size

## Art

Launchers, play.wasmcart.org, ES-DE and RetroArch show the pictures a cart
carries, with no scraping. A cart without them is a blank tile. Full guide:
[wasmcart docs/art.md](https://github.com/wasmcart/wasmcart/blob/main/docs/art.md).

| file in `art/` | shape | size |
|---|---|---|
| `icon.png` | square, no text, subject in the centre 80% circle | 512 x 512 (min 256) |
| `cover.png` / `.jpg` | portrait 2:3, the game's name on it, large | 600 x 900 or more |
| `screenshot-1.png` ... | real play | the project's viewport size |
| `background.jpg` | 16:9 key art, no text, a calm area for the logo | 1920 x 1080 |
| `logo.png` | the name, transparent, wider than tall | 1280 wide |
| `title.png` | the title screen as the game shows it | the project's viewport size |

- Screenshots and the title come from the running cart, never mock-ups:
  `npx wasmcart my-game.wasc --frames 600 --shot art/screenshot-1.png`, or
  play it with `--term --shot art/screenshot-2.png` and quit with `q` to keep
  that frame. Then pack again so the cart carries them.
- Label the screenshots in `art/art.json`:
  `{"screenshots":[{"path":"screenshot-1.png","label":"Four castles under fire"}]}`
  (with an art.json, name every file there: it replaces the by-name lookup).
- Icon, cover, background and logo are drawn or rendered art: make them from
  the game's own assets and look (a Godot scene rendered at the size above
  works well).
- Keep `art/` outside the Godot project directory (or it is packed into the
  `.pck` as well), and never commit placeholder images: whatever is there ships.

## Checking on a host

- `npx wasmcart test` plays the wasmcart test cart (pads, touch, keyboard,
  sound, saves), to tell a host problem from a game problem.
- `--seed n` makes a run deterministic: use it to compare frames between builds.
- Read every warning the pack prints, and the checklist after it
  (wasmcart 0.47.0 or later).

## References

- [README](README.md): the runtime, its ABI and pad mapping
- [wasmcart-godot-examples](https://github.com/wasmcart/wasmcart-godot-examples):
  five carts with a `pack.sh` each, and `make_pck.mjs`
- [wasmcart SPEC.md](https://github.com/wasmcart/wasmcart/blob/main/SPEC.md),
  [docs/art.md](https://github.com/wasmcart/wasmcart/blob/main/docs/art.md),
  [docs/input.md](https://github.com/wasmcart/wasmcart/blob/main/docs/input.md)
