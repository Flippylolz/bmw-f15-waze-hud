// Check the real public entry point and offline download without touching a
// user profile. The only server is a loopback fixture with two fixed paths.
const assert = require('node:assert/strict');
const { spawn } = require('node:child_process');
const { EventEmitter, once } = require('node:events');
const fs = require('node:fs');
const http = require('node:http');
const os = require('node:os');
const path = require('node:path');
const { pathToFileURL } = require('node:url');
const { setTimeout: delay } = require('node:timers/promises');

const prefix = '/bmw-f15-waze-hud/';
const page = fs.readFileSync('docs/cockpit.html');
const turn = fs.readFileSync('docs/assets/f15-waze-turn.png').toString('base64');
assert(page.includes('data:image/png;base64,' + turn), 'The native Mac turn is missing');
const filename = 'BMW-F15-Cockpit.html';
const mac = '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';

// Chrome's private pipe uses consecutive, zero-terminated JSON messages.
// There is no debugger port. Ignore message and console text in CI reports.
function browser(folder) {
  const processEnv = { HOME:os.homedir(), PATH:process.env.PATH, TMPDIR:os.tmpdir() };
  const chrome = spawn(process.platform === 'darwin' ? mac : 'google-chrome', [
    '--headless', '--no-startup-window', '--no-first-run', '--no-default-browser-check',
    '--disable-sync', '--disable-background-networking', '--disable-component-update',
    '--remote-debugging-pipe', '--user-data-dir=' + path.join(folder, 'profile')
  ], { env:processEnv, stdio:['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
  const events = new EventEmitter(), pending = new Map(), requests = [];
  let sessionId, id = 0, buf = '', exceptions = 0;
  let download = 'waiting';
  // A clean child exit is insufficient. We need an answer to every command
  // and a completed download. Close still follows a failed spawn.
  const exited = new Promise(resolve => chrome.once('close', resolve));
  const disconnected = new Promise((_, reject) => {
    const stop = () => reject(new Error('Chrome disconnected before preview verification finished'));
    chrome.once('error', stop);
    chrome.once('close', stop);
    chrome.stdio[3].on('error', stop);
    chrome.stdio[4].on('error', stop);
    chrome.stdio[4].once('end', stop);
  });
  chrome.stdio[4].setEncoding('utf8');
  chrome.stdio[4].on('data', chunk => {
    buf += chunk;
    let end;
    while ((end = buf.indexOf('\0')) !== -1) {
      const item = JSON.parse(buf.slice(0, end));
      buf = buf.slice(end + 1);
      if (item.id) {
        const { resolve, reject, method } = pending.get(item.id);
        pending.delete(item.id);
        if (item.error) reject(new Error('Browser command failed: ' + method));
        else resolve(item.result);
      } else if (item.method === 'Page.loadEventFired') events.emit('load');
      else if (item.method === 'Browser.downloadWillBegin') download = 'started';
      else if (item.method === 'Browser.downloadProgress') download = item.params.state;
      else if (item.method === 'Network.requestWillBeSent') {
        const url = item.params.request.url;
        if (/^https?:/.test(url)) requests.push(url);
      } else if (item.method === 'Network.webSocketCreated') requests.push('websocket');
      else if (item.method === 'Runtime.exceptionThrown') ++exceptions;
    }
  });
  function send(method, params = {}) {
    return new Promise((resolve, reject) => {
      pending.set(++id, { resolve, reject, method });
      chrome.stdio[3].write(JSON.stringify({ id, method, params, sessionId }) + '\0');
    });
  }
  async function inspect(fn, userGesture = false) {
    const { result, exceptionDetails } = await send('Runtime.evaluate', {
      expression:'(' + fn.toString() + ')()', returnByValue:true, awaitPromise:true, userGesture
    });
    if (exceptionDetails) throw new Error('Failed to inspect the preview page');
    return result.value;
  }
  async function navigate(url) {
    const loaded = once(events, 'load');
    assert(!(await send('Page.navigate', { url })).errorText, 'Navigation failed');
    await loaded;
  }
  async function open(url) {
    await navigate(url);
    assert(await inspect(() => !document.getElementById('deck').hidden &&
      document.getElementById('projection').naturalWidth === 286), 'Simulator did not start');
  }
  async function start() {
    await send('Browser.setDownloadBehavior', { behavior:'allow', downloadPath:folder, eventsEnabled:true });
    const target = await send('Target.createTarget', { url:'about:blank' });
    sessionId = (await send('Target.attachToTarget', { targetId:target.targetId, flatten:true })).sessionId;
    for (const domain of ['Page','Runtime','Network']) await send(domain + '.enable');
    await send('Page.bringToFront');
  }
  async function downloaded(file,expected=page) {
    // The final file is the acceptance criterion. A protocol event alone
    // cannot tell us whether Chrome made every byte available on disk.
    for (let attempt = 0; attempt < 150; ++attempt) {
      if (download === 'canceled') throw new Error('Chrome cancelled the download');
      try {
        const bytes = await fs.promises.readFile(file);
        if (bytes.length >= expected.length) {
          assert(expected.equals(bytes), 'Download differs from the checked HTML');
          return;
        }
      } catch (error) {
        if (error.code !== 'ENOENT') throw error;
      }
      await delay(100);
    }
    throw new Error('No complete offline file. Browser download state: ' + download);
  }
  async function close() {
    chrome.kill('SIGTERM');
    await exited;
  }
  return { start, send, inspect, navigate, open, downloaded, requests, errors:() => exceptions, close, disconnected };
}

// Install before the worksheet's first script. Never invoke a share sheet,
// open an external window or touch the system clipboard, even on regression.
function guardWorksheet() {
  let attempts = 0;
  const block = () => { ++attempts; return false; };
  for (const [target,key] of [[navigator,'share'],[navigator,'sendBeacon'],[window,'open'],
      [window,'fetch'],[XMLHttpRequest.prototype,'open'],[Storage.prototype,'setItem']])
    Object.defineProperty(target,key,{value:block});
  Object.defineProperty(navigator,'clipboard',{value:{write:block,writeText:block}});
  for (const type of ['securitypolicyviolation','copy','cut','submit']) {
    window.addEventListener(type,event=>{ block(); event.preventDefault(); },true);
  }
  Object.defineProperty(window,'worksheetPrivate',{get:()=>attempts===0});
}

async function checkParked(c,folder) {
  console.log('Chrome preview · verify four independent parked observations offline');
  const file = path.join(folder,'BMW-F15-Parked.html');
  const before = c.requests.length;
  assert(await c.inspect(() => {
    const anchor=document.getElementById('parked');
    if (!anchor || !anchor.offsetWidth || anchor.download!=='BMW-F15-Parked.html' ||
        !anchor.href.startsWith('data:text/html;charset=utf-8;base64,')) return false;
    anchor.click();
    return true;
  },true),'The offline cockpit did not offer the parked worksheet');
  await c.downloaded(file,fs.readFileSync('docs/parked.html'));
  const {identifier} = await c.send('Page.addScriptToEvaluateOnNewDocument',{
    source:'(' + guardWorksheet.toString() + ')()'
  });
  try {
    for (const [width,height] of [[320,740],[390,844],[730,800],[731,800],[1280,896]]) {
      await c.send('Emulation.setDeviceMetricsOverride',{width,height,mobile:width<691,deviceScaleFactor:1});
      // Reload the same file at each width. No earlier answers should survive.
      await c.navigate(pathToFileURL(file).href);
      const result = await c.inspect(async () => {
        const get = id=>document.getElementById(id);
        const controls = ['hud','cluster','panel','card'];
        const record = get('record');
        const media = get('media');
        const fits = () => document.documentElement.scrollWidth<=innerWidth+1 &&
          [...document.querySelectorAll('header,h1,.status,.guide,summary,button,label,select,textarea')].every(el=>{
            if (!el.clientWidth) return true;
            const box = el.getBoundingClientRect();
            return box.left>=-1 && box.right<=innerWidth+1 && el.scrollWidth<=el.clientWidth+3 &&
              (!el.matches('button,select') || box.height>=44);
          });
        const select = id=>{
          get(id).click();
          const factory = id==='hud'||id==='cluster';
          return controls.every(key=>get(key).getAttribute('aria-pressed')===String(key===id)) &&
            get('factoryRows').hidden!==factory && (media.clientHeight>0)===factory &&
            get('panelGuide').hidden===(id!=='panel') && get('cardGuide').hidden===(id!=='card') && fits();
        };
        const choose = (id,value)=>{
          const field = get(id);
          field.value=value;
          field.dispatchEvent(new Event('change',{bubbles:true}));
          return field.clientHeight>0 && field.value===value && fits();
        };
        const finding = (tone,title)=>get('status').dataset.tone===tone && get('finding').textContent===title;
        const fresh = ()=>[...document.querySelectorAll('select')].every(el=>el.value==='Unchecked');
        const complete = ()=>choose('apple','Current instruction changed') &&
          choose('visible','Turn and distance matched') && choose('hidden','Current cue changed, verified') &&
          choose('stop','Hidden clear, stayed clear');
        if (location.protocol!=='file:' || navigator.onLine || !window.worksheetPrivate ||
            document.querySelector('form,a,iframe,input,[download],[contenteditable]') ||
            !record.readOnly || !record.hidden || !fresh() || get('hud').getAttribute('aria-pressed')!=='true' ||
            record.value.split(' — Unchecked').length!==25) return 'initial state';
        if (!media || [...media.options].map(option=>option.textContent).join('|')!==
            'Unchecked|Worked as before|No list at baseline|Missing or changed') return 'media choices';
        const [factory,simulator] = [...document.querySelectorAll('.outputs [role=group]')].map(el=>el.getBoundingClientRect());
        if (innerWidth<=730 ? simulator.top<factory.bottom : simulator.left<factory.right) return 'output groups';
        if (!select('hud') || !choose('bmw','Turn shown and cleared') || !choose('speed','Visible and working') ||
            !choose('media','Worked as before') || !choose('signs','No sign at baseline') ||
            !complete() || !finding('check','BMW content unverified') ||
            !choose('signs','Visible and working') || !finding('seen','Change and hidden Stop observed'))
          return 'windshield';
        if (!choose('speed','Hidden or replaced') || !finding('hold','Stop the test') ||
            !choose('speed','Visible and working') || !choose('signs','Hidden or replaced') ||
            !finding('hold','Stop the test') || !choose('signs','Visible and working') ||
            !finding('seen','Change and hidden Stop observed')) return 'windshield priority';
        if (!choose('media','Unchecked') || !finding('check','BMW content unverified') ||
            !choose('media','No list at baseline') || !finding('check','BMW content unverified') ||
            !choose('media','Missing or changed') || !finding('hold','Stop the test') ||
            !choose('media','Worked as before') || !finding('seen','Change and hidden Stop observed'))
          return 'windshield media';
        if (!select('cluster') || !fresh() || !choose('media','Missing or changed') ||
            !finding('hold','Stop the test') || !choose('media','No list at baseline') ||
            !choose('speed','Hidden or replaced') ||
            !finding('hold','Stop the test') || !choose('speed','Visible and working') ||
            !choose('signs','Hidden or replaced') || !finding('hold','Stop the test')) return 'cluster';
        if (!select('panel') || !fresh() || !choose('hidden','Change seen only on return') ||
            !finding('check','Time of change unknown')) return 'navigation data';
        if (!select('card') || !fresh() || !get('cardGuide').innerText.includes('Content → Instruction Card'))
          return 'card setup';
        get('cardGuide').querySelector('summary').click();
        if (!get('cardGuide').querySelector('details').open || !fits() || !complete() ||
            !choose('hidden','Route start or next cue only') || !finding('check','Route activity observed') ||
            !choose('hidden','Current cue changed, verified') || !choose('stop','Cleared with Waze in front') ||
            !finding('check','Hidden Stop unverified') || !choose('stop','Hidden clear, stayed clear') ||
            !finding('seen','Change and hidden Stop observed')) return 'card evidence';
        get('notes').click();
        const sections = record.value.split('\n\n');
        if (record.hidden || !record.clientHeight || get('notes').getAttribute('aria-expanded')!=='true' ||
            !fits() || sections.length!==5 || !sections[1].includes('BMW road signs — Visible and working') ||
            !sections[1].includes('BMW media list — Worked as before') ||
            !sections[2].includes('BMW road signs — Hidden or replaced') ||
            !sections[2].includes('BMW media list — No list at baseline') ||
            !sections[3].includes('Waze behind Spotify — Change seen only on return') ||
            !sections[4].includes('Waze behind Spotify — Current cue changed, verified') ||
            sections.slice(3).some(text=>/BMW (speed readout|road signs|media list)/.test(text))) return 'local summary';
        get('reset').click();
        const reset = record.value.split('\n\n');
        if (!fresh() || reset[4].split(' — Unchecked').length!==5 ||
            sections.slice(0,4).some((text,i)=>text!==reset[i]) ||
            !select('panel') || get('hidden').value!=='Change seen only on return' ||
            !select('cluster') || media.value!=='No list at baseline' || !finding('hold','Stop the test') ||
            !select('hud') || media.value!=='Worked as before' ||
            !finding('seen','Change and hidden Stop observed')) return 'display isolation';
        get('reset').click();
        const factoryReset = record.value.split('\n\n');
        if (!fresh() || !factoryReset[1].includes('BMW media list — Unchecked') ||
            reset.some((text,i)=>i!==1 && text!==factoryReset[i]) ||
            !select('cluster') || media.value!=='No list at baseline' || !finding('hold','Stop the test'))
          return 'factory reset';
        get('notes').click();
        await new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve)));
        return record.hidden && get('notes').getAttribute('aria-expanded')==='false' &&
          window.worksheetPrivate && performance.getEntriesByType('resource').length===0 ? 'OK' : 'privacy';
      });
      assert.equal(result,'OK','Parked worksheet at '+width+' × '+height+' · '+result);
      assert.equal(c.requests.length,before,'Parked worksheet attempted a web request');
    }
  } finally {
    await c.send('Page.removeScriptToEvaluateOnNewDocument',{identifier});
  }
}

async function checkVehicleList(c) {
  console.log('Chrome preview · compare the eight BMW rows and six proposed entries offline');
  await c.inspect(async () => {
    await new Promise(resolve => {
      window.addEventListener('hashchange',resolve,{once:true});
      window.location.hash='#factory';
    });
  });
  // The four saved center-screen modes are layout candidates only. A working
  // preview at one of these sizes says nothing about a secondary display.
  const centerModes = [[711,480],[750,480],[800,480],[900,540]];
  for (const [width,height] of [[320,740],[390,844],[691,480],...centerModes,[960,540],[1280,896]]) {
    await c.send('Emulation.setDeviceMetricsOverride',{width,height,mobile:width<691,deviceScaleFactor:1});
    const result = await c.inspect(async () => {
      const get = id=>document.getElementById(id);
      const click = id=>get(id).click();
      const key = name=>document.dispatchEvent(new KeyboardEvent('keydown',{key:name,cancelable:true}));
      const order = ['settings','idrive','contents','profiles','status','technology','driving','manual'];
      const inserted = ['waze','map','flap','sound','burble','codes'];
      const updated = [...order.slice(0,5),...inserted,...order.slice(5)];
      const names = rows=>rows.map(row=>row.id.slice(8)).join(',');
      const visible = async (all,expected) => {
        await new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve)));
        const rows = [...document.querySelectorAll('.vehicle-row:not([hidden])')];
        const list = get('vehicle-list').getBoundingClientRect();
        const windowRows = rows.filter(row=>{
          const box = row.getBoundingClientRect();
          return box.top>=list.top-1 && box.bottom<=list.bottom+1;
        });
        if (names(rows)!==all.join(',') || names(windowRows)!==expected.join(',')) return false;
        if (windowRows.some(row=>row.scrollWidth>row.clientWidth+1 || row.scrollHeight>row.clientHeight+1)) return false;
        if (innerHeight<=540 && get('home').getBoundingClientRect().bottom+scrollY>innerHeight+1) return false;
        return document.documentElement.scrollWidth<=innerWidth && windowRows.includes(document.activeElement);
      };
      for (const lang of ['en','ru']) {
        get('bmw-language').value=lang;
        get('bmw-language').dispatchEvent(new Event('change'));
        click('mode-factory');
        key('Home');
        if (!get('vehicle-jump').hidden || !await visible(order,order.slice(0,6))) return lang+' first rows';
        key('End');
        if (!await visible(order,order.slice(2))) return lang+' last rows';
        click('vehicle-up');
        if (document.activeElement.id!=='vehicle-driving') return lang+' previous';
        click('vehicle-down');
        if (document.activeElement.id!=='vehicle-manual') return lang+' next';
        for (const mode of ['demo','prototype']) {
          click('mode-'+mode);
          if (get('vehicle-jump').hidden) return lang+' hidden shortcut';
          click('vehicle-jump');
          if (!await visible(updated,inserted) || document.activeElement.id!=='vehicle-waze') return lang+' '+mode;
          click('mode-factory');
          if (document.activeElement.id!=='vehicle-status' || get('vehicle-position').textContent!=='5 / 8') return lang+' status';
        }
      }
      return 'OK';
    });
    assert.equal(result,'OK','My Vehicle at '+width+' × '+height+' · '+result);
  }
}

async function checkDriver(c) {
  console.log('Chrome preview · keep sample BMW speed and signs separate from turns and handoff');
  await c.inspect(()=>{
    const get = id=>document.getElementById(id);
    get('bmw-language').value='en';
    get('bmw-language').dispatchEvent(new Event('change'));
    get('mode-demo').click();
    get('vehicle-waze').click();
  });
  for (const width of [320,390,690,691,980,1280]) {
    await c.send('Emulation.setDeviceMetricsOverride',{width,height:896,mobile:width<691,deviceScaleFactor:1});
    const result = await c.inspect(async ()=>{
      const get = id=>document.getElementById(id);
      const click = id=>get(id).click();
      const grid = get('route-grid'), hud = get('bmw-hud'), limit = get('bmw-limit');
      const speed = get('bmw-speed'), label = get('bmw-hud-label');
      const readout = speed.parentElement;
      const scenario = n=>{
        get('scenario').value=String(n);
        get('scenario').dispatchEvent(new Event('change'));
      };
      const visible = el=>el.checkVisibility({opacityProperty:true,visibilityProperty:true});
      const valid = (moving,surface,message='')=>{
        if (grid.dataset.view!=='driver' || grid.dataset.moving!==String(moving) ||
            speed.textContent!==(moving?'60':'0') || !readout.textContent.includes('km/h') ||
            limit.textContent.trim()!=='70' || limit.getAttribute('aria-label')!=='BMW sample speed limit 70 km/h' ||
            label.textContent!=='BMW sample') return false;
        const transform = getComputedStyle(get('speed-needle')).transform;
        const needle = new DOMMatrixReadOnly(transform==='none' ? undefined : transform);
        if (Math.abs(Math.atan2(needle.b,needle.a)*180/Math.PI-(moving?62.31:0))>.1) return false;
        if (['projection','local-hud','overlay'].some(id=>visible(get(id))!==(id===surface)) ||
            (message && get('handback').textContent!==message)) return false;
        const glass = hud.closest('.glass').getBoundingClientRect();
        const turn = get(surface).getBoundingClientRect();
        const sign = limit.getBoundingClientRect(), number = readout.getBoundingClientRect();
        if (sign.right>number.left || label.getBoundingClientRect().top<Math.max(sign.bottom,number.bottom) ||
            document.documentElement.scrollWidth>innerWidth+1) return false;
        // A fixed-width box can fit even when fallback-font text spills into the turn.
        const text = new Range();
        for (const el of [label,readout]) {
          text.selectNodeContents(el);
          const ink = text.getBoundingClientRect();
          if (ink.width<=0 || ink.right>turn.left+1 || (el===readout && ink.left<sign.right-1)) return false;
        }
        return [hud,limit,readout,speed,label].every(el=>{
          const box = el.getBoundingClientRect();
          return visible(el) && box.width>0 && box.height>0 && box.left>=glass.left &&
            box.right<=turn.left && box.top>=glass.top && box.bottom<=glass.bottom;
        });
      };
      scenario(0);
      click('reset');
      click('frame0');
      if (!valid(false,'projection')) return 'parked';
      click('view-toggle');
      if (grid.dataset.view!=='compare' || visible(hud)) return 'comparison';
      click('view-toggle');
      scenario(1);
      click('frame3');
      if (!valid(true,'projection')) return 'moving';
      click('frame4');
      if (!valid(true,'overlay','Turn clear')) return 'clear';
      click('frame0');
      click('takeover');
      if (!get('frame0').disabled || !valid(true,'overlay','Factory navigation')) return 'BMW priority';
      click('takeover');
      if (get('frame0').disabled || !valid(true,'overlay','Turn clear')) return 'handback';
      scenario(0);
      for (const blind of [false,true]) {
        click('open-png');
        get('blind').checked=blind;
        await get('demo-clip').onclick();
        if (grid.dataset.view!=='compare' || visible(hud)) return 'clip comparison';
        click('view-toggle');
        if (blind ? !valid(false,'overlay','Turn hidden') : !valid(false,'local-hud')) return 'local clip';
        click('open-png');
      }
      click('reset');
      return valid(false,'projection') ? 'OK' : 'reset';
    });
    assert.equal(result,'OK','Driver View at width '+width+' · '+result);
  }
}

async function verify(c, server, folder) {
  console.log('Chrome preview · start temporary profile');
  await c.start();
  server.listen(0, '127.0.0.1');
  await once(server, 'listening');
  const root = 'http://127.0.0.1:' + server.address().port + prefix;
  console.log('Chrome preview · load the hosted simulator');
  await c.open(root);
  assert(await c.inspect(() => document.getElementById('tile-map').naturalWidth===288),
    'Tile image did not load');
  assert(await c.inspect(async () => {
    const get = id=>document.getElementById(id);
    if (get('bmw-menu').hidden || get('bmw-language').value!=='en' ||
        document.activeElement!==get('bmw-vehicle')) return false;
    const car = new Image();
    car.src=getComputedStyle(get('vehicle-render')).backgroundImage.slice(5,-2);
    await car.decode();
    return car.src.startsWith('data:image/webp;') && car.naturalWidth===942 && car.naturalHeight===628;
  }), 'BMW landing page or embedded vehicle failed');
  console.log('Chrome preview · compare both menu languages across ten widths');
  for (const width of [320, 390, 590, 591, 690, 691, 895, 896, 1024, 1280]) {
    await c.send('Emulation.setDeviceMetricsOverride', {
      width, height:896, mobile:width < 691, deviceScaleFactor:1
    });
    const ok = await c.inspect(async () => {
      const get = id => document.getElementById(id);
      const fits = () => document.documentElement.scrollWidth <= innerWidth &&
        [...document.querySelectorAll('button, a, nav, figure, h1, h2, header, .id6-cap, .id6-body')].every(
          el => !el.clientWidth || el.scrollWidth <= el.clientWidth + 3);
      if (!fits() || get('save-offline').hidden || get('demo-badge').hidden) return false;
      get('nav-waze').click();
      const glass = document.querySelector('.glass').getBoundingClientRect();
      const source = get('source').getBoundingClientRect();
      if (innerWidth <= 690 ? source.top < glass.bottom : source.right > glass.right) return false;
      get('nav-home').click();
      const carousel = ids => {
        const cards=[...document.querySelectorAll('.id6-tile:not([hidden])')];
        if (cards.map(card=>card.id.slice(4)).join(',')!==ids || !fits()) return false;
        const bounds=cards.map(card=>card.getBoundingClientRect());
        return bounds.every((box,i)=>box.width>0 && box.height>0 && (!i ||
          (innerWidth<=590 ? box.top>=bounds[i-1].bottom : box.left>=bounds[i-1].right)));
      };
      for (const lang of ['ru','en']) {
        get('bmw-language').value=lang;
        get('bmw-language').dispatchEvent(new Event('change'));
        if (get('cap-vehicle').textContent!==(lang==='en'?'My Vehicle':'Мой автомобиль')) return false;
        get('nav-waze').click();
        const demo = get('turn-example'), result = get('turn-result');
        const original = get('projection').src;
        if (demo.hidden || demo.open || demo.lang!==lang ||
            get('turn-result-text').textContent!==(lang==='en'?'Turn right in 100 m':'Направо через 100 м')) return false;
        demo.querySelector('summary').click();
        await result.decode();
        if (!demo.open || !fits() || !result.clientWidth || result.naturalWidth!==286 || result.naturalHeight!==150 ||
            !result.src.startsWith('data:image/png;base64,') || result.getBoundingClientRect().top <
            get('demo-route').getBoundingClientRect().bottom) return false;
        if (!get('stage-match').checked || getComputedStyle(result).visibility!=='visible') return false;
        // Selecting a recorded stage must leave the separate route and BMW controls untouched.
        for (const [step,heading] of [['first','waiting'],['match','result-text'],['expiry','expired'],
                                      ['bmw','factory'],['match','result-text']]) {
          const label = get('turn-'+step+'-label');
          const radio = get('stage-'+step);
          label.click();
          const only = [...demo.querySelectorAll('h2')].filter(el=>el.clientHeight);
          if (!radio.checked || label.clientHeight<42 || label.scrollWidth>label.clientWidth+1 ||
              only.length!==1 || only[0]!==get('turn-'+heading) || !fits() ||
              (getComputedStyle(result).visibility==='visible')!==(step==='match') ||
              get('projection').src!==original || get('takeover').getAttribute('aria-checked')!=='false') return false;
        }
        if (!get('turn-expiry-info').textContent.includes(lang==='en'?'1,200 ms':'1 200 мс')) return false;
        demo.querySelector('summary').click();
        if (demo.open || get('projection').src!==original) return false;
        const rehearsal=get('rehearsal'), preview=get('rehearsal-image');
        const toggle=()=>new Promise(resolve=>{
          rehearsal.addEventListener('toggle',resolve,{once:true});
          get('rehearsal-summary').click();
        });
        if (rehearsal.open || rehearsal.hidden || rehearsal.lang!==lang) return false;
        await toggle();
        if (!rehearsal.open || get('rehearsal-prev-label').textContent!==(lang==='en'?'Previous':'Назад')) return false;
        const lifetimes=[0,1200,0,1200,1,0,0,1200,0,0,0,1200];
        for (const [i,ms] of lifetimes.entries()) {
          if (ms) await preview.decode();
          if (!fits() || get('rehearsal-slider').value!==String(i+1) || get('rehearsal-life').value!==ms ||
              preview.hidden!==(ms===0) || (ms && (preview.naturalWidth!==286 || preview.naturalHeight!==150)) ||
              get('rehearsal-next').clientHeight<42 || get('rehearsal-slider').clientWidth<75 ||
              get('projection').src!==original || get('takeover').getAttribute('aria-checked')!=='false') return false;
          get('rehearsal-next').click();
        }
        await toggle();
        if (rehearsal.open || get('rehearsal-slider').value!=='1') return false;
        get('nav-home').click();
        if (!carousel('media,vehicle,connected')) return false;
        get('bmw-next').click();
        if (!carousel('phone,maps,notices')) return false;
        for(const view of ['notices','phone','connected','media']) {
          if(view==='connected') get('bmw-previous').click();
          get('bmw-'+view).click();
          if (get('bmw-details').hidden || !fits()) return false;
          get('bmw-back').click();
          if (document.activeElement!==get('bmw-'+view)) return false;
        }
        get('bmw-vehicle').click();
        if (!fits() || get('bmw-features').hidden || document.activeElement!==get('vehicle-status')) return false;
        get('vehicle-codes').click();
        for (const id of ['paste','example','import','keep-baseline','paste','example','import']) get(id).click();
        if (!fits() || get('code-compare').lang!==lang || get('code-table').hidden ||
            get('code-rows').childElementCount!==3 || !get('review').hidden ||
            get('code-rows').firstElementChild.lastElementChild.textContent!==(lang==='en'?'Changed':'Изменён')) return false;
        get('forget-baseline').click();
        if (!get('code-table').hidden || get('code-rows').childElementCount || get('entries').childElementCount!==2) return false;
        get('reset').click();
        get('back-2').click();
        get('bmw-back').click();
      }
      get('bmw-shortcuts').click();
      const tiles = [...get('tiles').children];
      if (!fits() || tiles.length!==3 || get('home').hidden || get('tile-map').src!==get('source').src) return false;
      const bounds = tiles.map(tile=>tile.getBoundingClientRect());
      if (innerWidth <= 690 ? bounds[2].top < bounds[1].bottom : bounds[2].left < bounds[1].right) return false;
      const activeTurn = get('projection').src;
      get('open-bmw').click();
      if (!fits() || get('bmw-menu').hidden || document.activeElement!==get('bmw-vehicle')) return false;
      get('bmw-vehicle').click();
      get('vehicle-status').click();
      if (!fits() || get('bmw-status').hidden || get('bmw-samples').hidden) return false;
      get('bmw-back').click();
      if (document.activeElement!==get('vehicle-status')) return false;
      for (const [view,target,index] of [
        ['waze','nav-waze',0],['map','row-map',1],['flap','row-flap',1],
        ['sound','row-sound',1],['burble','row-burble',1],['codes','nav-faults',2]
      ]) {
        get('vehicle-'+view).click();
        if (!fits() || get('ask').open || get('entries').childElementCount ||
            document.activeElement!==get(target) || get('entry-'+index).hidden) return false;
        get('back-'+index).click();
        if (get('bmw-features').hidden || document.activeElement!==get('vehicle-'+view)) return false;
      }
      get('mode-prototype').click();
      for (const view of ['waze','map','flap','sound','burble','codes']) {
        get('vehicle-'+view).click();
        if (!fits() || get('bmw-entry').hidden || !get('value-'+view).hidden ||
            get('menu-title').textContent!==get('feature-'+view).textContent) return false;
        if (view==='codes') {
          if (!get('entry-page').disabled || !get('entry-list').hidden) return false;
          get('entry-read').click();
          if (!fits() || get('sample-code3').textContent!=='A00400 Stored') return false;
          get('entry-page').click();
          if (get('sample-code0').textContent!=='A00500 Stored' || !get('sample-row1').hidden) return false;
        } else if (view!=='waze') {
          if (get('entry-model').textContent!=='Unknown') return false;
          get('entry-refresh').click();
          if (!fits() || get('entry-model').textContent==='Unknown') return false;
        } else {
          if (!get('entry-refresh').hidden || !get('entry-read').hidden || get('sample-source').hidden) return false;
          get('sample-turn').click();
          if (get('entry-model').textContent!=='Waze guidance active') return false;
        }
        get('bmw-back').click();
        if (get('bmw-features').hidden || document.activeElement!==get('vehicle-'+view)) return false;
      }
      get('mode-demo').click();
      get('bmw-back').click();
      get('bmw-next').click();
      get('bmw-maps').click();
      if (!fits() || get('bmw-navigation').hidden || get('projection').src!==activeTurn) return false;
      if (get('takeover').getAttribute('aria-checked')!=='false') return false;
      get('bmw-back').click();
      if (document.activeElement!==get('bmw-maps')) return false;
      get('bmw-previous').click();
      get('bmw-shortcuts').click();
      if (document.activeElement!==get('tile-0') || get('app-menu').hidden) return false;
      get('tile-0').click();
      get('reset').click(); // Begin a fresh, parked readback for the row-focus check.
      get('frame3').click();
      const src = get('projection').src;
      get('view-toggle').click();
      if (!fits() || get('route-grid').dataset.view !== 'compare') return false;
      get('takeover').click();
      if (!get('open-png').disabled || !get('frame3').disabled || !get('projection').hidden ||
          !get('turn-example').hidden || !get('rehearsal').hidden) return false;
      get('takeover').click();
      if (!get('projection').hidden || get('frame3').disabled) return false;
      get('frame3').click();
      get('fav4').click();
      const wide = innerWidth >= 981;
      if (!fits() || document.activeElement!==get('row-flap') || get('ask').open) return false;
      document.dispatchEvent(new KeyboardEvent('keydown',{key:'ArrowLeft'}));
      if (document.activeElement!==get('choice3') || get('ask').open) return false;
      if ((get('split-turn').offsetWidth>0)!==wide || (get('turn-shortcut').offsetWidth>0)===wide) return false;
      if (get('split-image').src!==get('source').src || !get('split-next').hidden) return false;
      get('edit-options').click();
      if (!get('options').open || !fits()) return false;
      get('split-mode').value='arrow';
      get('options-save').click();
      get('fav7').click();
      if (get('entries').childElementCount || get('split-icon').getAttribute('href')!=='#left') return false;
      if (!fits() || get('split-arrow').hidden) return false;
      get(wide ? 'split-turn' : 'turn-shortcut').click();
      get('view-toggle').click();
      const current = get('route-grid').dataset.view === 'driver' && get('projection').src === src;
      get('open-png').click();
      if (!fits() || !get('photo').open) return false;
      get('blind').click();
      await get('demo-clip').onclick();
      if (!fits() || get('clip-bar').hidden || get('local-source').hidden || !get('local-hud').hidden ||
          !get('turn-example').hidden || !get('rehearsal').hidden) return false;
      if (get('reveal-clip').disabled!==true || get('expect-turn').disabled) return false;
      get('open-png').click();
      get('reset').click();
      return current && get('deck').dataset.split==='map';
    });
    assert(ok, 'Preview layout failed at width ' + width);
  }
  console.log('Chrome preview · check the download link and activate it');
  // The compositor may still be using an earlier viewport. Check layout
  // hit testing, then activate the actual anchor as a user gesture once.
  const href = await c.inspect(() => {
    const anchor = document.getElementById('save-offline');
    const box = anchor.getBoundingClientRect();
    const hit = document.elementFromPoint(box.x + box.width/2, box.y + box.height/2);
    if (!hit || !anchor.contains(hit) || !anchor.hasAttribute('download')) return null;
    if (anchor.href !== new URL('./cockpit.html', location.href).href) return null;
    anchor.click();
    return anchor.href;
  }, true);
  assert.equal(href, root + 'cockpit.html');
  const file = path.join(folder, filename);
  await c.downloaded(file);
  console.log('Chrome preview · reopen the exact download with the network disabled');
  server.close();
  await c.send('Network.emulateNetworkConditions', {
    offline:true, latency:0, downloadThroughput:0, uploadThroughput:0
  });
  await c.open(pathToFileURL(file).href+'#menu');
  assert(await c.inspect(() => {
    const get = id => document.getElementById(id);
    if (!get('save-offline').hidden || get('offline-tag').hidden || !get('project-links').hidden) return false;
    if (get('frame0').getAttribute('aria-pressed') !== 'true') return false;
    if (get('home').hidden || document.activeElement!==get('tile-0')) return false;
    get('sort-tiles').click();
    get('tile-prev').click();
    if (get('tiles').lastElementChild.id !== 'tile-0') return false;
    get('sort-tiles').click();
    get('reset').click();
    if (get('tiles').firstElementChild.id !== 'tile-0') return false;
    get('edit-options').click();
    get('fav-destination').value='7';
    get('fav-destination').dispatchEvent(new Event('change'));
    get('options-save').click();
    document.dispatchEvent(new KeyboardEvent('keydown',{key:'1'}));
    if (get('faults').hidden || get('entries').childElementCount || get('ask').open) return false;
    get('reset').click();
    for (const id of ['bmw-shortcuts', 'tile-1', 'choice7', 'confirm']) get(id).click();
    if (get('map').textContent !== 'Map 4' || get('tile-slot').textContent!=='Map 4') return false;
    get('back-1').click();
    if (document.activeElement!==get('tile-1')) return false;
    get('tile-2').click();
    get('read').click();
    if (get('entries').childElementCount !== 3 || !get('tile-quality').textContent.includes('3 codes')) return false;
    get(innerWidth>=981 ? 'split-turn' : 'turn-shortcut').click();
    return !get('navigation').hidden && get('recovery').hidden;
  }), 'Offline controls failed');
  assert(await c.inspect(async () => {
    const demo = document.getElementById('turn-example');
    const result = document.getElementById('turn-result');
    demo.querySelector('summary').click();
    await result.decode();
    document.getElementById('stage-match').focus();
    return demo.open && result.clientWidth>0 && result.naturalWidth===286;
  }), 'Offline Waze banner example failed');
  const original = await c.inspect(() => document.getElementById('projection').src);
  for (const [key,expected] of [['ArrowLeft','first'], ['ArrowRight','match'],
                                ['ArrowRight','expiry'], ['ArrowRight','bmw']]) {
    for (const type of ['keyDown','keyUp']) {
      await c.send('Input.dispatchKeyEvent',{type,key,code:key,windowsVirtualKeyCode:key==='ArrowLeft'?37:39});
    }
    assert.equal(await c.inspect(() => document.querySelector('.turn-stages input:checked').id),
                 'stage-'+expected, 'Offline keyboard selection failed');
  }
  assert.equal(await c.inspect(() => document.getElementById('projection').src),original,'Stage controls changed route');
  assert(await c.inspect(() => {
    document.querySelector('#turn-example summary').click();
    document.getElementById('reset').click();
    return document.getElementById('stage-match').checked;
  }), 'Reset did not restore the confirmed example');
  console.log('Chrome preview · scrub the offline route through the 1,200 ms deadline');
  assert(await c.inspect(async () => {
    await new Promise(resolve=>{
      window.addEventListener('hashchange',resolve,{once:true});
      window.location.hash='#rehearsal';
    });
    return document.getElementById('rehearsal').open && document.activeElement.id==='rehearsal-slider';
  }), 'Offline rehearsal link did not open the timeline');
  for (const [key,code,value,remaining] of [['ArrowRight',39,2,1200],['ArrowRight',39,3,0],
      ['ArrowRight',39,4,1200],['ArrowRight',39,5,1],['ArrowRight',39,6,0],['ArrowLeft',37,5,1],
      ['End',35,12,1200],['Home',36,1,0]]) {
    for (const type of ['keyDown','keyUp']) {
      await c.send('Input.dispatchKeyEvent',{type,key,code:key,windowsVirtualKeyCode:code});
    }
    assert.deepEqual(await c.inspect(() => [Number(document.getElementById('rehearsal-slider').value),
      document.getElementById('rehearsal-life').value,document.getElementById('projection').src]),
      [value,remaining,original],'Offline route rehearsal changed the wrong view');
  }
  assert(await c.inspect(async () => {
    const get = id => document.getElementById(id);
    get('open-png').click();
    get('blind').click();
    await get('demo-clip').onclick();
    for (let n=1;n<=5;n++) {
      if (!get('local-hud').hidden || get('local-source').hidden ||
          Number(get('frame-slider').value)!==n) return false;
      await get(n===5 ? 'expect-clear' : 'expect-turn').onclick();
    }
    if (get('reveal-clip').disabled) return false;
    await get('reveal-clip').onclick();
    const labels = decodeURIComponent(get('save-labels').href.split(',')[1]);
    if (labels!=='1\n1\n1\n1\n0\n' || get('label-count').textContent!=='0 of 5 differ') return false;
    if (get('local-hud').hidden || get('local-source').hidden) return false;
    get('takeover').click();
    if (get('save-labels').hasAttribute('href') || !get('clip-bar').hidden) return false;
    get('takeover').click();
    if (!get('projection').hidden) return false;
    get('open-png').click();
    const data = new DataTransfer();
    data.items.add(new File([new Uint8Array(64800).fill(128)],'blank.i420'));
    get('clip-picker').files=data.files;
    await get('clip-picker').onchange();
    if (!get('local-hud').hidden || get('local-source').hidden || get('frame-slider').max!=='1') return false;
    if (get('local-source').getContext('2d').getImageData(0,0,1,1).data[0]!==128) return false;
    get('open-png').click();
    return ['local-source','local-hud'].every(id=>{
      const el=get(id);
      return el.hidden && el.getContext('2d').getImageData(0,0,el.width,el.height).data.every(n=>n===0);
    });
  }), 'Offline clip review failed');
  assert(await c.inspect(async () => {
    const get = id => document.getElementById(id);
    await new Promise(resolve => {
      window.addEventListener('hashchange',resolve,{once:true});
      window.location.hash='#bmw';
    });
    if (get('bmw-menu').hidden || document.activeElement!==get('bmw-vehicle')) return false;
    get('bmw-next').click();
    get('bmw-maps').click();
    get('bmw-guide').click();
    if (!get('projection').hidden || !get('frame0').disabled) return false;
    get('bmw-guide').click();
    document.dispatchEvent(new KeyboardEvent('keydown',{key:'Escape'}));
    if (get('bmw-menu').hidden || document.activeElement!==get('bmw-maps')) return false;
    get('bmw-carplay').click();
    if (get('navigation').hidden || !get('projection').hidden || get('frame0').disabled) return false;
    get('frame3').click();
    return !get('projection').hidden && get('recovery').hidden;
  }), 'Offline BMW menu handoff failed');
  await c.open(pathToFileURL(file).href);
  assert(await c.inspect(() => !document.getElementById('bmw-menu').hidden &&
    document.activeElement.id==='bmw-vehicle'), 'Offline launch lost the BMW menu');
  assert(await c.inspect(async () => {
    const get=id=>document.getElementById(id);
    await new Promise(resolve=>{
      window.addEventListener('hashchange',resolve,{once:true});
      window.location.hash='#vehicle';
    });
    if (get('bmw-features').hidden || document.activeElement!==get('vehicle-status')) return false;
    get('vehicle-codes').click();
    if (get('faults').hidden || get('ask').open || get('entries').childElementCount) return false;
    get('back-2').click();
    return document.activeElement===get('vehicle-codes') && !get('bmw-features').hidden;
  }), 'Offline My Vehicle link failed');
  assert(await c.inspect(async () => {
    const get=id=>document.getElementById(id);
    await new Promise(resolve=>{
      window.addEventListener('hashchange',resolve,{once:true});
      window.location.hash='#prototype';
    });
    if (get('mode-prototype').getAttribute('aria-pressed')!=='true') return false;
    get('vehicle-flap').click();
    get('entry-refresh').click();
    if (get('entry-model').textContent!=='Auto') return false;
    await new Promise(resolve=>setTimeout(resolve,2200));
    if (get('entry-model').textContent!=='Unknown') return false;
    get('bmw-back').click();
    get('vehicle-flap').click();
    get('entry-refresh').click();
    return get('entry-model').textContent==='Auto' && !get('ask').open;
  }), 'Offline read-only entry did not refresh, expire and reopen');
  await checkVehicleList(c);
  const before = c.requests.length;
  await checkDriver(c);
  assert.equal(c.requests.length,before,'Driver View attempted an offline web request');
  await checkParked(c,folder);
  assert.equal(c.errors(), 0);
  assert(c.requests.every(url => url === root || url === root + 'cockpit.html'), 'Unexpected web request');
}

async function run() {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'f15-preview-'));
  const server = http.createServer((request, response) => {
    if (request.url === prefix || request.url === prefix + 'cockpit.html') {
      response.writeHead(200, { 'Content-Type':'text/html; charset=utf-8' });
      response.end(page);
    } else {
      response.writeHead(404);
      response.end();
    }
  });
  let c, timer;
  try {
    c = browser(folder);
    await Promise.race([
      verify(c, server, folder),
      c.disconnected,
      new Promise((_, reject) => {
        timer = setTimeout(() => reject(new Error('Browser test timeout')), 45000);
      })
    ]);
  } finally {
    clearTimeout(timer);
    if (server.listening) server.close();
    if (c) await c.close();
    fs.rmSync(folder, { recursive:true, force:true });
  }
}
// An unresolved promise alone cannot keep Node alive. Only the successful
// completion of verification and cleanup can make this command pass.
process.exitCode = 1;
run().then(() => {
  console.log('Chrome preview passed. Both layouts, exact download and disconnected use verified.');
  process.exitCode = 0;
}).catch(error => {
  console.error(error.message);
});
