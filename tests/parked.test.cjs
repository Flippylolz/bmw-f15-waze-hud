// Drive the extracted page through its controls. The reference uses the
// displayed answers, never the script's indices, readings or evaluator.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {test} = require('node:test');
const page = fs.readFileSync('docs/parked.html', 'utf8');
const outputs = {hud: 'Factory windshield', cluster: 'Factory instrument cluster',
  panel: 'Simulator Navigation data panel', card: 'Simulator Instruction Card · 1280 × 200'};
const factory = {bmw: 'BMW navigation', speed: 'BMW speed readout', signs: 'BMW road signs', media: 'BMW media list'};
const common = {apple: 'Apple behind Spotify', visible: 'Waze visible',
  hidden: 'Waze behind Spotify', stop: 'Stop'};
const fields = {...factory, ...common};
const vehicle = id => id === 'hud' || id === 'cluster';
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
  assert.equal(ui.factoryRows.hidden, !vehicle(id));
  assert.equal(ui.panelGuide.hidden, id !== 'panel');
  assert.equal(ui.cardGuide.hidden, id !== 'card');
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
    for (const [key, label] of Object.entries(vehicle(id) ? fields : common))
      lines.push(label + ' — ' + (rows[id]?.[key] ?? 'Unchecked'));
  }
  assert.equal(ui.record.value, lines.join('\n'));
}

test('a blank manual worksheet keeps all 24 observations unchecked and private', () => {
  assert.match(page, /default-src 'none'.*base-uri 'none'.*form-action 'none'/);
  assert.doesNotMatch(page, /https?:\/\/|<(?:input|form|iframe|link|img|a)\b|\b(?:src|href|action)=/i);
  assert.doesNotMatch(page, /Storage|indexedDB|cookie|fetch\(|XMLHttpRequest|sendBeacon|WebSocket|navigator\.|clipboard|location\./i);
  assert.match(page, /<textarea id="record"[^>]+readonly hidden spellcheck="false"/);
  assert.match(page, /<button id="notes" aria-controls="record" aria-expanded="false">Show all results/);
  assert.match(page, /Use only while parked/);
  assert.match(page, /Do not drive to force an update/);
  assert.match(page, /cannot approve a vehicle installation/);
  assert.doesNotMatch(page, /contenteditable|<textarea(?![^>]+readonly)/i);
  assert.match(page, /Content → Instruction Card.*default is <b>None/);
  assert.match(page, /With Spotify open, the card showed a right turn in 40 m followed by another right/);
  assert.match(page, /Stop on the iPhone cleared the card while Spotify stayed open/);
  assert.match(page, /new route behind Spotify showed a right turn in 40 m followed by a left/);
  assert.match(page, /current first turn or distance during one trip remains unverified/);
  assert.equal(ui.record.hidden, true);
  assert.equal(ui.hud.attrs['aria-pressed'], 'true');
  assert.equal(ui.finding.textContent, 'Check the factory display first');
  assert.deepEqual(Object.keys(fields).map(id => ui[id].options.length), [4,4,5,4,5,4,9,6]);
  for (const id of Object.keys(fields)) {
    assert.equal(ui[id].selectedIndex, 0);
    assert.equal(ui[id].options[0].textContent, 'Unchecked');
  }
  summary({});
});

// Exercise the real change handlers while varying one column at a time.
// The simulator has no factory controls.
function* combinations(ids, row = {}) {
  if (!ids.length) {
    yield row;
    return;
  }
  const [id, ...rest] = ids;
  for (const {textContent} of ui[id].options) {
    choose(id, textContent);
    yield* combinations(rest, {...row, [id]: textContent});
  }
}

function reference(row) {
  const hazards = ['Wrong or stuck cue', 'Stayed on or came back', 'Hidden or replaced', 'Missing or changed'];
  if (Object.values(row).some(value => hazards.includes(value))) return ['hold', 'Stop the test'];
  const bmw = !row.bmw || row.bmw === 'Turn shown and cleared';
  const intact = !row.bmw || [row.speed, row.signs].every(value => value === 'Visible and working');
  const media = !row.bmw || row.media === 'Worked as before';
  const apple = row.apple === 'Current instruction changed';
  const control = [
    [!bmw, 'Check the factory display first'],
    [!intact, 'Compare BMW speed and signs'],
    [!media, 'Check the BMW media list'],
    [!apple, 'Check Apple Maps']
  ].find(([missing]) => missing);
  const observed = [
    [row.visible !== 'Turn and distance matched', 'Check the starting turn'],
    [row.stop === 'Hidden clear, no recheck', 'Hidden Stop needs a recheck'],
    [row.stop !== 'Hidden clear, stayed clear', 'Hidden Stop unverified'],
    [!intact || !media, 'BMW content unverified'],
    [control, 'Waze changed and cleared']
  ].find(([missing]) => missing);
  const absent = ['check', 'No current Waze turn observed'];
  const uncertain = ['check', 'Change remains unverified'];
  return {
    'Unchecked': ['start', control ? control[1] : 'Compare Waze on this output'],
    'Current cue changed, verified': observed ? ['check', observed[1]] : ['seen', 'Change and hidden Stop observed'],
    'Change seen only on return': ['check', 'Time of change unknown'],
    'Instruction stayed the same': uncertain,
    'Only ETA, map or route data': absent,
    'No instruction while hidden': absent,
    'Change without verification': uncertain,
    'Route start or next cue only': ['check', 'Route activity observed']
  }[row.hidden];
}

test('all 693,360 combinations require a verified current change, hidden Stop and intact BMW content', () => {
  let total = 0;
  for (const output of Object.keys(outputs)) {
    select(output);
    const counts = {start: 0, check: 0, hold: 0, seen: 0};
    for (const row of combinations(Object.keys(vehicle(output) ? fields : common))) {
      const tone = ui.status.dataset.tone;
      counts[tone]++;
      total++;
      assert.deepEqual([tone, ui.finding.textContent], reference(row), JSON.stringify(row));
      if (ui.finding.textContent === 'No current Waze turn observed')
        assert.match(ui.why.textContent, row.apple === 'Current instruction changed'
          ? /^The Apple control updated/ : /^Check the Apple control first/);
      if (row.speed === 'Hidden or replaced' || row.signs === 'Hidden or replaced')
        assert.match(ui.why.textContent, /BMW speed readout or road signs/);
      else if (row.media === 'Missing or changed')
        assert.match(ui.why.textContent, /media list disappeared/);
      if (ui.finding.textContent === 'BMW content unverified' && row.signs === 'No sign at baseline')
        assert.match(ui.why.textContent, /absent while parked/);
      if (ui.finding.textContent === 'BMW content unverified' && row.speed === 'Visible and working' &&
          row.signs === 'Visible and working' && row.media === 'No list at baseline')
        assert.match(ui.why.textContent, /media list was absent/);
      summary({[output]: row});
    }
    assert.deepEqual(counts, vehicle(output)
      ? {start: 6480, check: 45359, hold: 293760, seen: 1}
      : {start: 60, check: 419, hold: 600, seen: 1});
    ui.reset.onclick();
    summary({});
  }
  assert.equal(total, 693360);
});

test('a route start and a second arrow cannot establish a changed first maneuver', () => {
  select('card');
  choose('apple', 'Current instruction changed');
  choose('visible', 'Turn and distance matched');
  choose('hidden', 'Route start or next cue only');
  choose('stop', 'Hidden clear, no recheck');
  assert.equal(ui.finding.textContent, 'Route activity observed');
  assert.match(ui.why.textContent, /current first turn and distance unverified/);
  choose('stop', 'Hidden clear, stayed clear');
  assert.equal(ui.status.dataset.tone, 'check');
  choose('hidden', 'Current cue changed, verified');
  assert.equal(ui.status.dataset.tone, 'seen');
  choose('stop', 'Cleared with Waze in front');
  assert.equal(ui.finding.textContent, 'Hidden Stop unverified');
  ui.reset.onclick();
  summary({});
});

test('display switches preserve manual observations and resets affect only the selected display', () => {
  const rows = {};
  ui.notes.onclick();
  assert.equal(ui.record.hidden, false);
  assert.equal(ui.notes.attrs['aria-expanded'], 'true');
  assert.equal(ui.notes.textContent, 'Hide results');
  for (const [id, row] of Object.entries({
    hud: {bmw: 'Turn shown and cleared', speed: 'Visible and working', signs: 'No sign at baseline', media: 'Worked as before'},
    cluster: {speed: 'Hidden or replaced', media: 'No list at baseline', stop: 'Unable to check'},
    panel: {apple: 'Current instruction changed', hidden: 'Change seen only on return'},
    card: {hidden: 'Route start or next cue only', stop: 'Hidden clear, no recheck'}
  })) {
    select(id);
    for (const [key, answer] of Object.entries(row)) choose(key, answer);
    rows[id] = row;
    summary(rows);
  }
  for (const id of ['cluster', 'card', 'hud', 'panel']) {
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
