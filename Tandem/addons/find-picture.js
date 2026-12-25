// Finds a picture, or anything cut out of one, in the folders the user picks: a part of the screen, a copied picture or a file.
// The look command of czkawka does the comparing. It tells by itself whether a cut-out is a face, and then looks for that person.
// One copy of it stays ready between searches and stops by itself. The README says how to get what goes in the folder "look".
const LOOK = app.env('TANDEM_LOOK') || app.dataFolder.replace(/\\[^\\]+\\?$/, '') + '\\look', CLI = LOOK + '\\czkawka_cli.exe', MODEL = LOOK + '\\picture.onnx', FACES = [LOOK + '\\faces.onnx', LOOK + '\\face.onnx'];
const INDEX = app.dataFolder + '\\pictures.bin', CUT = app.dataFolder + '\\cutout', ICON = '\uE721', NAME = 'Picture search';
const TYPES = 'jpg jpeg png webp gif bmp tif tiff avif jxl psd heic'.split(' '), SKIP = 'node_modules;.git;$Recycle.Bin;System Volume Information;AppData';
const HEADS = { person: 'Same person', maybe: 'Might be the same person', contains: 'Contains this', similar: 'Looks similar' }, MOST = 500, FRESH = 10 * 60000;
const number = (n) => String(n).replace(/\B(?=(\d{3})+$)/g, ','), leaf = (p) => p.replace(/\\+$/, '').replace(/^.*\\(?=.)/, ''), low = (p) => p.replace(/\\+$/, '').toLowerCase();
const canFind = () => app.exists(CLI) && app.exists(MODEL), withFaces = () => FACES.every(f => app.exists(f));
const folders = () => app.store.get('folders', []);
const args = (what) => [CLI, 'look', what, '-m', MODEL, '-i', INDEX].concat(withFaces() ? ['--face-finder', FACES[0], '--face-teller', FACES[1]] : []);
const end = (pid) => { if (pid) app.exec(['taskkill', '/f', '/pid', pid]); };
const why = (r) => (r.output || '').trim().split('\n').pop().trim() || 'It stopped';

// ---------- the program that stays ready ----------
let server = null, turn = 0;
const waiting = {};  // by number of the search: what to do with its answer
function start() {
  if (server) return server.ready;
  const me = server = { pid: 0, pipe: 'tandem-pictures-' + Date.now() + '-' + Math.floor(Math.random() * 1e6) }, prefix = (app.test && app.test('pipe')) || '';
  let rest = '', answer = null;
  me.ready = new Promise((good, bad) => {
    app.run(args('serve').concat(['-p', prefix + me.pipe]), { show: 'hidden', title: NAME, heard: (t) => {
      const lines = (rest + t).split('\n');
      rest = lines.pop();
      for (const line of lines) {
        const c = line.replace(/\r$/, '').split('\t');
        if (c[0] === 'pid') me.pid = +c[1];
        else if (c[0] === 'ready') good();
        else if (c[0] === 'begin') answer = [];
        else if (c[0] === 'end' || c[0] === 'error') {
          const w = waiting[c[1]];
          delete waiting[c[1]];
          if (w) { if (c[0] === 'end') w.good({ found: answer, face: c[3] === 'face' }); else w.bad(new Error(c[2])); }
          answer = null;
        } else if (answer && c.length > 6) answer.push({ group: c[0], score: +c[1], path: c.slice(6).join('\t') });
      }
    } }).then(r => {
      if (server === me) server = null;
      const e = new Error(why(r));
      bad(e);
      for (const k in waiting) if (waiting[k].by === me) { waiting[k].bad(e); delete waiting[k]; }
    });
  });
  return me.ready;
}
async function ask(path) {
  await start();
  const me = server, id = ++turn + '';
  if (!me) throw new Error('The search stopped');
  return new Promise((good, bad) => {
    waiting[id] = { good, bad, by: me };
    if (!app.pipe(me.pipe, id + '\t' + path + '\n')) { delete waiting[id]; bad(new Error('The search could not be reached')); }
  });
}

// ---------- what it knows ----------
let scanning = null, progress = '', scanned = 0;
const about = () => app.store.get('about', null);  // pictures, parts and faces that are known
function scan() {
  if (scanning) { scanning.again = true; return scanning.done; }
  const me = scanning = { pid: 0, again: false, stopped: false };
  me.done = (async () => {
    let fresh = 0;
    try {
      do {
        me.again = false;
        // A drive that isn't there keeps what was known about it, so its files have to stay on the list
        const all = folders(), gone = all.filter(f => !app.exists(f));
        if (gone.length) { progress = leaf(gone[0]) + ' is not there, so nothing was updated'; return fresh; }
        progress = 'Looking for pictures\u2026'; show();
        const files = all.length ? await app.find({ dirs: all, names: TYPES.map(t => '*.' + t).join(';'), skip: SKIP + ';' + app.store.get('skip', ''), minSize: 20480, limit: 1e9 }) : [];
        if (me.stopped) return fresh;
        const list = app.dataFolder + '\\pictures.txt', known = {};
        app.writeText(list, files.map(f => f.path).filter(p => known[p] ? false : (known[p] = true)).join('\n'));
        let heard = '';
        const r = await app.run(args('scan').concat(['-l', list]), { show: 'hidden', title: NAME, heard: (t) => {
          heard = (heard + t).slice(-400);
          const id = /pid\t(\d+)/.exec(heard), at = heard.match(/progress\t\d+\t\d+(?=\r?\n)/g);
          if (id && !me.pid) { me.pid = +id[1]; if (me.stopped) end(me.pid); }
          if (!at || me.stopped) return;
          const n = at[at.length - 1].split('\t');
          progress = 'Looking at new pictures, ' + number(n[1]) + ' of ' + number(n[2]);
          show();
        } });
        me.pid = 0;
        if (me.stopped) return fresh;
        const done = /done\t(\d+)\t(\d+)\t(\d+)\t(\d+)\t(\d+)\t(\d+)/.exec(r.output);
        if (!done) throw new Error(why(r));
        fresh += +done[1];
        app.store.set('about', { pictures: +done[4], faces: +done[6] });
        scanned = Date.now();
      } while (me.again);
      progress = '';
      return fresh;
    } catch (e) { if (me.stopped) return fresh; progress = String(e && e.message || e); throw e; } finally { if (scanning === me) scanning = null; show(); }
  })();
  return me.done;
}
const quietly = (p) => p.then(null, e => app.log(NAME + ': ' + (e && e.message || e)));
function stopScan() { const s = scanning; if (!s) return; s.stopped = true; scanning = null; progress = 'Stopped. It carries on with Update'; end(s.pid); show(); }

// ---------- searching ----------
let last = null, latest = 0;  // last: { path, name, found } of the search on show
const list = app.listTab({ key: 'found', title: 'Found pictures', icon: ICON, empty: 'Cut out a part of the screen, or right-click a picture, to find it on this computer', fill: (again) => { if (again && last && app.exists(last.path)) search(last.path, last.name); else lay(); } });
function lay() {
  const l = last ? last.found.filter(f => app.exists(f.path)).slice(0, MOST) : [];
  list.fill(l.map(f => f.path), l.map(f => HEADS[f.group]));
  return l;
}
async function search(path, name) {
  if (!canFind()) return app.toast('This needs czkawka and its model in ' + LOOK);
  if (!folders().length) { openSettings(); return app.toast('Add the folders to search first'); }
  const mine = ++latest;
  if (!app.exists(INDEX)) { openSettings(); quietly(scan()); return app.toast('It looks at your pictures first. Search again once it has got to some'); }
  app.toast(server ? 'Searching\u2026' : 'Getting ready to search\u2026');
  try {
    const go = async () => {
      const r = await ask(path);
      if (mine !== latest) return;
      last = { path, name, found: r.found };
      const l = lay();
      if (!list.seen) list.open(true);
      const sure = l.filter(f => f.group !== 'similar' && f.group !== 'maybe').length, people = l.filter(f => f.group === 'person').length;
      app.toast(!l.length ? 'Nothing found' : people && r.face ? number(people) + ' with the same person' : sure ? number(sure) + (sure === 1 ? ' match' : ' matches') : r.face ? 'No sure match for this face' : 'No exact match, but these look similar');
    };
    await go();
    // Files that came since the last look are added without holding up the answer
    if (mine === latest && !scanning && Date.now() - scanned > FRESH && (await scan()) > 0 && mine === latest) await go();
  } catch (e) { if (mine === latest) app.toast(String(e && e.message || e)); }
}

// Waits for the user to cut something out of the screen, or takes what is on the clipboard already. Only the newest cut-out is kept.
const SNIP = `param([string]$to, [string]$cut)
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$u = Add-Type -Name Clip -Namespace Tandem -PassThru -MemberDefinition '[DllImport("user32.dll")] public static extern uint GetClipboardSequenceNumber();'
$was = $u::GetClipboardSequenceNumber()
if ($cut) { Start-Process 'ms-screenclip:' }
for ($i = 0; $i -lt 600; $i++) {
  if (-not $cut -or $u::GetClipboardSequenceNumber() -ne $was) {
    try { $p = [Windows.Forms.Clipboard]::GetImage() } catch { $p = $null }
    if ($p) { $p.Save($to, [Drawing.Imaging.ImageFormat]::Png); exit 0 }
    if (-not $cut) { exit 2 }
  }
  Start-Sleep -Milliseconds 100
}
exit 3
`;
let cuts = 0;
async function fromScreen(cut) {
  if (!canFind() || !folders().length) return search('', '');  // says what is missing
  const mine = ++cuts, script = CUT + '.ps1', to = CUT + '-' + Date.now() + '.png';
  app.writeText(script, SNIP);
  if (cut) quietly(start());  // gets ready while the user is cutting
  const r = await app.exec(['powershell', '-NoProfile', '-STA', '-ExecutionPolicy', 'Bypass', '-File', script, to].concat(cut ? ['cut'] : []));
  if (mine !== cuts) return forget(to);
  if (r.code === 2) return app.toast('There is no picture on the clipboard');
  if (r.code || !app.exists(to)) return r.code === 3 ? undefined : app.toast('The picture could not be read');
  const old = last && last.path.indexOf(CUT) === 0 ? last.path : '';
  await search(to, 'cut-out');
  if (old && !(last && last.path === old)) forget(old);
}
const forget = (path) => { if (path.indexOf(CUT) === 0 && app.exists(path)) app.exec(['cmd', '/d', '/c', 'del', '/q', path]); };

app.command({ title: 'Find a part of the screen', key: 'Ctrl+Shift+F', group: 'Find', run: () => fromScreen(true) });
app.command({ title: 'Find the copied picture', group: 'Find', run: () => fromScreen(false) });
app.menu({ label: 'Find this on my computer', group: 'Find', when: (items) => items.length === 1 && !items[0].isDir && TYPES.indexOf(items[0].ext.replace('.', '').toLowerCase()) >= 0 && canFind(), run: ([f]) => search(f.path, f.name) });

// ---------- its settings ----------
let S = null, shown = '';
const known = () => { const a = about(); return a ? number(a.pictures) + ' pictures and ' + number(a.faces) + ' faces are known' : 'Nothing is known yet'; };
function show() {
  if (!S) return;
  S.status(progress || known());
  const l = folders(), now = JSON.stringify([l, !!scanning, !!about()]);
  if (now === shown) return;  // what is being typed stays as it is
  shown = now;
  S.rows([{ cells: [{ type: 'label', value: 'Folders and drives to search' }, { key: 'add', type: 'button', value: 'Add a folder', w: 120 }] }]
    .concat(l.map((f, i) => ({ indent: 1, cells: [{ type: 'label', value: f + (app.exists(f) ? '' : '  (not there)') }, { key: 'drop:' + i, type: 'button', value: 'Remove', w: 90, tip: 'Forgets its pictures. The files are untouched' }] })))
    .concat([{ cells: [{ type: 'label', value: 'Leave out every folder named', w: 190 }, { key: 'skip', value: app.store.get('skip', ''), hint: 'Such as: private; old*', tip: 'Names with ; between them. * stands for anything' }] },
      { cells: [{ key: 'scan', type: 'button', value: scanning ? 'Stop' : 'Update', w: 90, tip: 'Looks at new pictures. This also happens by itself after a search' }, { key: 'erase', type: 'button', value: 'Erase what is known', w: 150, tip: 'Forgets what all pictures look like, and all faces' }, { type: 'label', value: withFaces() ? '' : 'Without faces.onnx and face.onnx in ' + LOOK + ', people are not recognized' }] }]));
}
const keep = (l) => { app.store.set('folders', l); show(); quietly(scan()); };
function add(path) {
  const l = folders(), inside = (p, dir) => low(p) === low(dir) || low(p).indexOf(low(dir) + '\\') === 0;
  if (l.some(f => inside(path, f))) return app.toast(leaf(path) + ' is searched already');
  keep(l.filter(f => !inside(f, path)).concat([path]));
}
async function erase() {
  if (!app.confirm('Forget what all pictures look like, and all faces? Your files are untouched.')) return;
  const s = scanning;
  stopScan();
  if (server) end(server.pid);
  if (s) await quietly(s.done);
  for (let i = 0; i < 20 && app.exists(INDEX); i++) { await app.exec(['cmd', '/d', '/c', 'del', '/q', INDEX, INDEX.replace(/bin$/, 'new'), INDEX.replace(/bin$/, 'txt'), CUT + '-*.png']); await app.sleep(100); }
  app.store.set('about', null);
  last = null; scanned = 0; progress = app.exists(INDEX) ? 'It could not be erased. Try again' : 'Everything it knew is erased';
  lay(); show();
}
let typed = 0;
async function skipNames(names) {
  const mine = ++typed;
  await app.sleep(1200);
  if (mine !== typed || names.trim() === app.store.get('skip', '')) return;
  app.store.set('skip', names.trim());
  quietly(scan());
}
function openSettings() {
  if (S) return S.front();
  shown = '';
  S = app.panel({ title: NAME, dock: 'middle', icon: ICON, rows: [], close: () => { S = null; }, cell: (key, value) => {
    const [what, i] = key.split(':');
    if (what === 'add') { const p = app.pickFolder(app.pane.path); if (p) add(p); }
    if (what === 'drop') keep(folders().filter((f, k) => k !== +i));
    if (what === 'skip') skipNames(value);
    if (what === 'scan') { if (scanning) stopScan(); else quietly(scan()); }
    if (what === 'erase') erase();
  } });
  show();
}
app.command({ title: 'Picture search settings', group: 'Find', run: openSettings });
