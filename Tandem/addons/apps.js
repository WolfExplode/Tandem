// The apps in Tandem\apps: Python programs with windows of their own, which all work the same way from here.
//   Click        opens the app with the selection. If its window is open and not busy, that window takes the selection instead.
//   Ctrl+click   repeats the app's last job on the selection, without a window.
//   Right-click  the same two under Apps, for the files the app can work on.
// When a job ends, a message says how it went, new files are selected, and Ctrl+Z removes them.
// The apps' half of this is apps\shared\launching.py. What they need: pip install -r apps\requirements.txt
const APPS = app.env('TANDEM_APPS') || app.dataFolder.replace(/\\[^\\]+\\?$/, '') + '\\apps', DATA = app.dataFolder + '\\apps', GROUP = 'Apps', HERE = app.exists(APPS + '\\shared\\launching.py');
const other = () => app.other.shown !== false ? app.other : { path: '', paths: [] };  // a pane out of sight doesn't count
const same = (a, b) => a.toLowerCase() === b.toLowerCase();
const once = (paths) => paths.filter((p, i) => p && paths.findIndex(q => same(q, p)) === i);
const safe = (path) => path.replace(/\\$/, '\\.');  // a path ending in \ would swallow the quote after it

// ---------- what they can work on ----------
const kind = (list) => new RegExp('^\\.(' + list + ')$', 'i');
const VIDEO = kind('mp4|m4v|mov|qt|mkv|webm|avi|wmv|asf|mpe?g|vob|m?ts|m2ts|3gp|flv|f4v|ogv|mxf'), AUDIO = kind('mp3|m4[ab]|aac|flac|wav|aiff?|og[ga]|opus|mka|wma|ac3|dts|ape|wv|weba');
const IMAGE = kind('jpe?g|jfif|a?png|webp|bmp|gif|tiff?|hei[cf]|avif|jxl|ico|psd|tga|dds|exr');
const all = (...kinds) => (items) => items.length > 0 && items.every(i => i.isDir || kinds.some(k => k.test(i.ext)));
const any = (items) => items.length > 0;

// ---------- the apps ----------
// id: its folder, pipe and settings. when: the selections it is offered for, as entry. args and paths: what it gets instead of just the selection.
function add(o) {
  const main = APPS + '\\' + o.id + '\\main.py', take = o.paths || (() => app.pane.paths);
  if (!app.exists(main)) return () => { };
  const start = (python, mode, paths, more, run) => app.run([python, main, mode, ...more, ...(o.args ? o.args(paths, mode === '--repeat') : []),
    ...(paths.length ? ['--only-list', app.listFile(paths)] : []), '--data', DATA, '--look', app.settings.get('theme', 'dark') + ',' + app.settings.get('accent', '#4DB8A8')],
    Object.assign({ cwd: APPS }, run));  // not the folder on screen, which may ask for another Python
  const open = (page) => {
    if (o.instead && o.instead()) return;
    const paths = take(false);
    if (app.pipe('Tandem.App.' + o.id, JSON.stringify({ paths, folder: app.pane.path, page: page || '' }))) return;
    return start('pythonw', '--gui', paths, page ? ['--section', page] : [], { show: 'app', title: o.label });
  };
  const repeat = () => {
    const paths = take(true), f = DATA + '\\' + o.id + '\\repeat.txt', what = app.exists(f) ? app.readText(f).trim() : '';
    if (o.needs && !paths.length) return app.toast('Select the files for ' + o.label + ' first');
    app.toast(o.label + ': ' + (what || 'repeating the last job'));
    return start('python', '--repeat', paths, [], { title: o.label + (what ? ': ' + what : '') });
  };
  app.button({ label: o.label, icon: o.icon, source: main, tip: o.tip + '. Ctrl+click repeats the last job.', run: () => open(), ctrl: repeat });
  app.command({ title: o.title || o.label, group: GROUP, source: main, run: () => open() });
  if (o.when) {
    app.menu({ label: o.entry + '\u2026', group: GROUP, when: o.when, run: () => open() });
    app.menu({ label: o.entry + ': repeat the last job', group: GROUP, when: o.when, run: repeat });
  }
  return open;
}
const ffmpeg = add({ id: 'ffmpeg', label: 'FFmpeg', entry: 'FFmpeg', icon: '\uE714', tip: 'Convert, cut, rotate, merge and more', needs: true, when: all(VIDEO, AUDIO, IMAGE) });
add({ id: 'handbrake', label: 'HandBrake', entry: 'HandBrake', icon: '\uE7F4', tip: 'Encode videos. Opens HandBrake itself when nothing is selected', needs: true, when: all(VIDEO),
  instead: () => { const exe = app.env('ProgramFiles') + '\\HandBrake\\HandBrake.exe'; if (app.pane.paths.length || !app.exists(exe)) return false; app.run([exe], { show: 'app', title: 'HandBrake' }); return true; } });
add({ id: 'pictures', label: 'Pictures', title: 'Convert or resize pictures', entry: 'Convert or resize pictures', icon: '\uE91B', tip: 'Convert or resize pictures. Uses the whole folder when nothing is selected', when: all(IMAGE),
  args: (paths) => app.pane.path && !paths.length ? ['--tab-folder', safe(app.pane.path)] : [] });
add({ id: 'organize', label: 'Organize', title: 'Organize files', entry: 'Organize', icon: '\uE8CB', tip: 'Tag, clean up, match and transfer files', when: any,
  paths: (repeat) => repeat ? once(app.pane.paths.concat(other().paths)) : app.pane.paths,  // a repeat takes both panes
  args: (paths, repeat) => { const to = repeat ? other().path : app.pane.path; return [...(paths.length ? [] : ['--source', safe(app.pane.path)]), ...(to ? ['--target', safe(to)] : []), ...(repeat ? ['--apply'] : [])]; } });
add({ id: 'translate', label: 'Translate', title: 'Translate file names', entry: 'Translate names', icon: '\uE8C1', tip: 'Translate file names', needs: true, when: any,
  paths: () => { const f = app.pane.selected.filter(i => !i.isDir).map(i => i.path); return f.length ? f : app.pane.paths; } });  // folders only when no files are selected
add({ id: 'ytdlp', label: 'yt-dlp', title: 'Download with yt-dlp', icon: '\uE896', tip: 'Download the address on the clipboard into this folder', paths: () => [], args: () => ['--dest', safe(app.pane.path)] });
add({ id: 'pinterest', label: 'Pinterest', title: 'Download Pinterest boards', icon: '\uE718', tip: 'Download boards with gallery-dl', paths: () => [] });
if (HERE) app.command({ title: 'Extract frames (timelapse)', group: GROUP, run: () => ffmpeg('timelapse') });

// ---------- hearing how their jobs went ----------
const INBOX = app.env('TEMP') + '\\tandem-app-results', dirOf = (p) => p.slice(0, p.lastIndexOf('\\')), nameOf = (p) => p.slice(p.lastIndexOf('\\') + 1);
const letters = () => app.list(INBOX).filter(i => i.ext === '.json').sort((a, b) => a.name < b.name ? -1 : 1);
// Selects names in the folder on screen once they are listed, unless you move on first. A folder that is still loading can drop a selection, so it has to last.
async function choose(names, still) {
  const folder = app.pane.path;
  app.pane.refresh();
  for (let i = 0, held = 0; i < 200 && held < 4; i++) {
    await app.sleep(50);
    if (app.pane.path !== folder || !still()) return;
    if (names.every(n => app.pane.selected.some(x => same(x.name, n)))) held++;
    else if (names.every(n => app.pane.items.some(x => same(x.name, n)))) { held = 0; app.pane.select(names); }
  }
}
async function show(path) {
  if (!app.exists(path)) return app.toast('No longer there: ' + path);
  const dir = dirOf(path) + (/^.:\\[^\\]*$/.test(path) ? '\\' : ''), item = app.list(dir).filter(i => same(i.name, nameOf(path)))[0];
  if (!item || item.isDir) return app.pane.go(path);
  if (!same(app.pane.path, dir)) app.pane.go(dir);
  await choose([nameOf(path)], () => true);
}
async function finished(r) {
  if (r.show) return show(r.show);
  if (r.made.length) app.made(r.title, r.made);
  if (r.renames.length) app.store.set('renames', r.renames);
  if (r.summary) app.toast(r.title + ': ' + r.summary.split('\n')[0]);
  const here = r.files.filter(p => same(dirOf(p), app.pane.path.replace(/\\$/, ''))).map(nameOf);
  const still = () => app.pane.paths.every(p => r.inputs.concat(r.files, r.renames.map(x => x[0])).some(q => same(p, q)));
  if (here.length && still()) await choose(here, still);
}
let reading = false, again = false;
async function collect() {
  if (reading) { again = true; return; }
  reading = true;
  try {
    do {
      again = false;
      for (const f of letters()) {
        let r = null;
        try { r = JSON.parse(app.readText(f.path)); } catch (e) { app.log('A result could not be read: ' + e.message); }
        await app.exec(['cmd', '/d', '/c', 'del', '/q', f.path]);
        if (r) await finished(r);
      }
    } while (again);
  } finally { reading = false; }
}
if (HERE) app.command({ title: 'Undo the last renames by an app', group: 'Rename', run: async () => {
  const pairs = app.store.get('renames', []).filter(([a, b]) => app.exists(b) && !app.exists(a)).map(([a, b]) => [b, a]);
  if (!pairs.length) return app.toast('No renames by an app to undo');
  await app.moveAs(pairs);
  app.store.set('renames', []);
  app.toast('Put back ' + pairs.length + (pairs.length === 1 ? ' name' : ' names'));
} });
(async () => {
  if (!HERE) return;
  if (!app.exists(INBOX)) await app.exec(['cmd', '/d', '/c', 'mkdir', INBOX]);  // app.mkdir would leave something to undo
  app.watch(INBOX, collect);
  await collect();
})();
