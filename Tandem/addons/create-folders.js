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
