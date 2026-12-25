// 3D models, drawn by F3D (https://f3d.app) if it is installed: a view of the one in focus, opened with Space, and pictures of those that
// Windows shows only an icon for. The view is a program of its own, view3d.exe, that build.ps1 makes when it finds F3D.

// ---------- pictures ----------
// F3D's own thumbnails, when they are turned on in Windows, still come first; these step in where they give up, such as on very large models.
const TYPES = '.fbx .obj .glb .gltf .usd .usda .usdc .usdz .abc .stl .ply .dae .3ds .3mf .step .stp .iges .igs .off .x'.split(' ');
const SIZE = 512, MOST = 60;  // MOST: how many may wait. Those asked for longest ago have been scrolled past
const queue = [];
let exe = '', busy = false;

async function find() {
  const out = async (args) => { try { const r = await app.exec(args); return r.code ? '' : r.output; } catch (e) { return ''; } };
  const known = (await out(['reg', 'query', 'HKCR\\CLSID\\{F3D0F3D0-7D37-4CCC-8999-4FDDDEBC5BE6}\\InprocServer32', '/ve'])).match(/[A-Z]:\\.*F3DShellExtension\.dll/i);  // where its thumbnails for Windows are
  const near = known ? [known[0].slice(0, known[0].lastIndexOf('\\'))] : [];
  const path = (await out(['where', 'f3d-console'])).split(/\r?\n/)[0].trim();
  for (const p of near.concat(app.env('ProgramFiles') + '\\F3D\\bin').map(d => d + '\\f3d-console.exe').concat(path)) if (p && app.exists(p)) return p;
  return '';
}
async function work() {
  if (busy) return;
  busy = true;
  for (let job; (job = queue.pop());) {
    let ok = false;
    try {
      const run = app.exec([exe, job.path, '--no-config', '--output', job.to, '--resolution', SIZE + ',' + SIZE, '--no-background', '--anti-aliasing', '--tone-mapping']);
      const r = await Promise.race([run, app.sleep(60000)]);
      const made = r && !r.code && app.exists(job.to) ? app.list(job.to.slice(0, job.to.lastIndexOf('\\'))).filter(i => i.path.toLowerCase() === job.to.toLowerCase())[0] : null;
      ok = !!made && made.size > 2000;  // smaller ones are empty
    } catch (e) { app.log(job.path, String(e && e.message || e)); }
    if (!ok) app.writeText(job.to, '');  // so that it isn't tried again until the model changes
    job.done();
  }
  busy = false;
}
app.on('start', async () => {
  exe = await find();
  if (!exe) return;
  app.pictures({ types: TYPES, make: (path, to) => new Promise(done => { queue.push({ path, to, done }); if (queue.length > MOST) queue.shift().done(); work(); }) });
});

// ---------- the view ----------
const VIEWER = app.env('TANDEM_VIEW3D') || app.dataFolder.replace(/\\[^\\]+\\?$/, '') + '\\view3d.exe';
const PICTURES = '*.png;*.jpg;*.jpeg;*.tif;*.tiff;*.tga;*.bmp;*.webp;*.dds;*.psd;*.exr', BESIDE = ['textures', 'texture', 'maps', 'materials', 'images', 'tex'];
const leaf = (p) => p.slice(p.replace(/\//g, '\\').lastIndexOf('\\') + 1), parent = (p) => p.slice(0, p.lastIndexOf('\\')), low = (p) => p.replace(/\//g, '\\').toLowerCase();
const stemOf = (p) => leaf(p).replace(/\.[^.]+$/, ''), extOf = (p) => (/\.[^.\\]+$/.exec(p) || [''])[0].toLowerCase();
let P = null, now = '', mats = [], turn = 0, how = 'ball', wires = false, plain = false, meshy = false;  // meshy: a model is shown, which has wires to see
let sky = app.store.get('light', ''), behind = app.store.get('backdrop', false), angle = app.store.get('turn', 0), trial = '', skies = [], choosing = false;  // sky: the HDRI that lights it, or '' for the studio; trial: one that is only being looked at

// Of the sizes one HDRI comes in, the smallest that is still sharp enough behind a model
function skyIn(f) {
  const size = (p) => +(/(?:^|[^a-z0-9])0*(\d{1,2})k(?![a-z0-9])/i.exec(stemOf(p)) || [0, 0])[1], l = (f.files && f.files.length ? f.files : [f.path]).filter(p => /\.(hdr|exr)$/i.test(p)).sort((a, b) => size(a) - size(b));
  return l.filter(p => size(p) >= 2)[0] || l[l.length - 1] || f.path;
}
// What the view can show of a file or a tile: a model, or a material by its maps
function subject(f) {
  if (!f || f.isDir) return null;
  if (TYPES.indexOf(extOf(f.path)) >= 0) return { path: f.path };
  if (extOf(f.path) === '.hdr' || f.kind === 'HDRI') return { path: skyIn(f), light: true, name: f.label || stemOf(f.path) };
  const maps = f.files && f.files.length > 1 && app.shared('maps') ? app.shared('maps')(f.files.map(p => ({ path: p }))) : {};
  return maps.color || maps.normal ? { path: f.path, maps, name: f.label || stemOf(f.path) } : null;
}
// Words that say nothing about which material it is
const plainName = (s) => s.toLowerCase().replace(/\.\d{3}$/, '').replace(/^(mi?|mat|t|tex)_/, '').replace(/material|_mat\b|\bmat\b|texture/g, '').replace(/[^a-z0-9\u0080-\uffff]/g, '');

// Finds the maps of each material: those the model names, the rest of the set they are from, or a set with the name of the material.
async function dress(path) {
  const setsIn = app.shared('texture sets'), dir = parent(path), out = mats.map(m => ({}));
  if (!setsIn) return out;
  const dirs = [dir].concat(BESIDE.map(b => parent(dir) + '\\' + b).filter(d => low(d) !== low(dir) && app.exists(d)));
  mats.forEach(m => { for (const k in m.maps) { const d = parent(m.maps[k].replace(/\//g, '\\')); if (d && !dirs.some(x => (low(d) + '\\').indexOf(low(x) + '\\') === 0)) dirs.push(d); } });
  const files = await app.find({ dirs, names: PICTURES, kind: 'files', limit: 3000 }), by = {}, sets = [];
  files.forEach(f => { const d = parent(f.path); (by[d] = by[d] || []).push(f); });
  for (const d in by) setsIn(d, by[d]).forEach(s => { s.key = plainName(s.name); sets.push(s); });
  const owner = {}, stems = {};
  sets.forEach(s => s.files.forEach(f => { owner[low(f.path)] = s; stems[stemOf(f.path).toLowerCase()] = s; }));
  const full = sets.filter(s => !s.lone), models = app.list(dir).filter(f => TYPES.indexOf(extOf(f.path)) >= 0).length, whole = plainName(stemOf(path)), used = [];
  const pick = (m) => {
    const linked = ['color', 'normal', 'rough', 'metal'].map(k => m.maps[k] && owner[low(m.maps[k])]).filter(s => s)[0] || m.names.map(n => stems[stemOf(n).toLowerCase()]).filter(s => s)[0];
    if (linked) return linked;
    const key = plainName(m.name), near = (l) => l.sort((a, b) => a.key.length - b.key.length)[0];
    if (key) {
      const same = sets.filter(s => s.key === key);
      if (same.length) return same.filter(s => !s.lone)[0] || same[0];
      const part = key.length > 2 && near(sets.filter(s => !s.plain && s.key.length > key.length && (s.key.slice(-key.length) === key || (key.length > 4 && s.key.indexOf(key) >= 0)))) || full.filter(s => s.key.length > 4 && key.indexOf(s.key) >= 0)[0];
      if (part) return part;
    }
    return null;
  };
  const found = mats.map(m => { const s = pick(m); if (s) used.push(s); return s; });
  // A model with one material takes the set with its own name, or the only one there.
  if (mats.length === 1 && !found[0]) found[0] = full.filter(s => s.key && s.key === whole)[0] || (whole.length > 3 && full.filter(s => s.key.indexOf(whole) >= 0 || (s.key.length > 3 && whole.indexOf(s.key) >= 0))[0]) || (full.length === 1 && models === 1 ? full[0] : null);
  const one = app.shared('maps');
  mats.forEach((m, i) => {
    const s = found[i];
    if (s) for (const k in s.maps) out[i][k] = s.maps[k];
    for (const k in m.maps) {  // what the model says wins, but its name still tells which way it is meant
      const p = m.maps[k].replace(/\//g, '\\');
      if (!p) { delete out[i][k]; continue; }  // it is inside the model
      if (out[i][k] && low(out[i][k].path) === low(p)) continue;
      const own = one([{ path: p }])[k];
      out[i][k] = own || { path: p, at: 0, invert: false };
    }
  });
  return out;
}
const say = (s) => { if (P) P.status((now ? leaf(now) : '') + (s ? '  \u00b7  ' + s : '')); };
function sendMaps(i, maps) { for (const k in maps) P.say('model', 'map', i, k, maps[k].path, maps[k].at || 0, maps[k].invert ? 1 : 0); }
async function heard(line) {
  const a = line.split('\t'), mine = turn;
  if (a[0] === 'material') {
    const m = { name: a[2] || '', maps: {}, names: [] };
    for (let i = 3; i + 1 < a.length; i += 2) if (a[i] === 'name') m.names.push(a[i + 1]); else m.maps[a[i]] = a[i + 1];
    mats[+a[1]] = m;
  } else if (a[0] === 'turn') angle = +a[1];
  else if (a[0] === 'ready' && a[1] && low(a[1]) === low(now)) {
    if (mats.length) {
      let maps = [];
      try { maps = await dress(now); } catch (e) { app.log(now, String(e && e.stack || e)); }  // without them, then
      if (!P || mine !== turn) return;
      maps.forEach((m, i) => sendMaps(i, m));
    }
    P.say('model', 'show');
  } else if (a[0] === 'info') say(a[1] + '  \u00b7  ' + (+a[2] === 1 ? '1 material' : a[2] + ' materials') + (+a[3] ? '' : ', no textures found'));
  else if (a[0] === 'failed') say('F3D can\u2019t show this one');
}
function show(s) {
  turn++;
  now = s.path; mats = [];
  P.show(['ball', 'sheet'], !!s.maps);
  P.show(['plain', 'wires'], meshy = !s.maps && !s.light);
  P.show(['use'], !!s.light);
  trial = s.light ? s.path : '';
  relight();
  looks();
  if (s.light) { P.say('model', 'light'); say(''); return; }
  if (s.maps) {
    now = s.name;
    P.say('model', 'read', '');
    sendMaps(0, s.maps);
    P.say('model', how);
    const names = { color: 'color', normal: 'normal', rough: 'roughness', metal: 'metalness', dark: 'occlusion', glow: 'emission', see: 'opacity' };
    say(Object.keys(names).filter(k => s.maps[k]).map(k => names[k]).join(', '));
  } else { say(''); P.say('model', 'read', now); }
}
// ---------- the light ----------
let lit = null;
function relight() {
  const path = trial || (sky && app.exists(sky) ? sky : ''), shown = !!trial || behind;
  if (lit && lit.path === path && lit.shown === shown) return;
  P.say('model', 'set', 'sky', shown ? 1 : 0);
  if (!lit || lit.path !== path) P.say('model', 'set', 'hdri', path);
  lit = { path, shown };
}
function lightWith(path) {
  app.store.set('light', sky = path);
  if (!P) return;
  relight(); looks();
}
// The list beside the model: the studio, the one in use, and every HDRI of the library
function fillLights() {
  const words = (P.values.find || '').toLowerCase().split(/\s+/).filter(w => w);
  const all = [{ path: '', name: 'Studio' }].concat(sky ? { path: sky, name: stemOf(sky) } : [], skies.filter(s => low(s.path) !== low(sky)));
  P.view('lights', { rows: all.filter(s => words.every(w => s.name.toLowerCase().indexOf(w) >= 0)).map(s => ({ id: s.path || 'studio', text: s.name })), pick: [sky || 'studio'] });
}
async function choose() {
  choosing = !choosing;
  P.show(['lights', 'find'], choosing);
  if (!choosing) return;
  fillLights();
  const from = app.shared('skies');
  if (from) skies = (await from()).map(a => ({ path: skyIn(a), name: a.name })).sort((a, b) => a.name.toLowerCase() < b.name.toLowerCase() ? -1 : 1);
  if (P && choosing) fillLights();
}

const looks = () => { P.look('light', { on: choosing }); P.look('behind', { on: behind }); P.look('use', { on: !!trial && low(trial) === low(sky) }); P.look('ball', { on: how === 'ball' }); P.look('sheet', { on: how === 'sheet' }); P.look('wires', { on: wires }); P.look('plain', { on: plain }); };
const press = {
  light: choose,
  behind: () => { app.store.set('backdrop', behind = !behind); relight(); },
  use: () => lightWith(low(trial) === low(sky) ? '' : trial),
  ball: () => { how = 'ball'; P.say('model', 'ball'); },
  sheet: () => { how = 'sheet'; P.say('model', 'sheet'); },
  wires: () => { wires = !wires; P.say('model', 'set', 'edges', wires ? 1 : 0); },
  plain: () => { plain = !plain; P.say('model', 'set', 'textures', plain ? 0 : 1); }
};
function open(s) {
  if (!P) {
    wires = plain = false;
    P = app.panel({
      title: '3D view', icon: '\uE7B8', dock: 'right', peek: true, height: 560,
      fields: [['use', 'Use as light'], ['ball', 'Ball'], ['sheet', 'Tiled'], ['plain', 'No textures'], ['wires', 'Wires'], ['behind', 'Backdrop'], ['light', 'Light']].map(x => ({ key: x[0], type: 'button', value: x[1], at: 'right', plain: true })).concat({ key: 'find', at: 'over:lights', hint: 'Find an HDRI', hidden: true }),
      views: [{ key: 'model', live: true, share: 2, empty: 'Loading\u2026' }, { key: 'lights', share: 1, many: false, hidden: true, empty: 'Nothing found' }],
      change: () => { if (choosing) fillLights(); },
      cell: (k) => { if (!press[k]) return; press[k](); looks(); },
      view: (what, view, ids, more) => { if (view === 'lights') { if (what === 'pick' && ids.length) { trial = ''; lightWith(ids[0] === 'studio' ? '' : ids[0]); } return; } if (what === 'key') { if (more === 'Ctrl+W') wire(); return; } if (what === 'heard') return heard(more); if (what === 'ended') { say('the view stopped; close it and open it again'); } },
      close: () => { P = null; turn++; now = ''; lit = null; choosing = false; app.store.set('turn', angle); }
    });
    P.live('model', [VIEWER], { PATH: exe.slice(0, exe.lastIndexOf('\\')) + ';' + app.env('PATH') });
    P.say('model', 'set', 'turn', angle);
    looks();
  }
  show(s);
}
// Ctrl+W closes a tab as usual, unless the view is over Tandem or has the keyboard.
function wire() { if (P && meshy) { press.wires(); looks(); } }
app.command({ title: 'Wireframe in the 3D view', key: 'Ctrl+W', group: '3D', run: (e) => { if (!P || !P.peeking) return false; if (!e || !e.held) wire(); } });
const able = () => !!exe && app.exists(VIEWER);
app.share('model view', (f) => { const s = able() && subject(f); if (s) open(s); return !!s; });
app.command({ title: 'View in 3D', key: 'Space', group: '3D', run: (e) => {
  if (e && e.held) return P ? undefined : false;
  if (P && P.seen) return P.close();
  const s = able() && subject(app.pane.focused);
  if (!s) return false;  // for QuickLook
  if (P) P.close();
  open(s);
} });
app.command({ title: 'Close the 3D view', key: 'Esc', group: '3D', run: () => { if (!P || !P.seen) return false; P.close(); } });
app.menu({ label: 'Light the 3D view with it', group: 'Asset', when: (items) => items.length === 1 && able() && (subject(app.pane.focused) || {}).light, run: () => lightWith(skyIn(app.pane.focused)) });
app.menu({ label: 'View in 3D', group: 'Asset', when: (items) => items.length === 1 && able() && !!subject(app.pane.focused), run: () => open(subject(app.pane.focused)) });
// The view follows the selection. Moving quickly through many models shows only the last.
let due = 0;
async function follow() {
  if (!P) return;
  const mine = ++due;
  await app.sleep(70);
  if (!P || mine !== due) return;
  const f = app.pane.focused, s = subject(f);
  if (s) { if (low(s.maps ? s.name : s.path) !== low(now)) show(s); return; }
  const other = app.shared('quick look');
  if (f && !f.isDir && P.peeking && other && other(f.path)) P.close();
}
app.on('select', follow);
app.on('active', follow);
