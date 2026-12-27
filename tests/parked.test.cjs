// Drive the extracted page through its controls. The reference uses the
// displayed answers, never the script's indices, readings or evaluator.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {test} = require('node:test');
const page = fs.readFileSync('docs/parked.html', 'utf8');
const outputs = {hud: 'Windshield', cluster: 'Instrument cluster', panel: 'Simulator panel'};
const fields = {bmw: 'BMW navigation', apple: 'Apple under Spotify', visible: 'Waze visible',
  hidden: 'Waze under Spotify', stop: 'Stop'};
const ui = Object.create(null);
for (const [, id, attrs, textContent] of page.matchAll(/ id="([^"]+)"([^>]*)>([^<]*)/g)) {
  assert.ok(!(id in ui));
  ui[id] = {textContent, dataset: {}, hidden: /\bhidden\b/.test(attrs), attrs: {},
    setAttribute(name, value) { this.attrs[name] = value; }};
}
for (const [, id, body] of page.matchAll(/<select id="([^"]+)" autocomplete="off">([\s\S]*?)<\/select>/g)) {
  ui[id].options = [...body.matchAll(/<option>([^<]+)<\/option>/g)].map(m => ({textContent: m[1]}));
}
global.document = {getElementById(id) { assert.ok(ui[id], id); return ui[id]; }};
require('../build/parked_script.js');

function select(id) {
  ui[id].onclick();
  for (const key of Object.keys(outputs))
    assert.equal(ui[key].attrs['aria-pressed'], String(key === id));
  assert.equal(ui.bmwRow.hidden, id === 'panel');
  assert.equal(ui.scope.textContent, outputs[id] + ' · Manual observations');
}
function choose(id, answer) {
  const field = ui[id];
  const index = field.options.findIndex(o => o.textContent === answer);
  assert.notEqual(index, -1, answer);
  field.selectedIndex = index;
  field.onchange();
  assert.equal(field.selectedIndex, index);
}
function summary(rows) {
  const lines = ['Parked check · Manual observations'];
  for (const [id, title] of Object.entries(outputs)) {
    lines.push('', title);
    for (const [key, label] of Object.entries(fields))
      if (id !== 'panel' || key !== 'bmw') lines.push(label + ' — ' + (rows[id]?.[key] ?? 'Unchecked'));
  }
  assert.equal(ui.record.value, lines.join('\n'));
}

test('a blank manual worksheet keeps all 14 observations unchecked and private', () => {
  assert.match(page, /default-src 'none'.*base-uri 'none'.*form-action 'none'/);
  assert.doesNotMatch(page, /https?:\/\/|<(?:input|form|iframe|link|img|a)\b|\b(?:src|href|action)=/i);
  assert.doesNotMatch(page, /Storage|indexedDB|cookie|fetch\(|XMLHttpRequest|sendBeacon|WebSocket|navigator\.|clipboard|location\./i);
  assert.match(page, /<textarea id="record"[^>]+readonly hidden spellcheck="false"/);
  assert.match(page, /<button id="notes" aria-controls="record" aria-expanded="false">Show all results/);
  assert.match(page, /Use only while parked/);
  assert.match(page, /Do not drive to force an update/);
  assert.match(page, /cannot approve a vehicle installation/);
  assert.equal(ui.record.hidden, true);
  assert.equal(ui.hud.attrs['aria-pressed'], 'true');
  assert.equal(ui.finding.textContent, 'Check the factory display first');
  assert.deepEqual(Object.keys(fields).map(id => ui[id].options.length), [4,5,4,8,5]);
  for (const id of Object.keys(fields)) {
    assert.equal(ui[id].selectedIndex, 0);
    assert.equal(ui[id].options[0].textContent, 'Unchecked');
  }
  summary({});
});

// Each column represents one manual observation. The panel has no BMW row.
function* combinations(ids, row = {}) {
  if (!ids.length) {
    yield row;
    return;
  }
  const [id, ...rest] = ids;
  for (const {textContent} of ui[id].options)
    yield* combinations(rest, {...row, [id]: textContent});
}

function reference(row) {
  if (Object.values(row).some(value => ['Wrong or stuck cue', 'Stayed on or came back'].includes(value)))
    return ['hold', 'Stop the test'];
  const factory = !row.bmw || row.bmw === 'Turn shown and cleared';
  const apple = row.apple === 'Current instruction changed';
  const baseline = row.visible === 'Turn and distance matched';
  const cleared = row.stop === 'Cleared while hidden, stayed clear';
  const control = !factory ? 'Check the factory display first' : !apple ? 'Check Apple Maps' : null;
  const observed = [
    [!baseline, 'Check the starting turn'],
    [!cleared, 'Update seen. Hidden Stop remains open.'],
    [control, 'Waze changed and cleared']
  ].find(([missing]) => missing);
  const absent = ['check', 'No current Waze turn observed'];
  const uncertain = ['check', 'Change remains unverified'];
  return {
    'Unchecked': ['start', control ?? 'Compare Waze on this display'],
    'Changed while hidden, verified': observed ? ['check', observed[1]] : ['seen', 'Change and hidden Stop observed'],
    'Change seen only on return': ['check', 'Time of change unknown'],
    'Instruction stayed the same': uncertain,
    'Only ETA, map or route data': absent,
    'No instruction while hidden': absent,
    'Changed, no independent check': uncertain
  }[row.hidden];
}

test('all 7,200 reachable answer combinations require controls, independent change and a hidden Stop', () => {
  for (const output of Object.keys(outputs)) {
    select(output);
    const counts = {start: 0, check: 0, hold: 0, seen: 0};
    const ids = Object.keys(fields).filter(key => output !== 'panel' || key !== 'bmw');
    for (const row of combinations(ids)) {
      for (const [id, answer] of Object.entries(row)) choose(id, answer);
      const tone = ui.status.dataset.tone;
      counts[tone]++;
      assert.deepEqual([tone, ui.finding.textContent], reference(row), JSON.stringify(row));
      if (ui.finding.textContent === 'No current Waze turn observed')
        assert.match(ui.why.textContent, row.apple === 'Current instruction changed'
          ? /^The Apple control updated/ : /^Check the Apple control first/);
      summary({[output]: row});
    }
    assert.deepEqual(counts, output === 'panel'
      ? {start: 48, check: 287, hold: 464, seen: 1}
      : {start: 144, check: 863, hold: 2192, seen: 1});
    ui.reset.onclick();
    summary({});
  }
});

test('display switches preserve manual observations and resets affect only the selected display', () => {
  const rows = {};
  ui.notes.onclick();
  assert.equal(ui.record.hidden, false);
  assert.equal(ui.notes.attrs['aria-expanded'], 'true');
  assert.equal(ui.notes.textContent, 'Hide results');
  for (const [id, row] of Object.entries({
    hud: {bmw: 'Turn shown and cleared', visible: 'Turn and distance matched'},
    cluster: {bmw: 'Wrong or stuck cue', stop: 'Unable to check'},
    panel: {apple: 'Current instruction changed', hidden: 'Change seen only on return'}
  })) {
    select(id);
    for (const [key, answer] of Object.entries(row)) choose(key, answer);
    rows[id] = row;
    summary(rows);
  }
  for (const id of ['cluster', 'hud', 'panel']) {
    select(id);
    for (const key of Object.keys(fields)) {
      const field = ui[key];
      assert.equal(field.options[field.selectedIndex].textContent, rows[id][key] ?? 'Unchecked');
    }
    ui.reset.onclick();
    delete rows[id];
    summary(rows);
    assert.equal(ui.record.hidden, false);
    assert.equal(ui.status.dataset.tone, 'start');
  }
  ui.notes.onclick();
  assert.equal(ui.notes.attrs['aria-expanded'], 'false');
  assert.equal(ui.notes.textContent, 'Show all results');
  assert.equal(ui.record.hidden, true);
  summary({});
});
