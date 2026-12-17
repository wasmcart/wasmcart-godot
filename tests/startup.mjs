// Probe the real /game.pck path up to the first GL request. This catches
// release templates that reject --main-pack before the display is created.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { randomFillSync } from 'node:crypto';

const [wasm, pack] = process.argv.slice(2);
const pck = readFileSync(pack);
const module = new WebAssembly.Module(readFileSync(wasm));
const imports = { env: {}, wasi_snapshot_preview1: {} };
const reachedGL = new Error('GL requested');
for (const { module: ns, name } of WebAssembly.Module.imports(module)) {
  imports[ns][name] = () => {
    if (name.startsWith('gl')) throw reachedGL;
    return 0;
  };
}

let output = '';
let loaded = false;
const memory = () => Buffer.from(api.memory.buffer);
Object.assign(imports.env, {
  wc_asset_size: () => pck.length,
  wc_load_asset(name, len, dest, size) {
    assert.equal(memory().toString('utf8', name, name + len), 'game.pck');
    assert.equal(size, pck.length);
    loaded = true;
    return pck.copy(memory(), dest);
  },
});
Object.assign(imports.wasi_snapshot_preview1, {
  random_get(ptr, len) { randomFillSync(memory(), ptr, len); return 0; },
  proc_exit(code) { throw new Error('Exited ' + code + '\n' + output); },
  fd_write(fd, vec, count, written) {
    const buf = memory();
    let total = 0;
    for (let i = 0; i < count; i++, vec += 8) {
      const pos = buf.readUInt32LE(vec);
      const len = buf.readUInt32LE(vec + 4);
      output += buf.toString('utf8', pos, pos + len);
      total += len;
    }
    buf.writeUInt32LE(total, written);
    return 0;
  },
});

const api = new WebAssembly.Instance(module, imports).exports;
api._initialize();
api.wc_get_info();
api.wc_init();
try {
  api.wc_render();
  assert.fail('Startup stopped before GL initialization\n' + output);
} catch (err) {
  if (err !== reachedGL) throw err;
}
assert.ok(loaded);
console.log('Mounted game.pck and reached GL initialization');
