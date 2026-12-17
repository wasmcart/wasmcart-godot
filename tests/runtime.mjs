// ABI smoke check only. No engine startup or rendering occurs here.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const path = process.argv[2] ?? 'godot/bin/godot.wasmcart.template_release.wasm32.nothreads.wasm';
const module = new WebAssembly.Module(readFileSync(path));
const imports = { env: {}, wasi_snapshot_preview1: {} };
for (const { module: ns, name, kind } of WebAssembly.Module.imports(module)) {
  assert.equal(kind, 'function');
  if (ns === 'env') {
    assert.match(name, /^(gl[A-Z]|wc_|__syscall_|emscripten_notify_memory_growth$|getaddrinfo$|getnameinfo$)/);
  }
  imports[ns][name] = () => { throw new Error('Unexpected call during metadata read: ' + name); };
}
for (const name of ['asset_size', 'load_asset', 'action_set_add', 'action_add', 'action_digital',
  'action_origin', 'action_glyph', 'input_revision', 'input_device']) {
  assert.ok(imports.env['wc_' + name], name);
}
const api = new WebAssembly.Instance(module, imports).exports;
assert.equal(typeof api.wc_init, 'function');
assert.equal(typeof api.wc_render, 'function');
const info = new Uint32Array(api.memory.buffer, api.wc_get_info(), 18);
assert.deepEqual([...info.slice(0, 4)], [4, 640, 480, 0]);
for (const i of [4, 5, 6, 7, 10, 11]) assert.ok(info[i], 'Missing ABI field ' + i);
assert.deepEqual([...info.slice(14)], [0, 0, 1, 0]);
// GL queries return strings in guest allocations. A malloc export alone
// is insufficient on current hosts.
for (const align of [1, 4, 8, 16, 256]) {
  const ptr = api.wc_alloc(33, align);
  assert.ok(ptr);
  assert.equal(ptr % align, 0);
  new Uint8Array(api.memory.buffer, ptr, 33).fill(0x5a);
  api.wc_free(ptr);
}
assert.equal(api.wc_alloc(1, 7), 0);
assert.equal(api.wc_alloc(0xffffffff, 16), 0);
api.wc_free(0);
console.log('ABI v4 metadata, allocator and imports passed');
