// Run the generated cockpit script and its real embedded WebAssembly module.
// Browser DOM, storage, clipboard and monotonic clock are test doubles.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const zlib = require('node:zlib');
const path = require('node:path');
const { test, after, beforeEach } = require('node:test');
const script = path.resolve('build/cockpit_script.js');
const html = fs.readFileSync(path.resolve('docs/cockpit.html'),'utf8');
const frames = JSON.parse(fs.readFileSync('docs/preview.html','utf8').split('const frames = ')[1].split(';\n')[0]);
const saved = { performance:global.performance, WebAssembly:global.WebAssembly,
  ImageData:global.ImageData, createImageBitmap:global.createImageBitmap, window:global.window };
const controls = new Map();
const events = {};
const el = id => {
  assert.ok(controls.has(id), 'Missing element '+id);
  return controls.get(id);
};
let now = 5;

class Element {
  constructor(id='',tag='') {
    this.id = id;
    this.attrs = {};
    this.children = [];
    this.files = [];
    this.open = false;
    this.value = '';
    this.checked = false;
    this.textContent = '';
    this.hidden = /\shidden(?:\s|>)/.test(tag);
    this.disabled = /\sdisabled(?:\s|>)/.test(tag);
  }
  set width(width) { this.pixels = undefined; }
  getContext(kind) {
    assert.equal(kind,'2d');
    return {
      drawImage: bitmap => { this.pixels = bitmap.data.slice(); },
      getImageData: () => ({ data:this.pixels.slice() }),
      putImageData: image => { this.pixels = image.data; }
    };
  }
  append(...nodes) { this.children.push(...nodes); }
  replaceChildren(...nodes) { this.children = nodes; this.textContent=''; }
  select() { this.selected = true; }
  contains(item) {
    assert.equal(this.id,'recovery');
    return ['report-json','select-json','copy-json','save-json','delete-json'].includes(item.id);
  }
  removeAttribute(name) { delete this.attrs[name]; delete this[name]; }
  setAttribute(name,value) { this.attrs[name] = value; }
  closest(selector) {
    assert.equal(selector,'[hidden]');
    if (this.id==='repair' || this.id==='arm') return el('review').hidden;
    if (this.id==='download') return el('archive-panel').hidden;
    return this.hidden;
  }
  focus() { global.document.activeElement = this; if(this.onfocus) this.onfocus(); }
  showModal() {
    assert.equal(this.open,false);
    this.origin = global.document.activeElement;
    this.open = true;
    el({ask:'cancel',reader:'input',photo:'close-png',options:'split-mode'}[this.id]).focus();
  }
  close() {
    assert.equal(this.open,true);
    this.open = false;
    this.origin.focus();
  }
  click() {
    if (this.disabled) return;
    this.focus();
    if (this.id==='picker' || this.id==='clip-picker') this.chosen = true;
    else if (this.id==='repair') {
      this.checked = !this.checked;
      this.onchange();
    } else {
      return this.onclick();
    }
  }
}

// The repository's fixture PNGs use one RGB8, non-interlaced, unfiltered
// data chunk. Inflate their real pixels for our browser decode double.
function fixture(png) {
  const width = png.readUInt32BE(16);
  assert.ok(width===288 || width===286);
  assert.equal(png.readUInt32BE(20),150);
  assert.equal(png[24],8);
  assert.equal(png[25],2);
  assert.equal(png.toString('ascii',37,41),'IDAT');
  const raw = zlib.inflateSync(png.subarray(41,41+png.readUInt32BE(33)));
  assert.equal(raw.length,(3*width+1)*150);
  const rgba = new Uint8ClampedArray(width*150*4);
  let i=0, p=0;
  for (let y=0;y<150;y++) {
    assert.equal(raw[i++],0);
    for (let x=0;x<width;x++) {
      rgba[p++]=raw[i++]; rgba[p++]=raw[i++]; rgba[p++]=raw[i++]; rgba[p++]=255;
    }
  }
  return rgba;
}
const png = uri => Buffer.from(uri.split(',')[1],'base64');
const sample = png(frames[0].input);
let decodes, closed;
function bitmap(data) {
  return { width:288, height:150, data, close() { ++closed; } };
}
async function decode(blob) {
  ++decodes;
  assert.equal(blob.type,'image/png');
  return bitmap(fixture(Buffer.from(await blob.arrayBuffer())));
}
function pick(...files) {
  const input = el('picker');
  input.files = files;
  input.value = 'local';
  return input.onchange();
}
function upload(bytes=sample) {
  el('open-png').click();
  assert.equal(el('photo').open,true);
  return pick(new Blob([bytes]));
}
function key(name, attrs={}) {
  let handled = false;
  events.keydown({ key:name, ...attrs, preventDefault() { handled = true; } });
  // Enter on a focused button is standard browser behavior.
  if (!handled && name==='Enter') global.document.activeElement.click();
  return handled;
}
function escape(id) {
  let handled = false;
  el(id).oncancel({ preventDefault() { handled = true; } });
  assert.equal(handled,true);
  assert.equal(el(id).open,false);
}
function scenario(n) {
  el('scenario').value = String(n);
  el('scenario').onchange();
}
function load() {
  delete require.cache[script];
  require(script);
}
function paste(report) {
  el('paste').click();
  el('input').value = report;
  el('import').click();
}
function arm() {
  el('repair').click();
  el('arm').click();
  assert.equal(el('ask').open,true);
  assert.match(el('before').textContent,/P0301/);
}
function count(n) {
  assert.equal(el('entries').children.length,n);
  assert.equal(el('empty').hidden,n>0);
}

const reportKey='f15.cockpit.recovery.v1';
const privateMarker='PRIVATE-VIN-1234567';
const localURL='file:///synthetic-session/'+privateMarker+'/cockpit.html';
let storage, writes, clipboardText, reloads;
function mount() {
  controls.clear();
  for (const [tag,id] of html.matchAll(/<[^<>]*\sid="([^"]+)"[^<>]*>/g)) {
    assert.equal(controls.has(id),false,'Duplicate ID '+id);
    controls.set(id,new Element(id,tag));
  }
  global.document = {
    hidden:false,
    activeElement:new Element(),
    createElement() { return new Element(); },
    getElementById:el,
    addEventListener(name,fn) { events[name]=fn; }
  };
  global.performance = { now: () => now };
  global.window = {
    addEventListener(name,fn) { events[name]=fn; },
    setInterval(fn,ms) { assert.equal(ms,15000); events.tick=fn; return 42; },
    clearInterval(id) { assert.equal(id,42); delete events.tick; },
    setTimeout(fn,ms) {
      assert.ok(ms===1205 || ms===1210 || ms===2010);
      events.expiry={fn,ms};
      return events.expiry;
    },
    clearTimeout(id) { assert.equal(id,events.expiry); delete events.expiry; },
    location:{href:localURL,protocol:'file:',hash:'#waze',reload(){ ++reloads; }},
    navigator:{clipboard:{ async writeText(text) { clipboardText=text; } }},
    localStorage:{
      getItem(key) { return storage.get(key) ?? null; },
      setItem(key,value) { ++writes; storage.set(key,value); },
      removeItem(key) { storage.delete(key); }
    }
  };
  decodes = closed = 0;
  global.createImageBitmap = decode;
  global.ImageData = class {
    constructor(data,w,h) {
      assert.ok(w===286 || w===288);
      assert.equal(h,150);
      assert.equal(data.length,w*h*4);
      this.data = data;
    }
  };
  load();
  assert.equal(el('deck').hidden,false);
  assert.equal(el('unavailable').hidden,true);
}
beforeEach(() => {
  now=5;
  delete events.expiry;
  storage=new Map();
  writes=reloads=0;
  clipboardText='';
  mount();
});
after(() => {
  global.performance = saved.performance;
  global.WebAssembly = saved.WebAssembly;
  global.window = saved.window;
  global.ImageData = saved.ImageData;
  global.createImageBitmap = saved.createImageBitmap;
  delete global.document;
});

test('Hosted visitors can save a clean copy. Local files need no web navigation.', () => {
  const visibility = hosted => {
    assert.equal(el('offline-tag').hidden,hosted);
    for (const id of ['save-offline','project-links','demo-badge']) assert.equal(el(id).hidden,!hosted);
  };
  visibility(false);
  assert.match(html,/<a id="save-offline" href="\.\/cockpit\.html" download="BMW-F15-Cockpit\.html" hidden>/);
  const worksheet = fs.readFileSync('docs/parked.html').toString('base64');
  assert(html.includes('<a id="parked" href="data:text/html;charset=utf-8;base64,'+worksheet+'" download="BMW-F15-Parked.html">'));
  assert.match(html,/default-src 'none'/);
  assert.doesNotMatch(html,/<(?:script|iframe|img|audio|video|source)\b[^>]*\ssrc=['"](?:https?:)?\/\//i);
  for (const protocol of ['https:','http:','file:']) {
    window.location.protocol = protocol;
    load();
    visibility(protocol!=='file:');
  }
  assert.equal(writes,0);
});

test('ID6 tiles follow the current results without reading anything or exposing a private report', () => {
  const active = n => {
    assert.equal(document.activeElement,el('tile-'+n));
    for(let i=0;i<3;i++) assert.equal(el('tile-'+i).attrs['data-active'],String(i===n));
  };
  assert.equal(el('home').hidden,true);
  assert.equal(el('turn-shortcut').hidden,true);
  el('nav-home').click();
  el('bmw-shortcuts').click();
  assert.equal(el('home').hidden,false);
  assert.equal(el('nav-home').attrs['aria-current'],'page');
  active(0);
  events.tick();
  assert.match(el('clock').textContent,/^\d\d:\d\d$/);
  assert.equal(el('tile-map').src,frames[0].input);
  assert.equal(el('tile-guide').textContent,'Turn right in 450 m');
  assert.equal(el('tile-count').textContent,'Not read');
  assert.equal(el('tile-quality').textContent,'Engine diagnostics');
  key('ArrowLeft');
  active(2);
  key('ArrowUp');
  active(1);
  key('Enter');
  assert.equal(el('controls').hidden,false);
  assert.equal(el('turn-shortcut').hidden,false);
  assert.equal(el('tile-slot').textContent,el('map').textContent);
  el('choice7').click();
  assert.equal(key('Escape'),false);
  assert.equal(el('ask').open,true);
  el('confirm').click();
  assert.equal(el('tile-slot').textContent,'Map 4');
  assert.equal(el('slot-hand').attrs.transform,'rotate(75 180 143)');
  el('back-1').click();
  active(1);
  key('ArrowRight');
  active(2);
  key('Enter');
  assert.equal(el('tile-count').textContent,'Not read');
  el('read').click();
  assert.equal(el('tile-quality').textContent,'3 codes · Complete');
  paste('Engine: 1 code\n123456  status 08\n');
  assert.equal(key('Escape'),true);
  active(2);
  assert.equal(el('tile-count').textContent,'Local report');
  assert.equal(el('tile-quality').textContent,'Read-only');
  el('tile-0').click();
  el('frame3').click();
  el('nav-faults').click();
  assert.equal(el('shortcut-icon').attrs.href,'#left');
  assert.equal(el('shortcut-direction').textContent,'Turn left in 180 m');
  assert.equal(el('shortcut-street').textContent,'Żurawia');
  el('turn-shortcut').click();
  assert.equal(el('navigation').hidden,false);
  assert.equal(el('projection').src,frames[3].output);
  el('takeover').click();
  el('nav-bm3').click();
  assert.equal(el('turn-shortcut').hidden,true);
  assert.equal(el('tile-guide').textContent,'Factory navigation');
  assert.equal(el('tile-map').src,frames[4].input);
  el('nav-waze').click();
  el('takeover').click();
  assert.equal(el('tile-map').src,frames[4].input);
  el('nav-faults').click();
  assert.equal(el('turn-shortcut').hidden,true);
  scenario(3);
  assert.equal(el('tile-slot').textContent,'Map unknown');
  assert.equal(el('slot-hand').attrs.visibility,'hidden');
  assert.equal(el('menu-mode').textContent,'No response');
  assert.equal(writes,0);
});

test('The default BMW menu shows both pages in order, and all six tiles open', () => {
  const tiles = ['media','vehicle','connected','phone','maps','notices'];
  const first = tiles.slice(0,3), last = tiles.slice(3);
  const check = (set,active) => {
    assert.equal(el('bmw-menu').hidden,false);
    assert.deepEqual(tiles.filter(t=>!el('bmw-'+t).hidden),set);
    assert.equal(el('bmw-first').attrs['aria-pressed'],String(set===first));
    assert.equal(el('bmw-last').attrs['aria-pressed'],String(set===last));
    assert.equal(el('bmw-previous').hidden,set===first);
    assert.equal(el('bmw-next').hidden,set===last);
    assert.equal(document.activeElement,el('bmw-'+active));
    for (const t of tiles) assert.equal(el('bmw-'+t).attrs['data-active'],String(active===t));
  };
  window.location.hash='';
  load();
  check(first,'vehicle');
  assert.equal(el('bmw-language').value,'en');
  assert.equal(el('home').attrs.lang,'en');
  assert.match(el('bmw-day').textContent,/^\d{1,2}$/);
  assert.match(el('bmw-year').textContent,/^\d{4}$/);
  assert.equal(el('cap-vehicle').textContent,'My Vehicle');
  assert.match(el('bmw-hint').textContent,/My Vehicle/);
  key('ArrowLeft');
  check(first,'media');
  key('Enter');
  assert.equal(el('bmw-details').hidden,false);
  assert.equal(el('detail-heading').textContent,'No active media source.');
  key('ArrowUp');
  assert.equal(document.activeElement,el('bmw-back'));
  key('Escape');
  key('ArrowLeft');
  check(last,'notices');
  key('Enter');
  assert.equal(el('detail-heading').textContent,'No notifications');
  assert.equal(el('phone-carplay').hidden,true);
  el('bmw-back').click();
  key('ArrowRight');
  check(first,'media');
  el('bmw-connected').onclick(); // Pointer without a focus event.
  assert.equal(el('detail-heading').textContent,'ConnectedDrive');
  el('bmw-back').click();
  check(first,'connected');
  key('ArrowRight');
  check(last,'phone');
  key('Enter');
  assert.equal(el('phone-carplay').hidden,false);
  key('ArrowDown');
  assert.equal(document.activeElement,el('phone-carplay'));
  key('Enter');
  assert.equal(el('navigation').hidden,false);
  el('back-0').click();
  check(last,'phone');
  el('bmw-previous').click();
  check(first,'vehicle');
  el('bmw-last').click();
  check(last,'phone');
  el('bmw-first').click();
  check(first,'vehicle');
  key('Escape');
  check(first,'vehicle');
  el('bmw-shortcuts').click();
  key('Escape');
  check(first,'vehicle');
  assert.equal(writes,0);
});

test('Browsing the BMW menu and map preserves the active Waze turn and returns to the correct tile', () => {
  const active = id => assert.equal(document.activeElement,el(id));
  el('frame3').click();
  el('nav-home').click();
  el('bmw-shortcuts').click();
  el('sort-tiles').click();
  assert.equal(el('open-bmw').hidden,true);
  el('sort-tiles').click();
  assert.equal(el('open-bmw').hidden,false);
  el('open-bmw').click();
  active('bmw-vehicle');
  assert.equal(el('app-menu').hidden,true);
  assert.equal(el('bmw-menu').hidden,false);
  assert.equal(el('bmw-waze-state').textContent,'Turn left in 180 m');
  assert.equal(el('bmw-waze-art').src,frames[3].input);
  assert.equal(el('bmw-back').hidden,true);
  key('Enter');
  active('vehicle-status');
  key('Enter');
  assert.equal(el('bmw-status').hidden,false);
  assert.equal(el('bmw-samples').hidden,false);
  assert.equal(el('bmw-back').attrs['aria-label'],'Back to My Vehicle');
  key('ArrowUp');
  active('bmw-back');
  key('Escape');
  active('vehicle-status');
  assert.equal(el('bmw-back').attrs['aria-label'],'Back to BMW menu');
  key('Escape');
  active('bmw-vehicle');
  el('bmw-next').click();
  key('ArrowRight');
  active('bmw-maps');
  key('Enter');
  active('bmw-back');
  assert.equal(el('bmw-navigation').hidden,false);
  assert.match(el('bmw-info').textContent,/keeps your Waze turn/);
  assert.equal(el('bmw-route').attrs.visibility,'hidden');
  key('ArrowLeft');
  active('bmw-guide');
  key('ArrowRight');
  active('bmw-back');
  key('Enter');
  active('bmw-maps');
  el('bmw-carplay').click();
  active('nav-waze');
  assert.equal(el('navigation').hidden,false);
  assert.equal(el('projection').src,frames[3].output);
  assert.equal(el('takeover').attrs['aria-checked'],'false');
  assert.equal(el('tile-count').textContent,'Not read');
  el('nav-home').click();
  active('bmw-maps');
  assert.equal(writes,0);
});

test('Factory view preserves eight rows, both labels and the two overlapping six-row views', () => {
  const rows = ['settings','idrive','contents','profiles','status','technology','driving','manual'];
  const en = ["Vehicle settings","iDrive settings","Main menu contents","Driver profiles","Vehicle status","Technology in action","Driving information","Owner's Manual"];
  const ru = ["Автомобильные настройки","Настройки iDrive","Содержание главного меню","Водительские профили","Состояние автомобиля","Техника в работе","Информация по движению","Руководство по эксплуатации"];
  const added = ['waze','map','flap','sound','burble','codes'];
  window.location.hash='#factory';
  events.hashchange();
  const active = name => assert.equal(document.activeElement,el('vehicle-'+name));
  assert.equal(el('mode-factory').attrs['aria-pressed'],'true');
  assert.equal(el('value-status').hidden,true);
  assert.equal(el('vehicle-jump').hidden,true);
  el('vehicle-jump').onclick();
  assert.match(el('bmw-hint').textContent,/Eight BMW rows/);
  active('settings');
  for (const name of added) {
    assert(el('vehicle-'+name).hidden);
    el('vehicle-'+name).onclick();
    active('settings');
    assert.equal(el('bmw-features').hidden,false);
  }
  for (const [lang,labels] of [['ru',ru],['en',en]]) {
    select('bmw-language',lang);
    assert.deepEqual(rows.slice(0,6).map(k=>el('feature-'+k).textContent),labels.slice(0,6));
    assert.deepEqual(rows.slice(-6).map(k=>el('feature-'+k).textContent),labels.slice(-6));
    key('Home');
    rows.forEach((name,i)=>{
      active(name);
      assert.equal(el('vehicle-position').textContent,(i+1)+' / 8');
      key('Enter');
      if(name==='status') {
        assert(!el('bmw-status').hidden);
        key('Escape');
      }
      assert(!el('bmw-features').hidden);
      assert.equal(el('vehicle-title').textContent,labels[i]);
      active(name);
      key('ArrowDown');
    });
    active('settings');
    el('vehicle-up').click();
    active('manual');
    el('vehicle-down').click();
    active('settings');
    key('End');
    active('manual');
  }
  el('vehicle-home').click();
  assert.equal(document.activeElement,el('bmw-vehicle'));
  key('Enter');
  active('settings');
  el('mode-prototype').click();
  active('settings');
  assert.equal(el('vehicle-position').textContent,'1 / 14');
  assert.equal(el('vehicle-jump').hidden,false);
  el('vehicle-waze').offsetTop=5*48;
  el('vehicle-jump').click();
  active('waze');
  assert.equal(el('vehicle-list').scrollTop,5*48);
  el('vehicle-contents').click();
  active('contents');
  assert.equal(el('bmw-entry').hidden,true);
  key('ArrowDown');key('ArrowDown');
  active('status');
  for(const name of added) {
    key('ArrowDown');
    active(name);
  }
  key('ArrowDown');
  active('technology');
  key('ArrowUp');
  active('codes');
  el('mode-factory').click();
  active('status');
  assert.equal(el('vehicle-position').textContent,'5 / 8');
  key('ArrowDown');
  active('technology');
  el('mode-demo').click();
  active('technology');
  assert.equal(el('vehicle-position').textContent,'12 / 14');
  el('vehicle-jump').click();
  active('waze');
  assert.equal(el('vehicle-position').textContent,'6 / 14');
  assert.equal(writes,0);
});

test('My Vehicle opens every feature without sending a command and Back restores the exact row', () => {
  window.location.hash='#vehicle';
  events.hashchange();
  assert.equal(el('bmw-features').hidden,false);
  assert.equal(el('menu-title').textContent,'My Vehicle');
  assert.equal(document.activeElement,el('vehicle-status'));
  const items = ['waze','map','flap','sound','burble','codes'];
  const targets = ['nav-waze','row-map','row-flap','row-sound','row-burble','nav-faults'];
  const values = () => ['map','flap','sound','burble','tile-count'].map(id=>el(id).textContent);
  const initial = values();
  key('ArrowUp');
  assert.equal(document.activeElement,el('vehicle-profiles'));
  key('ArrowDown');
  for(const [i,name] of items.entries()) {
    key('ArrowDown');
    const row=el('vehicle-'+name);
    assert.equal(document.activeElement,row);
    assert.equal(el('vehicle-title').textContent,el('feature-'+name).textContent);
    assert.equal(el('vehicle-render').hidden,i===0);
    assert.equal(el('bmw-waze-art').hidden,i!==0);
    key('Enter');
    assert.equal(document.activeElement,el(targets[i]));
    const group=i===0 ? 0 : (i===5 ? 2 : 1);
    assert.equal(el('entry-'+group).hidden,false);
    assert.match(el('entry-'+group).textContent,/My Vehicle/);
    assert.equal(el('back-'+group).attrs['aria-label'],'Back to My Vehicle');
    assert.deepEqual(values(),initial);
    assert.equal(el('ask').open,false);
    assert.equal(el('entries').children.length,0);
    if(i%2) el('back-'+group).click();
    else key('Escape');
    assert.equal(document.activeElement,row);
    assert.equal(el('bmw-features').hidden,false);
  }
  el('vehicle-map').onpointermove({pointerType:'touch'});
  assert.equal(document.activeElement,el('vehicle-codes'));
  el('vehicle-map').onpointermove({pointerType:'mouse'});
  el('vehicle-map').onpointermove({pointerType:'mouse'});
  assert.equal(document.activeElement,el('vehicle-map'));
  key('Enter');
  el('choice7').click();
  assert.equal(el('ask').open,true);
  events.hashchange();
  assert.equal(el('bmw-features').hidden,true);
  assert.equal(el('ask').open,true);
  el('confirm').click();
  key('Escape');
  assert.equal(el('value-map').textContent,'Map 4');
  assert.equal(document.activeElement,el('vehicle-map'));
  el('vehicle-codes').click();
  el('read').click();
  key('Escape');
  assert.equal(el('value-codes').textContent,'Review');
  el('vehicle-codes').click();
  paste('Engine: 1 code\n123456  status 08\n');
  key('Escape');
  assert.equal(el('value-codes').textContent,'Local report');
  assert(!el('vehicle-description').textContent.includes('123456'));
  window.location.hash='#waze';
  events.hashchange();
  el('view-toggle').click();
  window.location.hash='#vehicle';
  events.hashchange();
  el('vehicle-waze').click();
  assert.equal(el('route-grid').attrs['data-view'],'driver');
  assert.equal(writes,0);
});

test('Waze rehearsal uses a separate simulator and clears at the exact deadline and BMW handoff', () => {
  el('frame0').click();
  window.location.hash='#rehearsal';
  events.hashchange();
  const slider=el('rehearsal-slider'), image=el('rehearsal-image');
  assert.equal(el('rehearsal').open,true);
  assert.equal(document.activeElement,slider);
  assert.equal(slider.max,'12');
  const times=[0,333,666,999,2198,2199,2333,2666,2800,3050,3333,3666];
  const remaining=[0,1200,0,1200,1,0,0,1200,0,0,0,1200];
  const displayed=[4,2,4,3,3,4,4,3,4,4,4,1];
  for (const [i,ms] of times.entries()) {
    assert.equal(slider.value,String(i+1));
    assert.equal(el('rehearsal-step').textContent,'Step '+(i+1)+' / 12');
    assert.equal(el('rehearsal-time').textContent,ms.toLocaleString('en')+' ms');
    assert.equal(el('rehearsal-life').value,remaining[i]);
    assert.equal(el('rehearsal-prev').disabled,i===0);
    assert.equal(el('rehearsal-next-label').textContent,i===11 ? 'Restart' : 'Next');
    const cue=remaining[i] ? remaining[i].toLocaleString('en')+' ms left' : i===8 ? 'BMW active' : 'HUD clear';
    assert.equal(el('rehearsal-state').textContent,cue);
    assert.equal(el('rehearsal-description').textContent,cue);
    assert(slider.attrs['aria-valuetext'].includes(cue));
    assert.equal(image.hidden,remaining[i]===0);
    assert.equal(image.src,frames[displayed[i]].output);
    assert.equal(el('projection').src,frames[0].output);
    assert.equal(el('tile-map').src,frames[0].input);
    assert.equal(el('takeover').attrs['aria-checked'],'false');
    el('rehearsal-next').click();
  }
  assert.equal(slider.value,'1');
  assert.equal(events.expiry,undefined);
  assert.equal(writes,0);
});

test('Rehearsal keeps time on translation, supports seeking both ways and resets independently', () => {
  el('nav-bm3').click();
  el('choice6').click();
  window.location.hash='#rehearsal';
  events.hashchange();
  assert.equal(el('rehearsal').open,false);
  assert.equal(el('ask').open,true);
  el('confirm').click();
  events.hashchange();
  const slider=el('rehearsal-slider'), details=el('rehearsal');
  assert.equal(el('navigation').hidden,false);
  assert.equal(details.open,true);
  assert.equal(key('ArrowRight'),false); // Browser range control owns this event.
  const seek=n=>{ slider.value=String(n); slider.oninput(); };
  seek(12);
  assert.equal(el('rehearsal-event').textContent,'Right in 250 m');
  el('rehearsal-prev').click();
  assert.equal(slider.value,'11');
  assert.equal(key('ArrowLeft'),true);
  assert.equal(document.activeElement,slider);
  assert.equal(slider.value,'10');
  seek(5);
  select('bmw-language','ru');
  assert.equal(details.attrs.lang,'ru');
  assert.equal(el('rehearsal-step').textContent,'Шаг 5 / 12');
  assert.equal(el('rehearsal-state').textContent,'Осталось 1 мс');
  assert.equal(el('rehearsal-image').src,frames[3].output);
  el('rehearsal-next').click();
  assert.equal(el('rehearsal-state').textContent,'Стрелки нет');
  for (const bad of [0,13,1.5,'bad']) seek(bad);
  assert.equal(el('rehearsal-step').textContent,'Шаг 6 / 12');
  details.open=false;
  details.ontoggle();
  seek(7);
  details.open=true;
  details.ontoggle();
  assert.equal(slider.value,'6');
  seek(9);
  assert.equal(el('rehearsal-state').textContent,'Ведение BMW');
  assert.equal(el('map').textContent,'Map 3');
  el('reset').click();
  assert.equal(slider.value,'1');
  assert.equal(el('rehearsal-image').hidden,true);
  assert.equal(writes,0);
});

test('A rehearsal link cannot restore factory-suppressed guidance or replace private input', async () => {
  const details=el('rehearsal');
  window.location.hash='#rehearsal';
  events.hashchange();
  el('rehearsal-next').click();
  el('takeover').click();
  events.hashchange();
  assert.ok(details.hidden && !details.open);
  assert.equal(el('projection').hidden,true);
  el('takeover').click();
  assert.ok(!details.hidden && !details.open);
  assert.equal(el('projection').hidden,true);
  details.open=true;
  details.ontoggle();
  assert.equal(el('rehearsal-slider').value,'1');
  await upload();
  events.hashchange();
  assert.ok(details.hidden && !details.open);
  assert.equal(el('local-source').hidden,false);
  el('open-png').click();
  await startClip(true);
  events.hashchange();
  assert.ok(details.hidden && !details.open);
  assert.equal(el('local-hud').hidden,true);
  assert.equal(el('frame-slider').value,'1');
  assert.equal(writes,0);
});

test('A failed rehearsal uses local recovery without recording the error message', () => {
  Object.defineProperty(el('rehearsal-life'),'value',{set(){ throw new RangeError(privateMarker); }});
  el('rehearsal').open=true;
  el('rehearsal').ontoggle();
  assert.equal(report().operation,'rehearsal');
  assert.equal(report().kind,'range');
  assert.equal(el('deck').hidden,true);
  assert.equal(writes,1);
});

test('Read-only mode uses the six descriptor targets with explicit reads, expiry and Back', () => {
  window.location.hash='#prototype';
  events.hashchange();
  assert.equal(el('mode-prototype').attrs['aria-pressed'],'true');
  assert.match(el('bmw-hint').textContent,/Six proposed features follow Vehicle status/);
  el('vehicle-status').click();
  assert.equal(el('bmw-status').hidden,false);
  key('Escape');
  assert.equal(document.activeElement,el('vehicle-status'));
  el('vehicle-waze').click();
  assert.equal(document.activeElement,el('bmw-back'));
  assert.ok(el('entry-refresh').hidden && el('entry-read').hidden);
  assert.equal(el('entry-model').textContent,'Waze guidance active');
  key('ArrowDown');
  assert.equal(document.activeElement,el('bmw-back'));
  now+=events.expiry.ms;
  events.expiry.fn();
  assert.equal(el('entry-model').textContent,'No verified guidance');
  key('Escape');
  el('vehicle-waze').click();
  assert.equal(el('entry-model').textContent,'No verified guidance');
  assert.equal(events.expiry,undefined);
  assert.equal(el('sample-source').hidden,false);
  el('sample-turn').click();
  assert.equal(el('entry-model').textContent,'Waze guidance active');
  now+=events.expiry.ms;
  events.expiry.fn();
  assert.equal(el('entry-model').textContent,'No verified guidance');
  key('Escape');
  for (const [view,label] of [['map','Map 1'],['flap','Auto'],['sound','Off'],['burble','Off']]) {
    const row=el('vehicle-'+view);
    assert.equal(row.attrs['aria-controls'],'bmw-entry');
    assert.equal(el('value-'+view).hidden,true);
    row.click();
    assert.equal(el('sample-source').hidden,true);
    assert.equal(el('bmw-entry').hidden,false);
    assert.equal(el('menu-title').textContent,el('feature-'+view).textContent);
    assert.equal(document.activeElement,el('entry-refresh'));
    assert.equal(el('entry-model').textContent,'Unknown');
    key('Enter');
    const previous=events.expiry;
    assert.equal(el('entry-model').textContent,label);
    key('Escape');
    assert.equal(el('entry-model').textContent,'');
    assert.equal(document.activeElement,row);
    assert.equal(events.expiry,undefined);
    key('Enter');
    assert.equal(el('entry-model').textContent,'Unknown');
    key('Enter');
    previous.fn();
    assert.equal(el('entry-model').textContent,label);
    now+=events.expiry.ms;
    events.expiry.fn();
    assert.equal(el('entry-model').textContent,'Unknown');
    key('Escape');
  }
  el('vehicle-codes').click();
  assert.ok(el('entry-list').hidden && el('entry-page').disabled);
  assert.equal(document.activeElement,el('entry-read'));
  assert.equal(el('entry-model').textContent,'Read engine codes');
  key('Enter');
  assert.equal(el('sample-code0').textContent,'A00100 Stored');
  assert.equal(el('sample-code3').textContent,'A00400 Stored');
  assert.ok(!el('entry-list').hidden && !el('entry-page').disabled);
  key('ArrowRight');
  assert.equal(document.activeElement,el('entry-page'));
  key('Enter');
  assert.equal(el('sample-code0').textContent,'A00500 Stored');
  assert.equal(el('sample-row1').hidden,true);
  assert.equal(el('sample-text1').textContent,'');
  select('bmw-language','ru');
  assert.equal(el('menu-title').textContent,'Ошибки двигателя');
  assert.equal(el('entry-page').textContent,'Следующая страница');
  assert.equal(el('sample-code0').textContent,'A00500 Stored');
  el('bmw-back').click();
  assert.equal(document.activeElement,el('vehicle-codes'));
  assert.equal(el('ask').open,false);
  assert.equal(el('entries').children.length,0);
  el('mode-demo').click();
  assert.equal(el('vehicle-codes').attrs['aria-controls'],'faults');
  el('vehicle-codes').click();
  assert.equal(el('faults').hidden,false);
  assert.equal(writes,0);
});

test('Leaving the read-only page cancels timers, sample results and hidden controls', () => {
  el('nav-home').click();
  el('bmw-vehicle').click();
  el('mode-prototype').click();
  el('vehicle-map').click();
  el('entry-refresh').click();
  scenario(3);
  assert.equal(events.expiry,undefined);
  assert.equal(el('bmw-entry').hidden,true);
  el('vehicle-map').click();
  el('entry-refresh').click();
  assert.equal(el('entry-model').textContent,'Unknown');
  document.hidden=true;
  events.visibilitychange();
  document.hidden=false;
  assert.equal(el('bmw-entry').hidden,true);
  el('vehicle-codes').click();
  el('entry-read').click();
  assert.equal(el('entry-page').disabled,true);
  assert.equal(el('entry-list').hidden,true);
  events.pagehide();
  assert.equal(el('bmw-entry').hidden,true);
  scenario(0);
  el('bmw-back').click();
  el('bmw-next').click();
  el('bmw-maps').click();
  el('bmw-guide').click();
  key('Escape');
  el('bmw-previous').click();
  el('bmw-vehicle').click();
  el('vehicle-waze').click();
  assert.equal(el('entry-model').textContent,'BMW navigation active');
  assert.equal(el('sample-turn').disabled,true);
  el('sample-turn').onclick();
  assert.equal(el('entry-model').textContent,'BMW navigation active');
  assert.equal(events.expiry,undefined);
  el('bmw-carplay').click();
  assert.equal(el('bmw-entry').hidden,true);
  assert.equal(writes,0);
});

test('Favorites inside the prototype never show a previously pasted demo report', () => {
  el('nav-faults').click();
  paste('Engine: 1 code\nAABC21  status 08\n');
  window.location.hash='#prototype';
  events.hashchange();
  key('7');
  assert.equal(el('faults').hidden,true);
  assert.equal(el('entry-model').textContent,'Read engine codes');
  el('entry-read').click();
  assert.equal(el('sample-code0').textContent,'A00100 Stored');
  key('7');
  assert.equal(el('entry-list').hidden,true);
  assert.equal(el('sample-code0').textContent,'');
  assert.equal(el('entries').children.length,1);
  for (const [shortcut,row] of [['1','waze'],['2','waze'],['3','map'],['4','flap'],['5','sound'],['6','burble']]) {
    key(shortcut);
    assert.equal(el('bmw-entry').hidden,false);
    assert.equal(el('menu-title').textContent,el('feature-'+row).textContent);
    assert.equal(el('controls').hidden,true);
  }
  key('Escape');
  assert.equal(document.activeElement,el('vehicle-burble'));
  assert.equal(writes,0);
});

test('An unexpected read-only callback rejection fails closed through recovery', () => {
  window.location.hash='#prototype';
  events.hashchange();
  el('vehicle-map').click();
  now-=1;
  el('entry-refresh').click();
  assert.equal(el('recovery').hidden,false);
  assert.equal(el('deck').hidden,true);
  assert.equal(writes,1);
});

test('Menu language covers both pages and detail views without resetting route or focus', () => {
  el('frame2').click();
  el('nav-home').click();
  el('bmw-language').focus();
  assert.equal(key('ArrowDown'),false);
  assert.equal(key('8'),false);
  select('bmw-language','ru');
  assert.equal(el('home').attrs.lang,'ru');
  assert.equal(el('cap-vehicle').textContent,'Мой автомобиль');
  assert.equal(el('cap-maps').textContent,'Навигация');
  assert.equal(el('cap-phone').textContent,'Коммуникация');
  assert.equal(el('cap-notices').textContent,'Уведомления');
  assert.equal(el('cap-media').textContent,'Медиа/Радио');
  el('bmw-vehicle').click();
  assert.equal(el('menu-title').textContent,'Мой автомобиль');
  assert.equal(el('feature-flap').textContent,'Заслонка выхлопа');
  assert.equal(el('value-flap').textContent,'Авто');
  assert.equal(el('bmw-waze-state').textContent,'Направо через 50 м');
  el('vehicle-status').click();
  scenario(3);
  assert.equal(el('trip-data').hidden,true);
  assert.equal(el('trip-missing').hidden,false);
  assert.equal(el('value-status').textContent,'—');
  assert.equal(el('bmw-unavailable').hidden,false);
  select('bmw-language','en');
  assert.equal(el('menu-title').textContent,'Vehicle status');
  assert.equal(el('bmw-unavailable').hidden,false);
  el('nav-home').click();
  el('bmw-next').click();
  el('bmw-notices').click();
  select('bmw-language','ru');
  assert.equal(el('detail-heading').textContent,'Нет уведомлений');
  key('Escape');
  assert.equal(document.activeElement,el('bmw-notices'));
  el('bmw-shortcuts').click();
  assert.equal(el('home').attrs.lang,'en');
  assert.equal(writes,0);
});

test('Swiping changes pages but taps, vertical movement, cancellation and multiple touches do not', () => {
  el('nav-home').click();
  const strip = el('bmw-strip');
  const a = {clientX:110,clientY:120};
  const start = (touches=[a])=>strip.ontouchstart({touches});
  const end = (clientX,clientY,cancelable=true) => {
    let blocked=false;
    strip.ontouchend({cancelable,changedTouches:[{clientX,clientY}],preventDefault(){blocked=true;}});
    return blocked;
  };
  start();
  assert.equal(end(80,125),false);
  start();
  assert.equal(end(190,20),false);
  start([a,a]);
  assert.equal(end(20,120),false);
  start();
  strip.ontouchcancel();
  assert.equal(end(20,120),false);
  assert.equal(el('bmw-phone').hidden,true);
  start();
  assert.equal(end(10,125,false),false);
  assert.equal(document.activeElement,el('bmw-phone'));
  el('bmw-previous').click();
  start();
  assert.equal(end(10,125),true);
  assert.equal(document.activeElement,el('bmw-phone'));
  start();
  assert.equal(end(185,118),true);
  assert.equal(document.activeElement,el('bmw-vehicle'));
  start();
  el('bmw-vehicle').click();
  assert.equal(end(10,120),false);
  assert.equal(el('bmw-menu').hidden,true);
  assert.equal(writes,0);
});
test('BMW guidance and the Waze screen share one takeover and stop cannot resume old pixels', () => {
  window.location.hash='#bmw';
  load();
  assert.equal(el('home').hidden,false);
  el('bmw-next').click();
  el('bmw-maps').click();
  key('ArrowRight');
  key('Enter');
  assert.equal(el('takeover').attrs['aria-checked'],'true');
  assert.equal(el('projection').hidden,true);
  assert.equal(el('bmw-route').attrs.visibility,'visible');
  assert.equal(el('bmw-waze-art').src,frames[4].input);
  assert.equal(el('bmw-waze-state').textContent,'Waze on standby');
  assert.equal(el('bmw-guide').textContent,'Stop BMW guidance');
  key('Escape');
  assert.equal(el('bmw-guidance').textContent,'Guidance active');
  el('bmw-carplay').click();
  assert.equal(el('frame2').disabled,true);
  assert.equal(el('projection').hidden,true);
  el('nav-home').click();
  el('bmw-maps').click();
  el('bmw-guide').click();
  assert.equal(el('bmw-waze-state').textContent,'No active route');
  assert.equal(el('bmw-guide').textContent,'Start BMW guidance');
  assert.equal(el('bmw-route').attrs.visibility,'hidden');
  assert.match(el('bmw-info').textContent,/No route/);
  key('1');
  assert.equal(el('projection').hidden,true);
  assert.equal(el('frame2').disabled,false);
  el('frame2').click();
  assert.equal(el('projection').src,frames[2].output);
  el('takeover').click();
  events.hashchange();
  assert.equal(el('bmw-route').attrs.visibility,'visible');
  el('bmw-first').click();
  el('bmw-vehicle').click();
  el('vehicle-status').click();
  scenario(3);
  assert.equal(el('bmw-samples').hidden,true);
  assert.equal(el('bmw-unavailable').hidden,false);
  scenario(0);
  assert.equal(el('bmw-samples').hidden,false);
  assert.equal(writes,0);
});

test('BMW links respect open dialogs and discard local frames before presenting the demo map', async () => {
  window.location.hash='#bmw';
  el('nav-bm3').click();
  el('choice7').click();
  events.hashchange();
  assert.equal(el('ask').open,true);
  assert.equal(el('home').hidden,true);
  el('cancel').click();
  el('nav-waze').click();
  await upload(png(frames[3].input));
  assert.ok(el('local-source').pixels);
  events.hashchange();
  assert.equal(el('bmw-menu').hidden,false);
  assert.equal(el('local-source').pixels,undefined);
  assert.equal(el('local-hud').pixels,undefined);
  assert.equal(el('bmw-waze-art').src,frames[0].input);
  assert.equal(writes,0);
});

function select(id, value) {
  const field = el(id);
  field.value = String(value);
  field.onchange();
}

test('Split screen follows the current turn, hides the next turn on handoff and never uses private images', async () => {
  const pane = el('split-panel');
  assert.equal(pane.hidden,true);
  assert.equal(el('deck').attrs['data-split'],'map');
  for (let i=0;i<5;i++) {
    el('frame'+i).click();
    el(i%2 ? 'nav-faults' : 'nav-bm3').click();
    assert.equal(pane.hidden,false);
    assert.equal(el('split-image').src,frames[i].input);
    assert.equal(el('split-image').hidden,i===4);
    assert.equal(el('split-next').hidden,i>=3);
    if (i===4) assert.equal(el('split-state').textContent,'HUD clear');
    else assert.equal(el('split-street').textContent,i===3?'Żurawia':'Łazienkowska');
    el('split-turn').click();
    assert.equal(pane.hidden,true);
    assert.equal(el('navigation').hidden,false);
  }
  el('frame1').click();
  await upload();
  el('nav-bm3').click();
  assert.equal(el('local-source').pixels,undefined);
  assert.equal(el('split-image').src,frames[1].input);
  el('split-edit').click();
  el('split-mode').value='arrow';
  el('options-save').click();
  assert.equal(el('split-label').textContent,'Turn arrow');
  assert.equal(el('split-image').hidden,true);
  assert.equal(el('split-arrow').hidden,false);
  assert.equal(el('split-icon').attrs.href,'#right');
  el('split-turn').click();
  el('frame3').click();
  assert.equal(el('split-icon').attrs.href,'#left');
  el('takeover').click();
  el('nav-faults').click();
  assert.equal(el('split-state').textContent,'Factory navigation');
  assert.equal(el('split-image').hidden,true);
  assert.equal(el('split-next').hidden,true);
  assert.equal(el('split-street').textContent,'');
  assert.equal(el('split-image').src,frames[4].input);
  assert.equal(el('split-arrow').hidden,true);
  el('split-turn').click();
  el('takeover').click();
  el('nav-faults').click();
  assert.equal(el('split-image').hidden,true);
  el('split-edit').click();
  el('split-mode').value='compact';
  el('options-save').click();
  assert.equal(pane.hidden,true);
  assert.equal(document.activeElement,el('edit-options'));
  el('reset').click();
  assert.equal(el('deck').attrs['data-split'],'map');
  assert.equal(writes,0);
});

test('A numbered key can only focus a view. No refresh, reading, request or clear is issued', () => {
  el('nav-bm3').click();
  el('choice7').click();
  assert.equal(key('5'),false);
  assert.equal(el('ask').open,true);
  el('cancel').click();
  const status=el('control-status').textContent;
  for (const [i,row] of ['map','flap','sound','burble'].entries()) {
    assert.equal(key(String(i+3)),true);
    assert.equal(document.activeElement,el('row-'+row));
    assert.equal(el('ask').open,false);
    assert.equal(el('control-status').textContent,status);
    assert.equal(el('map').textContent,'Map 1');
  }
  assert.equal(key('7'),true);
  assert.equal(el('faults').hidden,false);
  assert.equal(el('entries').children.length,0);
  assert.equal(el('tile-count').textContent,'Not read');
  assert.equal(key('1',{repeat:true}),true);
  assert.equal(key('1',{ctrlKey:true}),false);
  el('read').click();
  el('repair').click();
  el('arm').click();
  assert.equal(key('2'),false);
  assert.equal(el('ask').open,true);
  el('cancel').click();
  assert.equal(el('entries').children.length,3);
  assert.equal(key('8'),true);
  assert.equal(el('home').hidden,false);
  assert.equal(el('bmw-menu').hidden,false);
  el('bmw-shortcuts').click();
  el('sort-tiles').click();
  assert.equal(key('7'),false);
  assert.equal(el('fav7').disabled,true);
  assert.equal(el('edit-options').disabled,true);
  el('sort-tiles').click();
  el('fav1').click();
  assert.equal(el('view-label').textContent,'');
  el('fav2').click();
  assert.equal(el('route-grid').attrs['data-view'],'compare');
  key('2');
  assert.equal(el('route-grid').attrs['data-view'],'compare');
  key('1');
  assert.equal(el('route-grid').attrs['data-view'],'driver');
  key('2');
  el('reset').click();
  assert.equal(el('route-grid').attrs['data-view'],'driver');
  el('scenario').focus();
  assert.equal(key('3'),false);
  el('nav-faults').click();
  paste('Engine: 1 code\n123456  status 08\n');
  key('3');key('7');
  assert.equal(el('tile-count').textContent,'Local report');
  assert.equal(el('review').hidden,true);
  assert.equal(el('ask').open,false);
  assert.equal(writes,0);
});

test('From a recalled row, the first arrow enters that setting or points to Refresh', () => {
  for (const [digit,left,right] of [['4',3,1],['3',7,4],['5',9,8],['6',13,10]]) {
    key(digit);
    key('ArrowLeft');
    assert.equal(document.activeElement,el('choice'+left));
    key(digit);
    key('ArrowRight');
    assert.equal(document.activeElement,el('choice'+right));
    assert.equal(el('ask').open,false);
  }
  key('4'); key('ArrowLeft'); key('Enter');
  assert.match(el('question').textContent,/Exhaust flap · Closed/);
  el('cancel').click();
  scenario(2);
  key('5');key('ArrowRight');
  assert.equal(document.activeElement,el('refresh'));
  key('4');key('ArrowLeft');
  assert.equal(document.activeElement,el('choice3'));
  scenario(0);
  el('choice7').click(); el('confirm').click();
  assert.equal(el('map').textContent,'Map 4');
  key('8');
  now+=20000;
  key('4');
  assert.equal(el('map').textContent,'Unknown');
  assert.equal(el('control-status').textContent,'Request expired');
  key('ArrowLeft');
  assert.equal(document.activeElement,el('refresh'));
  key('Enter');
  assert.equal(el('map').textContent,'Map 4');
});

test('Options stage multiple assignments and discard on cancel, focus loss or reset', () => {
  const change = () => {
    el('edit-options').click();
    assert.equal(el('fav-destination').value,'1');
    assert.equal(key('Escape'),false);
    assert.equal(key('7'),false);
    window.location.hash='#menu';
    events.hashchange();
    assert.equal(el('home').hidden,true);
    el('split-mode').value='compact';
    select('fav-destination',7);
    select('fav-slot',2);
    select('fav-destination',8);
    select('fav-slot',1);
    assert.equal(el('fav-destination').value,'7');
  };
  change(); escape('options');
  change(); el('options-cancel').click();
  change(); events.pagehide();
  change(); document.hidden=true; events.visibilitychange(); document.hidden=false;
  change(); el('options-save').click();
  assert.equal(el('fav1').title,'Engine codes');
  assert.equal(el('favtext1').textContent,'Engine codes');
  assert.equal(el('fav2').disabled,true);
  assert.equal(key('2'),true);
  assert.equal(el('navigation').hidden,false);
  key('1');
  assert.equal(el('faults').hidden,false);
  assert.equal(el('split-panel').hidden,true);
  el('edit-options').click();
  assert.equal(el('split-mode').value,'compact');
  el('options-save').click();
  el('reset').click();
  assert.equal(el('fav2').disabled,false);
  assert.equal(el('fav1').title,'Waze HUD');
  assert.equal(writes,0);
});

test('Tile ordering follows focus and resets without persisting or performing an action', () => {
  const order = () => el('tiles').children.map(tile=>tile.id);
  window.location.hash='#menu';
  load();
  assert.equal(el('home').hidden,false);
  el('sort-tiles').click();
  assert.equal(el('tile-prev').hidden,false);
  assert.equal(el('sort-tiles').attrs['aria-pressed'],'true');
  el('tile-2').click();
  assert.equal(el('home').hidden,false);
  el('tile-next').click();
  assert.deepEqual(order(),['tile-2','tile-0','tile-1']);
  assert.match(el('menu-live').textContent,/position 1 of 3/);
  el('tile-prev').click();
  key('ArrowLeft');
  assert.deepEqual(order(),['tile-0','tile-2','tile-1']);
  assert.equal(key('Enter'),true);
  assert.equal(el('tile-next').hidden,true);
  assert.equal(el('sort-tiles').attrs['aria-pressed'],'false');
  key('ArrowDown');
  assert.equal(document.activeElement,el('tile-1'));
  el('sort-tiles').click();
  el('sort-tiles').click();
  assert.equal(el('home').hidden,false);
  el('sort-tiles').click();
  assert.equal(key('Escape'),true);
  assert.equal(el('tile-prev').hidden,true);
  el('reset').click();
  assert.deepEqual(order(),['tile-0','tile-1','tile-2']);
  assert.equal(el('tile-count').textContent,'Not read');
  assert.equal(el('ask').open,false);
  assert.equal(writes,0);
});

test('A menu link in the current tab cannot interrupt a dialog or trigger a request', () => {
  window.location.hash='#menu';
  for (const [open,dialog,close] of [
    ['open-png','photo','close-png'],['paste','reader','discard'],['choice7','ask','cancel']
  ]) {
    el(open).click();
    events.hashchange();
    assert.equal(el('home').hidden,true);
    assert.equal(el(dialog).open,true);
    el(close).click();
    if (dialog==='photo') el('nav-faults').click();
    if (dialog==='reader') el('nav-bm3').click();
  }
  assert.equal(el('map').textContent,'Map 1');
  window.location.hash='#other';
  events.hashchange();
  assert.equal(el('home').hidden,true);
  window.location.hash='#menu';
  events.hashchange();
  assert.equal(document.activeElement,el('tile-1'));
  assert.equal(el('home').hidden,false);
  assert.equal(writes,0);
});

test('A direct return to the menu disposes of a local frame and remains recoverable', async () => {
  await upload();
  el('back-0').click();
  assert.equal(el('local-source').hidden,true);
  assert.equal(el('local-source').pixels,undefined);
  assert.equal(el('tile-map').src,frames[0].input);
  el('bmw-shortcuts').click();
  el('tiles').replaceChildren=()=>{throw new Error(privateMarker);};
  el('sort-tiles').click();
  key('ArrowRight');
  const data=JSON.parse(storage.get(reportKey));
  assert.equal(data.screen,'home');
  assert.equal(data.operation,'arrange');
  assert.equal(events.tick,undefined);
  assert.equal(el('deck').hidden,true);
  assert(!storage.get(reportKey).includes(privateMarker));
});

test('The driver illustration and comparison share the current route, priority and scenario', () => {
  const grid=el('route-grid');
  assert.match(html,/id="route-grid" data-view="driver"/);
  assert.equal(grid.attrs['data-time'],'Day');
  assert.equal(el('drive-gear').textContent,'P');
  el('frame3').click();
  assert.equal(grid.attrs['data-time'],'Night');
  el('view-toggle').click();
  assert.equal(grid.attrs['data-view'],'compare');
  assert.equal(el('view-label').textContent,'Driver view');
  assert.equal(el('view-icon').attrs.href,'#wheel');
  assert.equal(el('hud-caption').textContent,'Windshield HUD');
  assert.equal(el('projection').src,frames[3].output);
  el('takeover').click();
  el('view-toggle').click();
  assert.equal(grid.attrs['data-view'],'driver');
  assert.equal(el('hud-caption').textContent,'Driver view · Illustration');
  assert.equal(el('view-icon').attrs.href,'#compare');
  assert.equal(el('view-label').textContent,'Compare');
  assert.equal(el('projection').hidden,true);
  assert.equal(el('source').src,frames[4].input);
  el('takeover').click();
  assert.equal(el('projection').src,frames[4].output);
  el('view-toggle').click();
  assert.equal(el('projection').hidden,true);
  for (const [i,label] of ['P','D','P','–','P'].entries()) {
    scenario(i);
    assert.equal(el('drive-gear').textContent,label);
    assert.equal(grid.attrs['data-moving'],String(i===1));
    assert.equal(el('bmw-speed').textContent,i===1 ? '60' : '0');
  }
  assert.equal(writes,0);
});

test('The BMW speed and sign follow the demo independently of turns, private frames and handback', async () => {
  const sample = html.match(/<div id="bmw-hud"[^>]*>[\s\S]*?<\/div>/)[0];
  assert.match(sample,/Sample BMW speed and road sign, independent of Waze/);
  assert.match(sample,/id="bmw-limit"[^>]+aria-label="BMW sample speed limit 70 km\/h"[\s\S]*?>70<\/text>/);
  assert.match(sample,/id="bmw-speed">0<\/span>km\/h/);
  assert.match(sample,/id="bmw-hud-label">BMW sample/);
  assert.doesNotMatch(sample,/<(?:canvas|img)\b|id="overlay"/);
  assert.match(html,/#bmw-hud\{display:none/);
  assert.match(html,/\[data-view=driver\] #bmw-hud\{display:flex/);
  const angle = Number(html.match(/\[data-moving=true\] #speed-needle\{transform:rotate\(([0-9.]+)deg/)[1]);
  const speed = () => {
    assert.equal(el('bmw-speed').textContent,String(Math.round(angle*260/270)));
    assert.equal(el('route-grid').attrs['data-moving'],'true');
    assert.equal(el('bmw-hud').hidden,false);
    assert.equal(el('bmw-limit').hidden,false);
  };
  scenario(1);
  for (let i=0;i<5;i++) {
    el('frame'+i).click();
    speed();
  }
  assert.equal(el('handback').textContent,'Turn clear');
  await upload();
  assert.equal(el('local-hud').hidden,false);
  speed();
  el('view-toggle').click();
  assert.equal(el('route-grid').attrs['data-view'],'compare');
  el('view-toggle').click();
  speed();
  el('takeover').click();
  assert.equal(el('handback').textContent,'Factory navigation');
  assert.equal(el('local-hud').pixels,undefined);
  speed();
  el('takeover').click();
  assert.equal(el('projection').hidden,true);
  speed();
  scenario(0);
  assert.equal(el('bmw-speed').textContent,'0');
  assert.equal(writes,0);
});

test('All five steps use the tested source and masked pixels. Factory priority hides Waze.', () => {
  const view = i => {
    assert.equal(el('source').src,frames[i].input);
    assert.equal(el('projection').src,frames[i].output);
    assert.equal(el('time').textContent,frames[i].time);
    assert.equal(el('projection').hidden,i===4);
    assert.equal(el('overlay').hidden,i!==4);
    assert.ok(el('projection').alt.length>12);
    frames.forEach((f,j) => assert.equal(el('frame'+j).attrs['aria-pressed'],String(i===j)));
  };
  view(0);
  assert.equal(key('ArrowLeft'),true);
  view(0);
  key('ArrowRight');
  view(1);
  assert.equal(document.activeElement,el('frame1'));
  for (let i=0;i<5;i++) { el('frame'+i).click(); view(i); }
  key('ArrowRight');
  view(4);
  el('frame0').click();
  el('takeover').click();
  assert.equal(el('takeover').attrs['aria-checked'],'true');
  assert.equal(el('projection').src,frames[4].output);
  assert.equal(el('projection').hidden,true);
  assert.match(el('handback').textContent,/Factory/);
  el('frame3').click();
  key('ArrowLeft');
  for (let i=0;i<5;i++) {
    assert.equal(el('frame'+i).disabled,true);
    assert.equal(el('frame'+i).attrs['aria-pressed'],'false');
  }
  assert.equal(el('open-png').disabled,true);
  assert.equal(el('source').src,frames[4].input);
  assert.equal(el('projection').hidden,true);
  el('takeover').click();
  view(4);
  assert.match(el('reason').textContent,/new turn/);
  el('frame3').click();
  view(3);
  assert.match(el('street').textContent,/Żurawia/);
  el('reset').click();
  view(0);
});

test('All 13 settings require confirmation and fresh, independent readback', () => {
  el('nav-bm3').click();
  assert.equal(el('controls').hidden,false);
  assert.equal(el('navigation').hidden,true);
  assert.equal(el('nav-bm3').attrs['aria-current'],'page');
  el('refresh').click();
  el('choice4').click();
  assert.equal(el('ask').open,false);
  assert.match(el('control-status').textContent,/Already/);
  for (const [id,field,expected] of [
    [5,'map','Map 2'],[6,'map','Map 3'],[7,'map','Map 4'],[4,'map','Map 1'],
    [2,'flap','Open'],[3,'flap','Closed'],[1,'flap','Auto'],
    [9,'sound','On'],[8,'sound','Off'],
    [11,'burble','4'],[12,'burble','8'],[13,'burble','12'],[10,'burble','Off']
  ]) {
    const button = el('choice'+id);
    button.click();
    assert.equal(el('ask').open,true);
    assert.equal(document.activeElement,el('cancel'));
    assert.equal(el('before').hidden,true);
    assert.ok(el('question').textContent.includes(expected));
    assert.notEqual(el(field).textContent,expected);
    key('ArrowRight');
    assert.equal(document.activeElement,el('confirm'));
    assert.equal(key('Enter'),false);
    assert.equal(el('ask').open,false);
    assert.equal(el(field).textContent,expected);
    assert.equal(button.attrs['aria-pressed'],'true');
    assert.match(el('control-status').textContent,/verified/);
  }
});

test('Cancellation, lost visibility, timeout and scenario changes cannot imply success', () => {
  now += 6000;
  el('nav-bm3').click();
  assert.equal(el('choice5').disabled,false);
  now += 6000;
  el('choice5').click();
  const expiredClick = el('confirm').onclick;
  key('ArrowLeft');
  assert.equal(document.activeElement,el('cancel'));
  el('cancel').click();
  assert.equal(el('map').textContent,'Map 1');
  el('choice5').click();
  expiredClick();
  assert.equal(el('ask').open,true);
  escape('ask');
  assert.match(el('control-status').textContent,/cancelled/);
  el('choice5').click();
  events.visibilitychange();
  assert.equal(el('ask').open,true);
  document.hidden = true;
  events.visibilitychange();
  assert.equal(el('ask').open,false);
  events.visibilitychange();
  document.hidden = false;
  assert.equal(el('map').textContent,'Map 1');
  el('choice5').click();
  now += 10001;
  el('confirm').click();
  assert.match(el('control-status').textContent,/expired/);
  el('refresh').click();
  assert.equal(el('map').textContent,'Map 1');
  scenario(1);
  assert.equal(el('choice5').disabled,true);
  assert.match(el('control-status').textContent,/locked/);
  scenario(2);
  assert.equal(el('choice5').disabled,true);
  assert.equal(el('choice2').disabled,false);
  assert.equal(el('map').textContent,'Unknown');
  scenario(3);
  assert.equal(el('choice2').disabled,true);
  assert.equal(el('flap').textContent,'Unknown');
  scenario(4);
  el('choice5').click();
  el('confirm').click();
  assert.equal(el('map').textContent,'Unknown');
  assert.match(el('control-status').textContent,/No readback/);
});

test('Engine reports preserve the original before clearing and keep permanent codes', () => {
  el('nav-faults').click();
  count(0);
  assert.equal(el('review').hidden,true);
  assert.equal(el('arm').disabled,true);
  el('read').click();
  count(3);
  assert.equal(el('review').hidden,false);
  assert.equal(el('arm').disabled,true);
  el('repair').click();
  assert.equal(el('arm').disabled,false);
  el('repair').click();
  assert.equal(el('arm').disabled,true);
  arm();
  const lateClear = el('confirm').onclick;
  el('cancel').click();
  assert.equal(el('arm').disabled,true);
  assert.match(el('fault-status').textContent,/cancelled/);
  count(3);
  arm();
  lateClear();
  assert.equal(el('ask').open,true);
  count(3);
  now += 20001;
  el('confirm').click();
  count(3);
  assert.match(el('fault-status').textContent,/Report changed|cancelled/);
  el('read').click();
  arm();
  const original = el('before').textContent;
  assert.equal(el('before').hidden,false);
  assert.ok(original.includes('P0171') && original.includes('P0420'));
  el('confirm').click();
  count(1);
  assert.equal(el('entries').children[0].children[1].textContent,'Permanent');
  assert.equal(el('count').textContent,'1 code');
  assert.equal(el('archive-panel').hidden,false);
  assert.equal(el('archive').textContent,original);
  assert.equal(decodeURIComponent(el('download').href.split(',')[1]),original);
  assert.match(el('fault-status').textContent,/remain/);
  assert.equal(el('review').hidden,true);
  paste('Engine: 0 codes\n');
  assert.equal(el('archive-panel').hidden,true);
  el('reset').click();
  assert.equal(el('archive').textContent,'');
  count(0);
});

test('Unavailable, moving, partial and unverified rereads stay distinct from empty reports', () => {
  el('nav-faults').click();
  for (const [n,total,phrase] of [[1,3,/Report available/],[2,2,/Incomplete/],[3,0,/No response/]]) {
    scenario(n);
    el('read').click();
    assert.match(el('fault-status').textContent,phrase);
    assert.equal(el('review').hidden,true);
    count(total);
  }
  scenario(4);
  el('read').click();
  arm();
  el('confirm').click();
  assert.match(el('fault-status').textContent,/unknown/);
  assert.notEqual(el('count').textContent,'0 codes');
  assert.equal(el('review').hidden,true);
  assert.match(el('archive').textContent,/P0301/);
});

test('Private paste handles a complete report, a partial read and invalid UTF-8 byte lengths safely', () => {
  el('nav-faults').click();
  el('paste').click();
  assert.equal(key('ArrowLeft'),false);
  el('example').click();
  assert.match(el('input').value,/12AB34/);
  el('discard').click();
  assert.equal(el('input').value,'');
  el('paste').click();
  el('example').click();
  el('import').click();
  assert.equal(el('reader').open,false);
  assert.equal(el('input').value,'');
  assert.match(el('report-kind').textContent,/Read-only/);
  count(2);
  assert.equal(el('entries').children[0].children[0].children[0].textContent,'12AB34');
  assert.equal(el('entries').children[0].children[0].children[2].textContent,'Status 08');
  assert.equal(el('review').hidden,true);
  paste('Engine: 1 code (pending/confirmed only)\n12AB34  status 01\n');
  count(1);
  assert.equal(el('entries').children[0].children[1].textContent,'Active');
  assert.match(el('fault-status').textContent,/Incomplete/);
  paste('Engine: 0 codes\n');
  count(0);
  assert.equal(el('count').textContent,'0 codes');
  paste('<script>Invalid report</script>');
  assert.equal(el('count').textContent,'—');
  assert.match(el('fault-status').textContent,/unavailable/);
  assert.equal(el('review').hidden,true);
  for (const malformed of ['', 'ł'.repeat(4097)]) {
    el('read').click();
    assert.equal(el('review').hidden,false);
    paste(malformed);
    assert.equal(el('error').hidden,false);
    assert.equal(el('review').hidden,true);
    count(0);
    escape('reader');
    assert.equal(el('input').value,'');
    assert.equal(el('error').hidden,true);
  }
});

test('A complete imported baseline compares raw status bytes by code, independent of order', () => {
  el('nav-faults').click();
  el('read').click();
  assert.equal(el('code-compare').hidden,true);
  el('keep-baseline').onclick(); // a stale action on a demo report cannot create a baseline
  paste('Engine: 3 codes\n12AB34  status 01\n000002  status FF\n00A001  status 08\n');
  assert.equal(el('keep-baseline').hidden,false);
  assert.equal(el('forget-baseline').hidden,true);
  el('read').focus();
  key('ArrowRight');
  assert.equal(document.activeElement,el('keep-baseline'));
  key('Enter');
  assert.equal(document.activeElement,el('paste'));
  assert.equal(el('code-table').hidden,true);
  assert.equal(el('keep-baseline').hidden,true);
  assert.equal(el('forget-baseline').hidden,false);
  assert.match(el('baseline-note').textContent,/memory/);
  paste('Engine: 3 codes\r\n000002  status FF\r\nFF0000  status A0\r\n12AB34  status 09');
  assert.equal(el('code-table').hidden,false);
  const rows = () => el('code-rows').children.map(row => row.children.map(cell => cell.textContent));
  assert.deepEqual(rows(),[
    ['12AB34','01','09','Changed'], // both are displayed as Active
    ['FF0000','—','A0','Only in second'],
    ['00A001','08','—','Only in first'],
    ['000002','FF','FF','Same']
  ]);
  assert.equal(el('code-summary').textContent,'Changed 1 · Only in second 1 · Only in first 1 · Same 1');
  assert.match(el('baseline-note').textContent,/cannot confirm a repair/);
  assert.equal(el('review').hidden,true);
  assert.equal(el('archive-panel').hidden,true);
  assert.equal(el('archive').textContent,'');
  assert.equal(el('tile-count').textContent,'Local report');
  el('keep-baseline').onclick(); // pinning again must not replace the first report
  el('nav-home').click();
  select('bmw-language','ru');
  el('nav-faults').click();
  assert.equal(el('code-compare').attrs.lang,'ru');
  assert.equal(el('reader').attrs.lang,'ru');
  assert.equal(el('forget-baseline').textContent,'Убрать первый отчёт');
  assert.deepEqual(rows()[0],['12AB34','01','09','Изменён']);
  el('read').focus();
  key('ArrowRight');
  assert.equal(document.activeElement,el('forget-baseline'));
  key('Enter');
  assert.equal(el('keep-baseline').hidden,false);
  assert.deepEqual(rows(),[]);
  assert.equal(el('code-summary').textContent,'');
  assert.equal(el('entries').children.length,3);
  paste('Engine: 0 codes\n');
  assert.equal(el('code-table').hidden,true);
  assert.equal(writes,0);
});

test('Comparison drops stale results on incomplete or rejected input and supports zero codes', () => {
  el('nav-faults').click();
  const empty = 'Engine: 0 codes\n';
  const partial = 'Engine: 1 code (pending/confirmed only)\n12AB34  status 01\n';
  paste(partial);
  el('keep-baseline').onclick();
  assert.equal(el('code-compare').hidden,true);
  paste(empty);
  el('keep-baseline').click();
  paste(empty);
  assert.equal(el('code-summary').textContent,'Both reports list zero codes.');
  assert.equal(el('code-table').hidden,true);
  for (const bad of [partial,'Engine: 2 codes\n111111  status 01\n111111  status 08','invalid', 'ł'.repeat(4097)]) {
    paste('Engine: 1 code\n123456  status 04');
    assert.equal(el('code-rows').children.length,1);
    paste(bad);
    assert.equal(el('code-table').hidden,true);
    assert.equal(el('code-rows').children.length,0);
    assert.equal(el('code-summary').textContent,'');
    assert.match(el('baseline-note').textContent,/retained/);
    assert.equal(el('forget-baseline').hidden,false);
    assert.equal(el('review').hidden,true);
    if (el('reader').open) escape('reader');
  }
  assert.equal(writes,0);
});

test('A baseline lasts only in the current offline session, up to 32 entries per report', () => {
  el('nav-faults').click();
  const batch = (n,start) => 'Engine: '+n+' codes\n'+Array.from({length:n},(_,i)=>
    String(i+start+1).padStart(6,'0')+'  status 08\n').join('');
  paste(batch(32,0));
  el('keep-baseline').click();
  paste(batch(32,32));
  assert.equal(el('code-rows').children.length,64);
  paste(batch(33,32));
  assert.equal(el('code-rows').children.length,0);
  el('forget-baseline').click();
  for (const leave of [()=>el('read').click(),()=>el('reset').click(),()=>scenario(1),()=>events.pagehide()]) {
    const example = () => { for (const id of ['paste','example','import']) el(id).click(); };
    example();
    el('keep-baseline').click();
    example();
    assert.equal(el('code-rows').children.length,3);
    assert.equal(el('input').value,'');
    leave();
    assert.equal(el('code-rows').children.length,0);
    assert.equal(el('code-summary').textContent,'');
    assert.equal(el('forget-baseline').hidden,true);
    assert.equal(el('example').textContent,'Fill example');
  }
  assert.equal(writes,0);
  paste('Engine: 1 code\nAB9999  status 08');
  el('keep-baseline').click();
  paste('Engine: 1 code\nAB8888  status 04');
  dispatch('unhandledrejection',{reason:new TypeError('AB9999')});
  assert.equal(el('code-rows').children.length,0);
  assert.equal(el('code-summary').textContent,'');
  assert.doesNotMatch(storage.get(reportKey),/AB9999|AB8888|Only in/);
});

test('Keyboard respects edit fields, shortcuts, modal priority and disabled controls', () => {
  for (const modifier of ['metaKey','ctrlKey','altKey','shiftKey'])
    assert.equal(key('ArrowRight',{[modifier]:true}),false);
  assert.equal(key('F'),false);
  assert.equal(key('Enter',{repeat:true}),true);
  el('scenario').focus();
  assert.equal(key('ArrowDown'),false);
  el('nav-waze').click();
  key('ArrowDown');
  assert.equal(document.activeElement,el('nav-bm3'));
  key('ArrowRight');
  assert.equal(document.activeElement,el('refresh'));
  key('ArrowRight');
  assert.equal(document.activeElement,el('choice4'));
  key('ArrowLeft');
  assert.equal(document.activeElement,el('refresh'));
  key('ArrowDown');
  key('ArrowLeft');
  assert.equal(document.activeElement,el('read'));
  key('Enter');
  key('ArrowRight');
  assert.equal(document.activeElement,el('repair'));
  assert.equal(key('Enter'),true);
  assert.equal(el('arm').disabled,false);
  key('Enter',{repeat:true});
  assert.equal(el('arm').disabled,false);
  key('ArrowUp');
  assert.equal(el('arm').disabled,true);
  assert.equal(el('controls').hidden,false);
  scenario(2);
  key('ArrowLeft');
  assert.equal(document.activeElement,el('choice3'));
  key('ArrowUp');
  assert.equal(el('navigation').hidden,false);
});

test('A missing WebAssembly runtime never exposes functional controls', () => {
  el('deck').hidden = true;
  global.WebAssembly = undefined;
  try { load(); } finally { global.WebAssembly = saved.WebAssembly; }
  assert.equal(el('deck').hidden,true);
  assert.equal(el('unavailable').hidden,false);
  const report=JSON.parse(storage.get(reportKey));
  assert.equal(report.screen,'startup');
  assert.equal(report.source,'startup');
  assert.equal(report.kind,'wasm-unavailable');
  assert.match(el('stop-reason').textContent,/WebAssembly/);
});

test('The actual WASM mask produces each expected HUD from the local sample PNGs', async () => {
  assert.equal(el('sample').href,frames[0].input);
  for (let i=0;i<5;i++) {
    const bytes=png(frames[i].input);
    await upload(bytes);
    assert.equal(el('photo').open,false);
    assert.equal(el('picker').value,'');
    assert.equal(el('local-source').hidden,false);
    assert.equal(el('source').hidden,true);
    assert.equal(el('projection').hidden,true);
    assert.deepEqual(el('local-source').pixels,fixture(bytes));
    const masked = el('local-hud').pixels;
    el('view-toggle').click();
    assert.equal(el('local-hud').pixels,masked);
    assert.equal(el('source').hidden,true);
    el('view-toggle').click();
    assert.deepEqual(el('local-source').pixels,fixture(bytes));
    assert.equal(el('local-hud').pixels,masked);
    assert.equal(el('local-hud').hidden,i===4);
    assert.equal(el('overlay').hidden,i!==4);
    assert.equal(el('direction').textContent,i===4?'No usable turn card':'Turn card detected');
    assert.doesNotMatch(el('street').textContent,/Łazienkowska|Żurawia/);
    if (i<4) {
      const expected=fixture(png(frames[i].output));
      const actual=el('local-hud').pixels;
      assert.equal(actual.length,expected.length);
      for (let p=0;p<actual.length;p++)
        if (p%4!==3 && actual[p]!==expected[p]) assert.fail('Unexpected RGB byte at '+p);
    } else assert.equal(el('local-hud').pixels,undefined);
    el('takeover').click();
    assert.equal(el('local-hud').hidden,true);
    assert.equal(el('local-source').hidden,true);
    el('takeover').click();
    assert.equal(el('local-hud').hidden,true);
    assert.equal(el('projection').hidden,true);
    assert.equal(el('local-source').pixels,undefined);
    assert.equal(el('local-hud').pixels,undefined);
    el('frame0').click();
    assert.equal(el('projection').hidden,false);
  }
  assert.equal(decodes,5);
  assert.equal(closed,5);
});

// A clip can come from the five deterministic frames or a private File.
const oneFrame = 64800;
function i420(index) {
  const rgba=fixture(png(frames[index].input));
  const raw=Buffer.alloc(oneFrame,128);
  for (let i=0;i<288*150;i++) raw[i]=rgba[4*i+1];
  return raw;
}
function clipFile(...files) {
  const field=el('clip-picker');
  field.files=files;
  field.value=privateMarker;
  return field.onchange();
}
function seekTo(n) {
  el('frame-slider').value=String(n);
  return el('frame-slider').oninput();
}
function startClip(blind=false) {
  el('open-png').click();
  el('blind').checked=blind;
  return el('demo-clip').click();
}
function erased() {
  assert.equal(el('clip-bar').hidden,true);
  assert.equal(el('demo-route').hidden,false);
  assert.equal(el('local-source').pixels,undefined);
  assert.equal(el('local-hud').pixels,undefined);
  assert.equal(el('save-labels').href,undefined);
  assert.equal(el('clip-count').textContent,'');
  for (const id of ['expect-turn','expect-clear'])
    assert.equal(el(id).attrs['aria-pressed'],'false');
}

test('The offline demo clip uses independent crops and exact frame selection without a file', async () => {
  await startClip();
  assert.equal(el('photo').open,false);
  assert.equal(el('clip-bar').hidden,false);
  assert.equal(el('demo-route').hidden,true);
  assert.equal(el('review-tools').hidden,true);
  assert.equal(el('route-grid').attrs['data-view'],'compare');
  assert.equal(el('prev-frame').disabled,true);
  assert.equal(el('frame-action').textContent,'Discard clip');
  for (const i of [1,3,4,0,2]) {
    await seekTo(i+1);
    assert.equal(el('clip-count').textContent,'Frame '+(i+1)+' / 5');
    assert.equal(el('next-frame').disabled,i===4);
    assert.equal(el('local-hud').hidden,i===4);
    assert.equal(el('projection').hidden,true);
    assert.equal(el('street').textContent,'Demo · Grayscale');
    const raw=i420(i);
    const image=el('local-source').pixels;
    for (let j=0;j<288*150;j++) {
      if (image[j*4]!==raw[j] || image[j*4+1]!==raw[j] || image[j*4+2]!==raw[j])
        assert.fail('Changed I420 source pixel');
    }
    if (i===4) assert.equal(el('local-hud').pixels,undefined);
    else {
      const pixels=el('local-hud').pixels;
      // This is a grayscale clip. Compare it with the native result for
      // exactly this I420 source, including all alpha and edge pixels.
      const expected=require('node:child_process').execFileSync('build/card',['i420','pixels'],{
        input:raw,stdio:['pipe','pipe','pipe']
      });
      assert.equal(expected.length,286*150*4);
      for (let j=0;j<pixels.length;j+=4)
        if (pixels[j]!==expected[j+2] || pixels[j+1]!==expected[j+1] ||
            pixels[j+2]!==expected[j] || pixels[j+3]!==expected[j+3])
          assert.fail('Changed I420 HUD pixel');
    }
  }
  await el('prev-frame').click();
  assert.equal(el('frame-slider').value,'2');
  await el('next-frame').click();
  assert.equal(el('frame-slider').value,'3');
  assert.equal(key('ArrowRight'),true);
  assert.equal(el('frame-slider').value,'4');
  el('frame-slider').focus();
  assert.equal(key('ArrowRight'),false);
  el('open-png').click();
  erased();
  assert.equal(writes,0);
});

test('Private files are sized before reading and only the selected 64800 byte slice enters the converter', async () => {
  el('open-png').click();
  el('choose-clip').click();
  assert.equal(el('clip-picker').chosen,true);
  for (const files of [[],[{},{}],[{size:NaN}],[{size:0}],[{size:64900}],[{size:601*oneFrame}]]) {
    await clipFile(...files);
    assert.equal(el('clip-error').hidden,false);
    assert.equal(el('photo').open,true);
    assert.equal(el('clip-picker').value,'');
  }
  const ranges=[];
  let latest;
  const file={size:600*oneFrame,name:privateMarker,slice(a,b) {
    ranges.push([a,b]);
    return {arrayBuffer(){
      latest=Uint8Array.from(i420(a===0 ? 1 : 4));
      return latest.buffer;
    }};
  }};
  await clipFile(file);
  assert.equal(el('street').textContent,'Local file · Private');
  assert.equal(el('frame-slider').max,'600');
  assert.equal(el('clip-error').hidden,true);
  assert(latest.every(v=>v===0));
  await seekTo(600);
  assert(latest.every(v=>v===0));
  assert.equal(el('local-hud').hidden,true);
  assert.deepEqual(ranges,[[0,oneFrame],[599*oneFrame,600*oneFrame]]);
  el('takeover').click();
  erased();
  el('takeover').click();
  assert.equal(el('projection').hidden,true);
  assert.equal(writes,0);
});

test('Blind labels come from the reviewer, survive seeking and export one LF-terminated bit per frame', async () => {
  await startClip(true);
  assert.equal(el('review-tools').hidden,false);
  assert.equal(el('reveal-clip').disabled,true);
  assert.equal(el('save-labels').hidden,true);
  for (let i=0;i<5;i++) {
    assert.equal(el('local-hud').hidden,true);
    assert.equal(el('local-hud').pixels,undefined);
    assert.equal(el('handback').textContent,'Turn hidden');
    assert.equal(el('direction').textContent,'Source frame');
    assert.equal(el('expect-turn').attrs['aria-pressed'],'false');
    assert.equal(el('expect-clear').attrs['aria-pressed'],'false');
    await el(i===4 ? 'expect-clear' : 'expect-turn').click();
  }
  assert.equal(el('reveal-clip').disabled,false);
  await seekTo(4);
  assert.equal(el('expect-turn').attrs['aria-pressed'],'true');
  el('expect-clear').click();
  el('expect-turn').click();
  await el('reveal-clip').click();
  assert.equal(el('save-labels').hidden,false);
  assert.equal(el('label-actions').hidden,true);
  assert.equal(el('local-hud').hidden,false);
  assert.equal(el('clip-count').textContent,'Frame 1 / 5');
  assert.equal(el('label-count').textContent,'0 of 5 differ');
  assert.equal(el('next-difference').hidden,true);
  assert.equal(el('clip-status').textContent,'Matches your label');
  assert.equal(decodeURIComponent(el('save-labels').href.split(',')[1]),'1\n1\n1\n1\n0\n');
  el('open-png').click();
  erased();
  el('open-png').click();
  el('blind').checked=true;
  await clipFile(new Blob([i420(3),i420(4)]));
  await el('expect-clear').click();
  await el('expect-turn').click();
  await el('reveal-clip').click();
  assert.equal(el('clip-status').textContent,'Unexpected turn');
  assert.equal(el('label-count').textContent,'2 of 2 differ');
  assert.equal(el('next-difference').hidden,false);
  assert.equal(decodeURIComponent(el('save-labels').href.split(',')[1]),'0\n1\n');
  await el('next-difference').click();
  assert.equal(el('clip-status').textContent,'Turn missing');
  assert.equal(el('local-hud').hidden,true);
  await el('next-difference').click();
  assert.equal(el('clip-status').textContent,'Unexpected turn');
  el('fav7').click();
  assert.equal(el('next-difference').hidden,true);
  el('next-difference').onclick();
  erased();
  assert.equal(writes,0);
});

test('Jumping across matching frames finds the next discrepancy and wraps', async () => {
  await startClip(true);
  for (const id of ['turn','clear','turn','turn','turn']) await el('expect-'+id).click();
  await el('reveal-clip').click();
  assert.equal(el('clip-count').textContent,'Frame 2 / 5');
  await el('next-difference').click();
  assert.equal(el('clip-count').textContent,'Frame 5 / 5');
  await el('next-difference').click();
  assert.equal(el('clip-count').textContent,'Frame 2 / 5');
});

test('Unavailable, partial and over-budget frames immediately retire the last picture', async () => {
  const noisy=Buffer.alloc(oneFrame);
  noisy.fill(128,88*288);
  for (let y=1;y<88;y++) for (let x=60;x<222;x++) noisy[288*y+x]=x;
  el('open-png').click();
  await clipFile(new Blob([i420(0),noisy]));
  assert.equal(el('local-hud').hidden,false);
  await seekTo(2);
  assert.match(el('clip-status').textContent,/too large/);
  assert.equal(el('local-source').pixels,undefined);
  assert.equal(el('local-hud').pixels,undefined);
  el('reset').click();erased();
  for (const bytes of [()=>Promise.reject(new Error(privateMarker)),()=>new ArrayBuffer(23)]) {
    el('open-png').click();
    el('blind').checked=true;
    await clipFile({size:oneFrame,slice(){return {arrayBuffer:bytes};}});
    assert.equal(el('clip-status').textContent,'Frame unreadable');
    assert.equal(el('expect-turn').disabled,true);
    assert.equal(el('reveal-clip').disabled,true);
    assert.equal(el('local-source').pixels,undefined);
    assert.equal(el('local-hud').pixels,undefined);
    events.pagehide();erased();
  }
  assert.equal(writes,0);
});

test('Delayed seek and read errors cannot replace a later frame or cross a screen change', async () => {
  let done,fail;
  const file={size:oneFrame*2,slice(start) {
    if (start) return new Blob([i420(4)]);
    return {arrayBuffer:()=>new Promise((resolve,reject)=>{done=resolve;fail=reject;})};
  }};
  el('open-png').click();
  const first=clipFile(file);
  const raw=Uint8Array.from(i420(0));
  await seekTo(2);
  done(raw.buffer);await first;
  assert(raw.every(n=>n===0));
  assert.equal(el('local-hud').hidden,true);
  assert.equal(el('frame-slider').value,'2');
  const second=seekTo(1);
  el('nav-bm3').click();
  fail(new TypeError(privateMarker));await second;
  erased();
  assert.equal(writes,0);
});

test('A failed reread invalidates prior evidence and cannot count as a match', async () => {
  let playable=true;
  const file={size:2*oneFrame,slice(position) {
    return new Blob([playable || !position ? i420(0) : new Uint8Array()]);
  }};
  el('open-png').click();
  el('blind').checked=true;
  await clipFile(file);
  el('reveal-clip').onclick();
  assert.equal(el('save-labels').href,undefined);
  await el('expect-turn').click();
  await el('expect-turn').click();
  assert.equal(el('reveal-clip').disabled,false);
  playable=false;
  await seekTo(2);
  el('expect-turn').onclick();
  await seekTo(1);
  assert.equal(el('reveal-clip').disabled,true);
  assert.equal(el('label-count').textContent,'1 of 2 labeled');
  playable=true;
  await seekTo(2);
  await el('expect-turn').click();
  await el('reveal-clip').click();
  assert.equal(el('label-count').textContent,'0 of 2 differ');
  playable=false;
  await seekTo(2);
  await seekTo(1);
  assert.equal(el('label-count').textContent,'Recheck frame 2');
  assert.equal(el('save-labels').href,undefined);
  assert.equal(el('save-labels').hidden,true);
  playable=true;
  await seekTo(2);
  assert.equal(el('label-count').textContent,'0 of 2 differ');
  assert.equal(el('save-labels').hidden,false);
  assert.equal(writes,0);
});

test('Invalid seeks and late file, seek and label handlers cannot revive discarded input', async () => {
  await startClip();
  for (const pos of [0,6,'bad',1.5]) await seekTo(pos);
  assert.equal(el('clip-count').textContent,'Frame 1 / 5');
  el('open-png').click();
  el('prev-frame').onclick();
  el('expect-clear').onclick();
  el('reveal-clip').onclick();
  await seekTo(2);
  await pick(new Blob([sample]));
  await clipFile(new Blob([i420(0)]));
  erased();
  assert.equal(writes,0);
});

test('A missing pointer in any clip path stops before writing or reading address zero', async () => {
  for (const name of ['clipInput','clipSource','clipHud']) {
    const {Instance}=saved.WebAssembly;
    global.WebAssembly = { ...saved.WebAssembly, Module:saved.WebAssembly.Module,
      Instance:class {
        constructor(module) {
          this.exports={...new Instance(module).exports,[name]:()=>0};
        }
      }
    };
    try { mount(); } finally { global.WebAssembly=saved.WebAssembly; }
    await startClip();
    assert.equal(el('local-source').pixels,undefined);
    assert.equal(el('local-hud').pixels,undefined);
    assert.equal(report().kind,'range');
    assert.equal(el('deck').hidden,true);
  }
});

test('An unexpected demo rendering failure takes the recovery path', async () => {
  document.createElement=()=>{throw new TypeError(privateMarker);};
  await startClip();
  assert.equal(report().operation,'clip');
  assert.equal(el('clip-status').textContent,'');
  assert.equal(writes,1);
});

test('A rendering fault in a clip erases both canvases, the file and any label download', async () => {
  await startClip(true);
  for (let n=0;n<5;n++) await el('expect-turn').click();
  await el('reveal-clip').click();
  assert.ok(el('save-labels').href);
  el('local-source').getContext=()=>{throw new TypeError(privateMarker);};
  await seekTo(1);
  assert.equal(el('local-source').pixels,undefined);
  assert.equal(el('local-hud').pixels,undefined);
  assert.equal(el('save-labels').href,undefined);
  assert.equal(report().operation,'clip');
  assert.equal(el('label-count').textContent,'');
  assert.equal(el('clip-count').textContent,'');
  assert.equal(el('expect-turn').attrs['aria-pressed'],'false');
  assert.equal(writes,1);
});

test('Local frames leave no canvas data after screen, scenario, route and page changes', async () => {
  for (const end of [() => el('reset').click(),() => scenario(4),() => el('frame1').click(),
                     () => key('ArrowRight'),() => events.pagehide(),() => el('nav-bm3').click()]) {
    await upload();
    assert.equal(el('local-hud').hidden,false);
    end();
    assert.equal(el('local-hud').hidden,true);
    assert.equal(el('local-source').hidden,true);
    assert.equal(el('local-source').pixels,undefined);
    assert.equal(el('local-hud').pixels,undefined);
  }
});

test('Only a single 288 by 150 static PNG up to 1 MiB can reach the decoder', async () => {
  el('open-png').click();
  assert.equal(key('ArrowDown'),false);
  el('choose').click();
  assert.equal(el('picker').chosen,true);
  const edit = (index,value) => {
    const data=Buffer.from(sample);
    data.writeUInt32BE(value,index);
    return data;
  };
  const altered = [
    Buffer.from('not PNG'),Buffer.from('<svg xmlns="http://www.w3.org/2000/svg"><script></script></svg>'),
    edit(16,289),edit(20,151),edit(37,0x6163544c),edit(37,0x49484452),edit(37,0x74455874),
    edit(sample.length-12,1), Buffer.concat([sample,Buffer.alloc(1)]), sample.subarray(0,40)
  ];
  for (const files of [[],[new Blob([sample]),new Blob([sample])],[{size:1048577}],
                       ...altered.map(b=>[new Blob([b])])]) {
    await pick(...files);
    assert.equal(el('image-error').hidden,false);
    assert.equal(el('photo').open,true);
    assert.equal(el('local-hud').hidden,true);
    assert.equal(el('choose').disabled,false);
  }
  assert.equal(decodes,0);
  global.createImageBitmap = async () => { throw new Error('Decode refused'); };
  await pick(new Blob([sample]));
  assert.equal(el('image-error').hidden,false);
  for (const issue of [{width:360},{height:360}]) {
    global.createImageBitmap = async () => Object.assign(bitmap([]),issue);
    await pick(new Blob([sample]));
    assert.equal(el('image-error').hidden,false);
    assert.equal(el('local-source').pixels,undefined);
  }
  assert.equal(closed,2);
  el('close-png').click();
  assert.equal(el('image-error').hidden,true);
  assert.equal(el('photo').open,false);
});

test('A later selection wins over cancelled file reads, decode errors and stale bitmaps', async () => {
  let finish;
  const waiting = new Promise(resolve => {finish=resolve;});
  el('open-png').click();
  const reading=pick({ size:sample.length, arrayBuffer() { return waiting; } });
  escape('photo');
  finish(sample);
  await reading;
  assert.equal(decodes,0);
  for (const fail of [false,true]) {
    let entered, finishDecode, rejectDecode;
    const start = new Promise(resolve=>{entered=resolve;});
    global.createImageBitmap = () => new Promise((resolve,reject) => {
      entered();
      finishDecode=resolve;
      rejectDecode=reject;
    });
    const slow=upload();
    await start;
    assert.equal(el('choose').disabled,true);
    events.pagehide();
    assert.equal(el('photo').open,false);
    global.createImageBitmap=decode;
    await upload(png(frames[3].input));
    const pixels=el('local-hud').pixels;
    if (fail) rejectDecode(new Error('Late decode failure'));
    else finishDecode(bitmap(fixture(sample)));
    await slow;
    assert.equal(el('local-hud').pixels,pixels);
    assert.equal(el('image-error').hidden,true);
    el('open-png').click();
  }
  assert.equal(closed,3);
});

function dispatch(type,properties) {
  let prevented=false;
  events[type]({ ...properties,preventDefault() { prevented=true; } });
  assert.equal(prevented,true);
}
function report() {
  const json=el('report-json').value;
  assert.ok(json.length>0 && json.length<=768);
  assert.equal(el('save-json').href,'data:application/json;charset=utf-8,'+encodeURIComponent(json));
  assert.doesNotMatch(json,/PRIVATE|Users|file:\/\/|P0301|P0420|12AB34|10DC56|Żurawia|Łazienkowska|data:image/);
  const fields=JSON.parse(json);
  assert.deepEqual(Object.keys(fields),['schema','build','utc','kind','source','screen','operation','events','line']);
  assert.equal(fields.schema,1);
  assert.match(fields.build,/^[a-f0-9]{16}$/);
  assert.equal(new Date(fields.utc).toISOString(),fields.utc);
  assert.equal(fields.operation,fields.events.at(-1));
  assert.ok(fields.events.length<=8);
  return fields;
}

test('Invalid imports and file errors remain recoverable without writing a report', async () => {
  paste('invalid '+privateMarker);
  el('open-png').click();
  await pick({size:1, arrayBuffer() { throw new Error(privateMarker); }});
  assert.equal(el('image-error').hidden,false);
  let reject;
  const waiting=pick({size:3, arrayBuffer(){ return new Promise((_,fail)=>{reject=fail;}); }});
  escape('photo');
  reject(new Error(privateMarker));
  await waiting;
  await upload(Buffer.from('not PNG'));
  escape('photo');
  el('frame3').click();
  assert.equal(el('source').src,frames[3].input);
  assert.equal(el('recovery').hidden,true);
  assert.equal(writes,0);
  assert.equal(storage.size,0);
});

test('Window error stops all actions and saves one bounded, allowlisted incident', async () => {
  storage.set('other-site-data',privateMarker);
  for (let i=0;i<11;i++) el('frame3').click();
  el('nav-faults').click();
  paste('Engine: 1 code\n12AB34  status 08\n');
  count(1);
  el('paste').click();
  el('input').value=privateMarker;
  const bad=new TypeError(privateMarker);
  bad.stack=localURL;
  dispatch('error',{filename:localURL,lineno:1304,error:bad,message:privateMarker});
  assert.equal(reloads,0);
  assert.equal(writes,1);
  assert.equal(el('deck').hidden,true);
  assert.equal(el('cockpit-nav').hidden,true);
  assert.equal(el('unavailable').hidden,false);
  assert.equal(el('reader').open,false);
  assert.equal(el('input').value,'');
  assert.equal(el('entries').children.length,0);
  assert.equal(el('count').textContent,'');
  assert.equal(document.activeElement,el('stopped-title'));
  assert.equal(el('incident').open,true);
  assert.match(el('saved-status').textContent,/Saved in this browser/);
  assert.equal(storage.get(reportKey),el('report-json').value);
  const crash=report();
  assert.equal(crash.source,'window');
  assert.equal(crash.screen,'diagnostics');
  assert.equal(crash.line,1304);
  assert.equal(crash.kind,'type');
  assert.deepEqual(crash.events,['step','step','step','step','screen','editor','import','editor']);
  dispatch('unhandledrejection',{reason:new Error('secondary '+privateMarker)});
  el('read').click();
  el('reset').click();
  events.pagehide();
  assert.equal(key('ArrowDown'),false);
  assert.equal(el('entries').children.length,0);
  assert.equal(writes,1);
  assert.deepEqual(report(),crash);
  assert.equal(clipboardText,'');
  el('restart-app').click();
  assert.equal(reloads,1);
  mount();
  assert.equal(el('recovery').hidden,false);
  assert.equal(el('incident').open,false);
  assert.match(el('saved-status').textContent,/earlier session/);
  assert.deepEqual(report(),crash);
  assert.equal(el('navigation').hidden,false);
  count(0);
  el('incident').open=true;
  el('select-json').click();
  assert.equal(el('report-json').selected,true);
  assert.equal(key('ArrowRight'),false);
  await el('copy-json').onclick();
  assert.equal(clipboardText,storage.get(reportKey));
  assert.match(el('report-message').textContent,/copied/);
  el('frame2').click();
  assert.equal(el('source').src,frames[2].input);
  el('delete-json').click();
  assert.equal(el('save-json').href,undefined);
  assert.equal(el('report-json').value,'');
  assert.equal(el('incident').hidden,true);
  assert.match(el('report-message').textContent,/deleted/);
  assert.equal(storage.has(reportKey),false);
  assert.equal(storage.get('other-site-data'),privateMarker);
  mount();
  assert.equal(el('recovery').hidden,true);
  assert.equal(writes,1);
});

test('An interrupted review cannot be confirmed after recovery or replayed by reload', () => {
  el('nav-faults').click();
  el('read').click();
  arm();
  const confirm=el('confirm').onclick;
  dispatch('unhandledrejection',{reason:new RangeError(privateMarker)});
  assert.equal(report().source,'promise');
  assert.equal(report().kind,'range');
  assert.equal(report().operation,'review');
  assert.equal(el('ask').open,false);
  assert.equal(el('repair').checked,false);
  for (const id of ['archive','before']) assert.equal(el(id).textContent,'');
  assert.equal(el('download').href,undefined);
  confirm();
  events.visibilitychange();
  assert.equal(writes,1);
  assert.equal(el('entries').children.length,0);
  mount();
  el('nav-faults').click();
  count(0);
  el('read').click();
  count(3);
  assert.equal(el('ask').open,false);
  assert.equal(reloads,0);
  el('nav-bm3').click();
  el('choice5').click();
  const apply=el('confirm').onclick;
  dispatch('error',{filename:'file:///elsewhere',lineno:77,error:new SyntaxError(privateMarker)});
  const crash=report();
  assert.equal(crash.screen,'controls');
  assert.equal(crash.line,0);
  assert.equal(crash.kind,'syntax');
  assert.equal(storage.size,1);
  assert.equal(writes,2);
  apply();
  assert.equal(el('map').textContent,'Map 1');
  mount();
  el('nav-bm3').click();
  assert.equal(el('map').textContent,'Map 1');
  assert.deepEqual(report(),crash);
});

test('A synchronous handler exception closes the session even if cleanup also fails', () => {
  el('nav-bm3').click();
  el('input').value=privateMarker;
  el('entries').replaceChildren=()=>{throw new Error('cleanup '+privateMarker);};
  el('download').href=privateMarker;
  global.performance.now=()=>{throw new Error('event '+privateMarker);};
  el('choice5').click();
  assert.equal(el('download').href,undefined);
  assert.equal(el('input').value,'');
  assert.equal(el('ask').open,false);
  assert.equal(el('deck').hidden,true);
  assert.equal(writes,1);
  const crash=report();
  assert.equal(crash.source,'event');
  assert.equal(crash.kind,'unexpected');
  assert.equal(crash.operation,'propose');
  assert.equal(crash.screen,'controls');
  el('delete-json').click();
  assert.equal(document.activeElement,el('restart-app'));
  assert.equal(el('deck').hidden,true);
});

test('An actual WebAssembly trap during async processing wipes the PNG and surfaces recovery', async () => {
  // A tiny module exports a single function containing the unreachable instruction.
  const trap=new WebAssembly.Instance(new WebAssembly.Module(Uint8Array.from([
    0,97,115,109,1,0,0,0,1,4,1,96,0,0,3,2,1,0,7,5,1,1,120,0,0,10,5,1,3,0,0,11
  ]))).exports.x;
  el('local-hud').getContext=trap;
  await upload();
  assert.equal(closed,1);
  assert.equal(el('photo').open,false);
  assert.equal(el('image-error').hidden,true);
  assert.equal(el('local-source').pixels,undefined);
  assert.equal(el('local-hud').pixels,undefined);
  assert.equal(writes,1);
  const crash=report();
  assert.equal(crash.kind,'wasm-trap');
  assert.equal(crash.operation,'mask');
  assert.equal(crash.source,'event');
  assert.equal(crash.screen,'hud');
});

test('A bitmap resolved after a fatal signal is closed and never reaches the canvases', async () => {
  let reached, finish;
  const decoding=new Promise(resolve=>{reached=resolve;});
  global.createImageBitmap=()=>new Promise(resolve=>{finish=resolve;reached();});
  const pending=upload();
  await decoding;
  dispatch('error',{error:new WebAssembly.CompileError(privateMarker),filename:localURL,lineno:100000});
  assert.equal(report().kind,'wasm-load');
  assert.equal(report().line,0);
  assert.equal(report().operation,'image');
  assert.equal(el('photo').open,false);
  finish(bitmap(fixture(sample)));
  await pending;
  assert.equal(closed,1);
  assert.equal(el('local-source').pixels,undefined);
  assert.equal(el('local-hud').pixels,undefined);
  assert.equal(writes,1);
});

test('Untrusted rejection reasons never reach the diagnostic or interrupt fallback', () => {
  let read=false;
  const reason=new Proxy({},{
    get() { read=true; throw new Error(privateMarker); },
    getPrototypeOf() { throw new Error(privateMarker); }
  });
  dispatch('unhandledrejection',{reason});
  assert.equal(read,false);
  assert.equal(report().kind,'unexpected');
  assert.equal(writes,1);
  mount();
  dispatch('unhandledrejection',{reason:{name:privateMarker,message:privateMarker}});
  assert.equal(report().kind,'unexpected');
});

test('Storage and clipboard restrictions leave a manually selectable, downloadable report', async () => {
  Object.defineProperty(window,'localStorage',{get(){ throw new Error(privateMarker); }});
  load();
  assert.equal(el('recovery').hidden,true);
  dispatch('unhandledrejection',{reason:privateMarker});
  const crash=report();
  assert.equal(crash.kind,'unexpected');
  assert.match(el('saved-status').textContent,/before reloading/);
  assert.equal(writes,0);
  delete window.navigator.clipboard;
  await el('copy-json').onclick();
  assert.equal(el('report-json').selected,true);
  assert.equal(document.activeElement,el('report-json'));
  assert.match(el('report-message').textContent,/Selected/);
  el('delete-json').click();
  assert.match(el('report-message').textContent,/verify deletion/);
  assert.deepEqual(report(),crash);
  mount();
  window.localStorage.setItem=()=>{};
  dispatch('unhandledrejection',{reason:new Error(privateMarker)});
  assert.match(el('saved-status').textContent,/before reloading/);
  assert.equal(storage.size,0);
  assert.equal(el('incident').open,true);
  assert.equal(report().source,'promise');
});

test('Delayed clipboard completion cannot overwrite a deletion notice', async () => {
  for (const ok of [true,false]) {
    mount();
    dispatch('error',{error:new Error(privateMarker)});
    let finish;
    window.navigator.clipboard.writeText=()=>new Promise((resolve,reject)=>{finish=ok?resolve:reject;});
    const pending=el('copy-json').onclick();
    el('delete-json').click();
    finish();
    await pending;
    assert.equal(el('report-json').value,'');
    assert.match(el('report-message').textContent,/deleted/);
  }
});

test('Reject malformed, oversized or noncanonical storage and any unapproved data fields', () => {
  dispatch('unhandledrejection',{reason:privateMarker});
  const valid=report();
  const invalid=[
    {schema:0},{build:privateMarker},{utc:'invalid'},{utc:'2020-12-01'},{kind:privateMarker},
    {source:privateMarker},{screen:privateMarker},{operation:privateMarker},{line:-1},{line:1.5},
    {events:{}},{events:[]},{events:Array(9).fill('start')},{events:[privateMarker,'start']},
    {stack:privateMarker},{entries:['P0301']},{__proto__:null, extra:privateMarker}
  ];
  for (const raw of ['null','{',privateMarker.repeat(70),...invalid.map(patch=>JSON.stringify({...valid,...patch}))]) {
    storage.set(reportKey,raw);
    mount();
    assert.equal(el('recovery').hidden,true);
    assert.equal(el('report-json').value,'');
    assert.equal(el('save-json').href,undefined);
    assert.equal(el('deck').hidden,false);
    assert.equal(storage.get(reportKey),raw);
    assert.equal(writes,1);
  }
});
