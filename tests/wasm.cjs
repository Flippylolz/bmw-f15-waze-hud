// Compare the actual WebAssembly image processor with the tested native
// output. This test passes real RGBA pixels, without any DOM implementation.
'use strict';
const fs = require('node:fs');
const assert = require('node:assert/strict');
const bytes = fs.readFileSync('build/cockpit.wasm');
const mod = new WebAssembly.Module(bytes);
assert.deepEqual(WebAssembly.Module.imports(mod), []);
const api = new WebAssembly.Instance(mod, {}).exports;
assert.deepEqual(Object.keys(api).sort(), [
  'dropFrame','frameInput','input','memory','processFrame','send'
]);
function rgba(buffer) {
  for (let i=0;i<buffer.length;i+=4) {
    const blue=buffer[i]; buffer[i]=buffer[i+2]; buffer[i+2]=blue;
  }
  return buffer;
}
const source = new Uint8Array(api.memory.buffer,api.frameInput(),288*150*4);
for (const name of ['approach','near','turn','next','empty']) {
  source.set(rgba(fs.readFileSync('fixtures/'+name+'.bgra')));
  const result = api.processFrame(source.length);
  assert.equal(Boolean(result),name!=='empty');
  const actual = result ? Buffer.from(api.memory.buffer,result,286*150*4) : Buffer.alloc(286*150*4);
  const expected = rgba(fs.readFileSync('build/frames/'+name+'.bgra'));
  assert.ok(actual.equals(expected),'WebAssembly mismatch for '+name);
  api.dropFrame();
  assert.ok(source.every(byte=>byte===0));
}
// Compare the same cut-through failure as the native conversion test. A
// rejected imported frame must leave no readable bytes in the working area.
for (const name of ['approach','near','turn','next']) {
  const image = rgba(fs.readFileSync('fixtures/'+name+'.bgra'));
  for (const row of [30,33,36]) {
    source.set(image);
    source.fill(255,row*288*4,(row+1)*288*4);
    assert.equal(api.processFrame(source.length),0,'partial card '+name+' row '+row);
    assert.ok(source.every(byte=>byte===0));
  }
}
for (const length of [-1,0,1,source.length-1,source.length+1]) {
  source.fill(255);
  assert.equal(api.processFrame(length),0);
  assert.ok(source.every(byte=>byte===0));
}
console.log('WebAssembly and native HUD buffers match for all five frames. No host imports.');
