// Compare the visible browser history to the existing independent Python simulator.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {execFileSync} = require('node:child_process');
const {test} = require('node:test');
const html = fs.readFileSync('docs/startup.html', 'utf8');

class Element {
  constructor() {
    this.children = [];
    this.hidden = this.disabled = false;
  }
  append(...children) { this.children.push(...children); }
  replaceChildren() { this.children.length = 0; }
  setAttribute(name, value) { assert.deepEqual([name, value], ['aria-hidden', 'true']); }
}
const ui = Object.create(null);
for (const [, id] of html.matchAll(/ id="([^"]+)"/g)) {
  assert.ok(!(id in ui));
  ui[id] = new Element();
}
const options = id => [...html.split('<select id="' + id + '">')[1].split('</select>')[0]
  .matchAll(/<option value="([^"]+)"/g)].map(m => m[1]);
ui.profile.value = options('profile')[0];
ui.policy.value = options('policy')[0];
ui.event.value = options('event')[0];
global.document = {
  getElementById(id) { assert.ok(ui[id], id); return ui[id]; },
  createElement() { return new Element(); }
};
require('../build/startup_script.js');

function click(id) {
  assert.equal(ui[id].disabled, false);
  ui[id].onclick();
}
function choose(profile) {
  ui.profile.value = profile;
  ui.profile.onchange();
}
function add(event) {
  ui.event.value = event;
  click('add');
}
const rows = ui.timeline.children;
const heading = () => ui.outcome.textContent;

test('the opening example, presets and replay command tell the same story', () => {
  assert.equal(rows.length, 4);
  assert.equal(heading(), 'Optional guidance suppressed');
  assert.equal(rows[3].children[3].children[1].textContent, 'Safe mode entered');
  assert.equal(ui.command.textContent,
    'python3 -I -B tools/startup_model.py base interrupted interrupted interrupted stable');
  click('undo');
  assert.equal(rows.length, 3);
  assert.match(ui.why.textContent, /unresolved/);
  click('fails');
  assert.equal(rows.length, 4);
  click('again');
  assert.equal(rows[6].children[3].children[1].textContent, 'Further warning');
  click('restart');
  assert.equal(rows.length, 6);
  assert.equal(heading(), 'Optional guidance unchanged');
  assert.match(ui.command.textContent, /planned running stable$/);
  click('undo');
  assert.match(ui.why.textContent, /planned restart/);
  click('edge');
  assert.equal(rows[0].children[1].children[1].textContent, '13/13 matching · 890 s');
  assert.equal(rows[1].children[1].children[1].textContent, '12/13 matching · 890 s');
  assert.equal(rows[2].children[2].children[1].textContent, 'Strikes · 1');
});

test('beta.7 has no baseline for either 6WA variant or unknown clusters', () => {
  click('fails');
  assert.deepEqual(options('profile'), ['base','base_hud','6wb','6wb_hud','hud_only','6wa','6wa_nohud','unknown']);
  for (const profile of [...options('profile'), 'unexpected']) {
    choose(profile);
    if (['unknown', '6wa', '6wa_nohud', 'unexpected'].includes(profile)) {
      assert.equal(ui.simulator.hidden, true);
      assert.equal(ui.unavailable.hidden, false);
      assert.equal(ui.command.textContent, '');
      assert.equal(rows.length, 0);
      assert.equal(ui.track.children.length, 0);
      assert.match(ui.reason.textContent, profile.startsWith('6wa') ? /6WA/ : /unconfirmed/);
    } else {
      assert.equal(ui.simulator.hidden, false);
      assert.equal(ui.unavailable.hidden, true);
      assert.equal(rows.length, 4);
      assert.equal(ui.command.textContent.split(' ')[4], profile);
    }
  }
  choose('base');
  assert.equal(rows.length, 4);
});

test('v1.1.0 must be chosen explicitly and cannot resolve unknown hardware', () => {
  const setPolicy = name => { ui.policy.value = name; ui.policy.onchange(); };
  assert.deepEqual(options('policy'), ['beta', 'stable', 'safe']);
  for (const profile of options('profile').slice(0, -1)) {
    choose(profile);
    for (const [policy, flag] of [['stable','--v1.1.0'], ['safe','--v1.1.0-safe']]) {
      setPolicy(policy);
      assert.equal(rows.length, 4);
      assert.equal(rows[0].children[3].children[0].textContent, policy === 'safe' ? 'Suppressed' : 'Unchanged');
      assert.equal(rows[3].children[3].children[1].textContent, policy === 'safe' ? 'Further warning' : 'Safe mode entered');
      assert.equal(ui.command.textContent,
        'python3 -I -B tools/startup_model.py ' + flag + ' ' + profile + ' interrupted interrupted interrupted stable');
      assert.match(ui.assumption.textContent, /v1.1.0/);
    }
    setPolicy('beta');
    assert.equal(ui.simulator.hidden, profile.startsWith('6wa'));
  }
  choose('6wa');
  setPolicy('safe');
  click('reset');
  add('planned');
  add('running');
  assert.equal(heading(), 'Waiting for the first start');
  add('stable');
  assert.equal(heading(), 'Optional guidance suppressed');
  assert.match(ui.why.textContent, /set before/);
  for (const p of ['stable', 'safe', 'unexpected']) {
    setPolicy(p);
    choose('unknown');
    assert.ok(ui.simulator.hidden);
    assert.equal(ui.command.textContent, '');
    assert.equal(rows.length, 0);
  }
  choose('base');
  assert.ok(ui.simulator.hidden);
  setPolicy('beta');
});

test('the sequence stays editable up to the CLI limit', () => {
  click('reset');
  for (const name of ['reset','undo']) assert.ok(ui[name].disabled);
  assert.ok(ui.replay.hidden);
  assert.equal(ui.command.textContent, '');
  assert.equal(heading(), 'Waiting for the first start');
  assert.match(ui.why.textContent, /Add an event/);
  for (let i=0; i<32; ++i) add('absent');
  assert.equal(rows.length, 32);
  assert.ok(ui.event.disabled && ui.add.disabled);
  assert.equal(ui.counter.textContent, '32 / 32 events');
  click('undo');
  assert.ok(!ui.event.disabled && !ui.add.disabled);
  add('stable');
  assert.equal(heading(), 'Optional guidance suppressed');
  assert.ok(!ui.replay.hidden);
  click('reset');
  assert.equal(rows.length, 0);
});

test('all four-event histories plus longer streaks match the beta.7 desktop model', () => {
  const reference = execFileSync('python3', ['-I', '-B', '-c', [
    'import itertools, json, runpy',
    'm = runpy.run_path("tools/startup_model.py")',
    'print(json.dumps(m["EVENTS"]))',
    'for events, n in [(m["EVENTS"], 4), (("stable", "interrupted"), 8)]:',
    '    for sequence in itertools.product(events, repeat=n):',
    '        print(json.dumps([sequence, list(m["replay"](sequence))]))'
  ].join('\n')], {encoding:'utf8', maxBuffer: 8 * 1024 * 1024}).trim().split('\n').map(s => JSON.parse(s));
  assert.deepEqual(options('event').sort(), reference.shift().sort());
  assert.equal(reference.length, 4096 + 256);
  for (const [sequence, expected] of reference) {
    if (rows.length) click('reset');
    sequence.forEach(add);
    assert.equal(rows.length, expected.length);
    assert.equal(ui.track.children.length, rows.length);
    rows.forEach((row, i) => {
      const line = expected[i];
      const [boot, readings, state, guidance] = row.children;
      if (sequence[i] === 'planned' || sequence[i] === 'running') {
        assert.equal(row.children.length, 2);
        assert.ok(line.startsWith(boot.textContent === 'Planned restart' ? 'Planned' : 'UI already running'));
        return;
      }
      const [, number, event, strikes, effect, result, note] = line.match(
        /^Boot (\d+) \(([-a-z]+)\) \| stored strikes (\d) \| optional guidance (\w+) \| ([^.]+)\.(.*)$/);
      assert.equal(event, sequence[i]);
      assert.equal(boot.children[0].textContent, 'Start ' + number);
      const [ticks, legend] = readings.children;
      assert.equal(ticks.children.length, 13);
      const lit = ticks.children.filter(tick => tick.className).length;
      assert.equal(lit, parseInt(legend.textContent, 10));
      assert.equal(lit === 13, result !== 'pending');
      if (lit === 13) assert.ok(legend.textContent.endsWith(result.slice(10, -1) + ' s'));
      assert.equal(state.children[0].textContent.toLowerCase(), result.split(' ')[0]);
      assert.equal(state.children[1].textContent, note ? 'Counter reset' : 'Strikes · ' + strikes);
      assert.equal(guidance.children[0].textContent.toLowerCase(), effect);
      assert.equal(guidance.children[1].textContent, note.includes('Entered') ? 'Safe mode entered'
        : note ? 'Further warning' : 'Optional guidance');
    });
  }
});
