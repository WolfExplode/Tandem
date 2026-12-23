// Small tools for files and folders. Each part stands on its own.

// Right-click items for copying paths and names.
const some = (items) => items.length > 0;
app.menu({ label: 'Copy full path', when: some, run: (items) => { app.clipboard = items.map(i => i.path).join('\r\n'); } });
app.menu({ label: 'Copy name', when: some, run: (items) => { app.clipboard = items.map(i => i.name).join('\r\n'); } });
app.menu({ label: 'Copy SHA-256', when: (s) => s.some(i => !i.isDir), run: async (items) => {
  const files = items.filter(i => !i.isDir), out = [];
  app.toast('Reading ' + files.length + (files.length === 1 ? ' file' : ' files'));
  for (const f of files) out.push(await app.hash(f.path) + (files.length > 1 ? '  ' + f.name : ''));
  app.clipboard = out.join('\r\n');
  app.toast('Copied');
} });

// Copies the selected items beside themselves.
app.command({ title: 'Duplicate', key: 'Ctrl+D', group: 'Files', run: async () => {
  const items = app.pane.selected;
  if (!items.length) return app.toast('Select something to duplicate');
  const taken = {};
  await app.copyAs(items.map(i => {
    const base = i.isDir ? i.path : i.path.slice(0, i.path.length - i.ext.length), ext = i.isDir ? '' : i.path.slice(base.length);
    let to = base + ' - copy' + ext;
    for (let n = 2; app.exists(to) || taken[to.toLowerCase()]; n++) to = base + ' - copy ' + n + ext;
    taken[to.toLowerCase()] = 1;
    return [i.path, to];
  }));
} });

// Makes many folders at once, or puts the selected files into a new one.
const expand = (line) => {  // "Day {1-12}" becomes twelve names
  const m = /\{(\d+)-(\d+)\}/.exec(line);
  if (!m) return [line];
  const a = +m[1], b = Math.min(+m[2], a + 999), out = [];
  for (let i = a; i <= b; i++) { let n = String(i); while (n.length < m[1].length) n = '0' + n; out.push(...expand(line.slice(0, m.index) + n + line.slice(m.index + m[0].length))); }
  return out;
};
const names = (text) => [].concat(...text.split('\n').map(x => x.trim().replace(/\//g, '\\')).filter(x => x).map(expand));
const bad = (n) => /[:*?"<>|]/.test(n) || /^\\/.test(n) || n.split('\\').some(p => p === '..' || p === '.');
app.command({ title: 'Create several folders', group: 'Files', run: () => app.panel({
  title: 'Create several folders',
  fields: [{ key: 'list', label: 'One per line', type: 'area', value: '' }],
  change: (v, p) => { const n = names(v.list); p.preview(n.length ? n.slice(0, 500) : ['Day {01-12} makes Day 01 to Day 12', 'Photos\\2024 makes one inside the other']); p.status(n.filter(bad).length ? 'A name can\'t contain : * ? " < > |' : n.length ? n.length + ' folders' : ''); },
  buttons: [{ label: 'Create', run: (v, p) => {
    const n = names(v.list);
    if (!app.pane.path) return p.status('Open a folder first');
    if (!n.length || n.some(bad)) return;
    app.mkdir(n.map(x => app.pane.path.replace(/\\?$/, '\\') + x)); app.pane.refresh(); p.status('Created. Ctrl+Z undoes it.');
  } }]
}) });
app.command({ title: 'Move into a new folder…', group: 'Files', run: async () => {
  const items = app.pane.selected;
  if (!items.length) return app.toast('Select what to move first');
  const first = items[0], dir = first.path.slice(0, first.path.lastIndexOf('\\')), n = app.ask('Folder name', first.isDir ? 'New folder' : first.name.slice(0, first.name.length - first.ext.length));
  if (!n) return;
  if (bad(n)) return app.toast('A name can\'t contain : * ? " < > |');
  app.mkdir(dir + '\\' + n); await app.move(items.map(i => i.path), dir + '\\' + n);
} });

// Copies or moves files picked in a flat view (or a search) to the other pane and makes the folders they were in there too.
const go = async (move) => {
  const from = app.pane.path.replace(/\\$/, ''), to = app.other.path.replace(/\\$/, ''), files = app.pane.selected;
  if (!files.length) return app.toast('Select some files first');
  if (!to) return app.toast('Open a folder in the other pane first');
  const inside = files.filter(f => f.path.toLowerCase().startsWith(from.toLowerCase() + '\\'));
  if (inside.length < files.length) return app.toast('Every file has to be inside ' + (from || 'the folder on show'));
  const dirs = inside.filter(f => f.isDir).map(f => f.path.toLowerCase() + '\\');  // a selected folder brings its contents along
  const pairs = inside.filter(f => !dirs.some(d => f.path.toLowerCase().startsWith(d))).map(f => [f.path, to + f.path.slice(from.length)]);
  const clash = pairs.filter(p => app.exists(p[1])).length;
  if (clash && !app.confirm(clash + ' of these already exist there. Windows will ask about each one. Go on?')) return;
  if (await (move ? app.moveAs : app.copyAs)(pairs)) app.toast((move ? 'Moved ' : 'Copied ') + pairs.length + (pairs.length === 1 ? ' item' : ' items') + ' with their folders');
};
app.command({ title: 'Copy to the other pane, keeping folders', group: 'Files', run: () => go(false) });
app.command({ title: 'Move to the other pane, keeping folders', group: 'Files', run: () => go(true) });

// Creates shortcuts and links to the selected items in the other pane.
const make = (kind, title) => app.menu({ label: title, group: 'Link in the other pane', when: (s) => s.length > 0 && !!app.other.path && (kind !== 'hard' || s.every(i => !i.isDir)), run: (s) => {
  let done = 0, why = '';
  s.forEach(i => {
    const x = kind === 'shortcut' ? '.lnk' : '', stem = app.other.path.replace(/\\$/, '') + '\\' + i.name;
    let at = stem + x;
    for (let n = 2; app.exists(at); n++) at = kind === 'shortcut' || i.isDir ? stem + ' ' + n + x : stem.slice(0, stem.length - i.ext.length) + ' ' + n + i.ext;
    try { app.link(i.path, at, kind); done++; } catch (e) { why = e.message; }
  });
  app.toast(why ? 'Couldn\'t create ' + (s.length - done) + ': ' + why : 'Created ' + done);
  app.other.refresh();
} });
make('shortcut', 'Shortcut');
make('symbolic', 'Symbolic link');
make('hard', 'Hard link (same drive)');

// Cuts a big file into numbered parts (.001, .002 ...) and puts parts back together.
app.command({ title: 'Split file…', group: 'Files', run: async () => {
  const f = app.pane.selected.filter(i => !i.isDir)[0];
  if (!f) return app.toast('Select a file first');
  const mb = parseFloat(app.ask('Size of each part in MB', '100'));
  if (!(mb > 0)) return;
  const size = Math.floor(mb * 1048576), dir = f.path.slice(0, f.path.lastIndexOf('\\'));
  app.toast('Splitting ' + f.name);
  try { await app.splitFile(f.path, size, dir); } catch (e) { return app.toast(e.message); }
  const n = Math.ceil(f.size / size), parts = [];
  for (let i = 1; i <= n; i++) parts.push(f.path + '.' + ('00' + i).slice(-3));
  app.made('Split ' + f.name, parts);
  app.toast('Made ' + n + ' parts');
} });
app.command({ title: 'Join files…', group: 'Files', run: async () => {
  let list = app.pane.selected.filter(i => !i.isDir);
  if (list.length === 1 && /\.\d{3}$/.test(list[0].name)) { const stem = list[0].name.slice(0, -3); list = app.pane.items.filter(i => i.name.slice(0, -3) === stem && /\.\d{3}$/.test(i.name)); }
  if (list.length < 2) return app.toast('Select the parts to join');
  list.sort((a, b) => a.name < b.name ? -1 : 1);
  const name = app.ask('Join ' + list.length + ' files, starting with ' + list[0].name + ', into', list[0].name.replace(/\.\d{3}$/, ''));
  if (!name) return;
  const to = list[0].path.slice(0, list[0].path.lastIndexOf('\\') + 1) + name;
  try { await app.joinFiles(list.map(i => i.path), to); app.made('Join ' + name, to); app.toast('Made ' + name); } catch (e) { app.toast(e.message); }
} });
