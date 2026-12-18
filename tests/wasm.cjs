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
  'clipHud','clipInput','clipSource','dropFrame','frameInput','input','memory',
  'processClipFrame','processFrame','send','vehicleEvent','vehicleRoutes'
]);
function response(ptr) {
  assert.ok(ptr);
  const data=Buffer.from(api.memory.buffer);
  const end=data.indexOf(0,ptr);
  assert.ok(end>ptr && end-ptr<2048);
  return JSON.parse(data.toString('utf8',ptr,end));
}
const menu=response(api.vehicleRoutes());
assert.deepEqual(menu.map(item=>[item.key,item.app,item.state,item.model]),[
  ['waze',0,105,54],['map',111,100,50],['flap',111,102,51],
  ['sound',111,103,52],['burble',111,104,53],['codes',102,101,80]
]);
for (const [index,route] of menu.entries()) {
  const id=index+1;
  assert.equal(route.feature,id);
  assert.equal(route.weight,230+index);
  for (const [i,lang] of ['en','ru'].entries()) {
    const xml=fs.readFileSync('hmi/my-vehicle/'+lang+'/'+route.key+'.xml','utf8');
    assert.ok(xml.includes('applicationWeight="'+route.weight+'" text="'+route.title[i]+'"'));
    assert.ok(xml.includes('target="'+route.state+'"'));
    assert.ok(xml.includes('model="'+route.model+'"'));
  }
  const show=response(api.vehicleEvent(id,10,100));
  assert.ok(show[route.model] && show.reads===0);
  for (const action of [21,22,24,25,26,27,28,30,31,32,33,42,0xffff_ffff])
    assert.equal(api.vehicleEvent(id,action,100),0);
  if (id===1) {
    assert.equal(show[54],'Waze guidance active');
    assert.equal(show.remaining,1100);
    assert.equal(response(api.vehicleEvent(id,11,1200))[54],'No verified guidance');
    response(api.vehicleEvent(id,0,1300));
    assert.equal(response(api.vehicleEvent(id,10,1301))[54],'No verified guidance');
  } else if (id===6) {
    assert.equal(api.vehicleEvent(id,29,101),0);
    assert.equal(response(api.vehicleEvent(id,23,102))[81],'A00100 Stored');
    const more=response(api.vehicleEvent(id,29,103));
    assert.equal(more[81],'A00500 Stored');
    assert.equal(more[82],'');
    assert.equal(more.reads,1);
  } else {
    assert.equal(show[route.model],'Unknown');
    const current=response(api.vehicleEvent(id,41,101));
    assert.equal(current.reads,1);
    assert.notEqual(current[route.model],'Unknown');
    assert.equal(response(api.vehicleEvent(id,11,2101))[route.model],'Unknown');
  }
  assert.deepEqual(response(api.vehicleEvent(id,0,3000)),{});
  for (const action of [11,23,29,41]) assert.equal(api.vehicleEvent(id,action,3001),0);
}
console.log('Verified the six XML routes and read-only My Vehicle callbacks in WebAssembly.');
response(api.send(9,0,4000));
response(api.vehicleEvent(2,10,4001));
assert.equal(response(api.vehicleEvent(2,41,4002))[50],'Map 1');
response(api.send(9,0,4003));
assert.equal(api.vehicleEvent(2,41,4004),0);
response(api.vehicleEvent(2,10,4005));
assert.equal(response(api.vehicleEvent(2,41,4006))[50],'Map 1');
response(api.vehicleEvent(2,0,4007));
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

// Seek ahead, back and across blank frames. Verify the entire uncropped
// source independently, then compare the I420 HUD with the RGBA entry point.
const memory=Buffer.from(api.memory.buffer);
const plane=288*150, frame=plane*3/2;
const marker=Buffer.from(Array.from({length:42},(_,i)=>145+i));
const converted=Buffer.from(Array.from(marker).flatMap(y=>[y,y,y,255]));
const offset=288*15+102;
function gone() {
  assert.equal(api.clipSource(),0);
  assert.equal(api.clipHud(),0);
  // Search all linear memory including the session's private crop.
  assert.equal(memory.indexOf(marker),-1);
  assert.equal(memory.indexOf(converted),-1);
}
function input() {
  const raw=Buffer.from(api.memory.buffer,api.clipInput(),frame);
  gone();
  assert.ok(raw.every(x=>x===0));
  return raw;
}
for (const name of ['near','empty','next','turn','approach','near']) {
  const raw=input();
  const fixture=fs.readFileSync('fixtures/'+name+'.bgra');
  raw.fill(128);
  const expected=Buffer.alloc(plane*4);
  for (let i=0;i<plane;i++) raw[i]=fixture[4*i+1];
  if (name==='near') raw.set(marker,offset);
  // Chroma offsets U=+3, V=-6 give (-9,+4,+5) with the pinned full-range
  // integer conversion. Saturation and both source edges are checked too.
  const coloured=name==='turn';
  if (coloured) {
    raw.fill(131,plane,plane+plane/4);
    raw.fill(122,plane+plane/4);
  }
  for (let i=0;i<plane;i++) {
    const y=raw[i];
    expected[i*4]=coloured ? Math.max(0,y-9) : y;
    expected[i*4+1]=coloured ? Math.min(255,y+4) : y;
    expected[i*4+2]=coloured ? Math.min(255,y+5) : y;
    expected[i*4+3]=255;
  }
  const visible=name!=='empty';
  assert.equal(api.processClipFrame(frame),visible ? 1 : 2);
  assert.ok(raw.every(x=>x===0));
  assert.ok(api.clipSource());
  const preview=Buffer.from(api.memory.buffer,api.clipSource(),expected.length);
  assert.ok(preview.equals(expected));
  assert.equal(Boolean(api.clipHud()),visible);
  const hud=visible ? Buffer.from(api.memory.buffer,api.clipHud(),286*150*4) : null;
  const snapshot=hud && Buffer.from(hud);
  if (name==='near') assert.ok(memory.includes(converted));
  if (name==='near' || !visible) {
    api.dropFrame();
    gone();
  }
  assert.equal(api.frameInput(),source.byteOffset);
  gone();
  assert.ok(preview.every(x=>x===0) && (!hud || hud.every(x=>x===0)));
  source.set(expected);
  const png=api.processFrame(source.length);
  assert.equal(Boolean(png),visible);
  if (visible) assert.ok(snapshot.equals(Buffer.from(api.memory.buffer,png,snapshot.length)));
  api.dropFrame();
  gone();
}
for (const n of [-1,0,1,frame-1,frame+1,source.length]) {
  const raw=input();
  raw.set(marker,offset);
  assert.equal(api.processClipFrame(n),0);
  assert.ok(raw.every(x=>x===0));
  gone();
}
const hard=input();
hard.fill(128,88*288);
for (let y=1;y<88;y++) for (let x=60;x<222;x++) hard[288*y+x]=x;
hard.set(marker,offset);
assert.equal(api.processClipFrame(frame),3);
assert.ok(hard.every(x=>x===0));
gone();
assert.equal(api.processClipFrame(frame),0);
const cancelled=input();
cancelled.set(marker,offset);
api.dropFrame();
gone();
console.log('WebAssembly matched native PNGs and I420 previews, seeks and erasure checks. No host imports.');
