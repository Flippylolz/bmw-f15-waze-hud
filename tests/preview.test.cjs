// Run the actual inline preview script, extracted into build/ by coverage_gate.py.
const assert = require('node:assert/strict');
const test = require('node:test');
const fs = require('node:fs');
const path = require('node:path');
const page = fs.readFileSync(path.resolve('docs/preview.html'), 'utf8');
const frames = JSON.parse(page.split('const frames = ')[1].split(';\n')[0]);
const elements = new Map();
let focused, onKey;

class Element {
  constructor() {
    this.children = [];
    this.attrs = {};
  }
  append(...children) { this.children.push(...children); }
  setAttribute(name, value) { this.attrs[name] = value; }
  addEventListener(name, fn) { assert.equal(name, 'click'); this.click = fn; }
  focus() { focused = this; }
}

test('All five steps, output images and display controls', () => {
  for (const [, id] of page.matchAll(/\bid="([^"]+)"/g)) elements.set(id, new Element());
  const get = id => elements.get(id);
  global.document = {
    createElement() { return new Element(); },
    getElementById: get,
    addEventListener(name, fn) { assert.equal(name, 'keydown'); onKey = fn; }
  };
  require(path.resolve('build/preview_script.js'));
  const buttons = get('steps').children;
  assert.equal(buttons.length, 5);
  function check(index) {
    const f = frames[index];
    assert.equal(get('input').src, f.input);
    assert.equal(get('output').src, f.output);
    assert.equal(get('maneuver').textContent, f.title);
    assert.equal(get('road').textContent, f.road);
    assert.equal(get('surface').textContent, f.surface || 'None');
    assert.equal(get('weight').textContent, f.bytes.toLocaleString('en-US') + ' B');
    assert.ok(get('input').alt.length > 10 && get('output').alt.length > 10);
    assert.equal(get('result').textContent, f.surface ? 'Turn card only' : 'Both surfaces cleared');
    buttons.forEach((b, i) => assert.equal(b.attrs['aria-pressed'], String(index === i)));
  }
  function key(key, extra = {}) {
    let used = false;
    onKey({ key, ...extra, preventDefault() { used = true; } });
    return used;
  }
  check(0);
  buttons.forEach((b,i) => { b.click(); check(i); });
  assert.equal(key('Home'), true); check(0);
  assert.equal(key('ArrowLeft'), true); check(0);
  assert.equal(key('ArrowRight'), true); check(1);
  assert.equal(key('End'), true); check(4);
  assert.equal(key('ArrowRight'), true); check(4);
  assert.equal(key('ArrowLeft'), true); check(3);
  assert.equal(focused, buttons[3]);
  for (const modifier of ['altKey','shiftKey','ctrlKey','metaKey'])
    assert.equal(key('Home', { [modifier]: true }), false);
  assert.equal(key('Q'), false); check(3);
  delete global.document;
});
