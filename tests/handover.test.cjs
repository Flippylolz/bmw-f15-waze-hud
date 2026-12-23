const assert = require('node:assert/strict');
const fs = require('node:fs');
const {test} = require('node:test');
const page = fs.readFileSync('docs/handover.html', 'utf8');
const ui = Object.create(null);
class Element {
  constructor() {
    this.dataset = {};
    this.children = [];
  }
  append(...nodes) { this.children.push(...nodes); }
  replaceChildren() { this.children.length = 0; }
  setAttribute(name, value) { assert.equal(name, 'aria-label'); this.name = value; }
}
for (const [,id,caption] of page.matchAll(/ id="([^"]+)"[^>]*>([^<]*)/g)) {
  assert.ok(!(id in ui));
  ui[id] = new Element();
  ui[id].textContent = caption;
}
global.document = {
  getElementById(id) { assert.ok(ui[id]); return ui[id]; },
  createElement() { return new Element(); }
};
require('../build/handover_script.js');
const pick = (i,j) => ui.rows.children[i].children[j+1].children[1];
function choose(i,j,value) {
  const cell = pick(i,j);
  assert.ok(cell.children[value]);
  cell.selectedIndex = value;
  cell.onchange();
}
const result = j => ui.results.children[j-1].children[1].textContent;
const stats = j => ui.results.children[j-1].children[2].textContent;

test('a blank worksheet has no implied matches or external data', () => {
  assert.equal(ui.rows.children.length,10);
  assert.equal(ui.results.children.length,3);
  assert.equal(result(2),'Incomplete');
  assert.match(stats(3),/10 unverified/);
  assert.match(ui.record.value,/Manual observations/);
  const names = new Set();
  for (let i=0;i<10;++i) for (let j=0;j<4;++j) {
    const cell = pick(i,j);
    names.add(cell.name);
    assert.equal(cell.selectedIndex,0);
    assert.equal(cell.children.length, j === 0 || i === 9 ? 3 : 4);
  }
  assert.equal(names.size,40);
  assert.doesNotMatch(page,/localStorage|sessionStorage|XMLHttpRequest|fetch\(|https?:\/\/|<input|<form/);
  assert.match(page,/default-src 'none'/);
});

test('all 16 four-turn blank patterns distinguish direction loss from alternating loss', () => {
  for (let mask = 0; mask < 16; ++mask) {
    ui.alternate.onclick();
    for (let i=0;i<4;++i) choose(i,2, (mask & (1<<i)) ? 2 : 1);
    const expected = mask === 5 || mask === 10 ? 'Alternating blanks' : mask ? 'Missing cue' : 'All rows match';
    assert.equal(result(2), expected);
    assert.equal(result(1),'All rows match');
    assert.equal(result(3),'Incomplete');
  }
  ui.alternate.onclick();
  assert.match(ui.record.value,/Synthetic example · Every other turn and any edits/);
  assert.match(ui.record.value,/Turn 2 · Left \| Confirmed \| Matches \| Blank \| Unknown/);
  choose(8,2,3);
  assert.equal(result(2),'Wrong or stale cue');
  assert.match(stats(2),/7 matched · 2 blank · 1 wrong or stale/);
});

test('source gaps and unobserved screens stay unverified on each surface', () => {
  ui.gap.onclick();
  assert.equal(result(1),'Incomplete');
  assert.equal(result(2),'Incomplete');
  assert.match(stats(2),/9 matched · 0 blank · 0 wrong or stale · 1 unverified/);
  assert.match(ui.mode.textContent,/missing source evidence – 1/);
  choose(4,1,1);
  assert.equal(pick(4,1).dataset.tone,'');
  choose(4,0,1);
  assert.equal(result(1),'All rows match');
  assert.equal(result(2),'Missing cue');
  assert.equal(pick(4,2).dataset.tone,'check');
  choose(4,0,0);
  assert.equal(result(2),'Incomplete');
  ui.alternate.onclick();
  choose(1,0,0);
  assert.equal(result(2),'Missing cue');
  choose(3,0,2);
  assert.equal(result(2),'Incomplete');
  choose(3,0,1);
  choose(3,2,0);
  assert.match(stats(2),/2 unverified/);
});

test('the last two checks require BMW guidance then a clear and keep examples labelled', () => {
  ui.stale.onclick();
  assert.match(stats(2),/2 wrong or stale/);
  choose(8,2,1);
  assert.equal(result(2),'Wrong or stale cue');
  choose(9,2,1);
  assert.equal(result(2),'All rows match');
  assert.match(ui.record.value,/Synthetic example · Stale Waze cue/);
  assert.match(ui.record.value,/Guidance ends · Cancelled \| Confirmed \| Clear \| Clear \| Unknown/);
  for (let i=0;i<10;++i) choose(i,3,1);
  assert.equal(result(3),'All rows match');
  assert.equal(pick(9,3).dataset.tone,'ok');
  ui.clear.onclick();
  assert.doesNotMatch(ui.record.value,/Synthetic|Matches|Confirmed|Blank|Wrong or stale cue|Still visible/);
  assert.equal(result(3),'Incomplete');
});
