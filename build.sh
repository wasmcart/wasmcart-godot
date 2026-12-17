#!/bin/bash
#
# build.sh — build the Godot wasmcart runtime.
#
# Fetches Godot 4.8-stable, overlays platform/wasmcart, applies the small
# upstream patch, and compiles a standalone-WASM runtime cart.
#
# Everything lands in godot/ (gitignored). The port itself lives in this
# repo under platform/ and patches/, so a clean clone can rebuild from
# scratch without needing whatever was left on someone's disk.
#
# Usage:
#   bash build.sh              # build the nothreads runtime (the one carts use)
#   GODOT_SRC=/path bash build.sh   # reuse an existing Godot checkout
#
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT_TAG="${GODOT_TAG:-4.8-stable}"
GODOT_SRC="${GODOT_SRC:-$HERE/godot}"
JOBS="${JOBS:-8}"

command -v emcc >/dev/null || {
  echo "ERROR: emcc not found. Source emsdk_env.sh first." >&2; exit 1; }
command -v scons >/dev/null || {
  echo "ERROR: scons not found. Install it (pipx install scons)." >&2; exit 1; }

# ── 1. Godot source ────────────────────────────────────────────────────
if [ ! -d "$GODOT_SRC" ]; then
  echo "=== fetching Godot $GODOT_TAG ==="
  git clone --depth 1 --branch "$GODOT_TAG" \
    https://github.com/godotengine/godot.git "$GODOT_SRC"
fi

if ! grep -qx 'major = 4' "$GODOT_SRC/version.py" || ! grep -qx 'minor = 8' "$GODOT_SRC/version.py"; then
  echo "Expected Godot 4.8. Set GODOT_SRC to a fresh checkout or an unused directory." >&2
  exit 1
fi

# ── 2. Overlay the platform port ───────────────────────────────────────
# Copied rather than symlinked: SCons walks the tree and a symlinked
# platform directory confuses its variant-dir handling.
echo "=== overlaying platform/wasmcart ==="
mkdir -p "$GODOT_SRC/platform/wasmcart"
cp -r "$HERE/platform/wasmcart/." "$GODOT_SRC/platform/wasmcart/"

# ── 3. Patch upstream ──────────────────────────────────────────────────
# Small and guarded by WASMCART_ENABLED, so it is a no-op for other
# platforms. Skipped when already applied, so reruns are safe.
PATCH="$HERE/patches/godot-4.8-wasmcart.patch"
if [ ! -f "$PATCH" ]; then
  echo "Missing $PATCH" >&2; exit 1
else
  if git -C "$GODOT_SRC" apply --check --reverse "$PATCH" 2>/dev/null; then
    echo "=== upstream patch already applied ==="
  else
    echo "=== applying upstream patch ==="
    git -C "$GODOT_SRC" apply "$PATCH"
  fi
fi

# ── 4. Build ───────────────────────────────────────────────────────────
# threads=no because a wasmcart cart does not get threads from the host.
echo "=== building (${JOBS} jobs) ==="
cd "$GODOT_SRC"
scons platform=wasmcart target=template_release production=yes disable_path_overrides=no threads=no lto=none -j"$JOBS"

OUT="$GODOT_SRC/bin/godot.wasmcart.template_release.wasm32.nothreads.wasm"
if [ ! -f "$OUT" ]; then
  echo "ERROR: build reported success but $OUT is missing." >&2
  exit 1
fi

echo ""
echo "=== done ==="
ls -la "$OUT" | awk '{printf "  %s  %.1f MB\n", $9, $5/1048576}'
echo ""
echo "Pack a game with it:"
echo "  cd ../wasmcart-godot-examples/hello_godot && bash pack.sh"
