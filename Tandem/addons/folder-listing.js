// Saves or copies a list of what is in a folder.
const quote = (s) => '"' + String(s).replace(/"/g, '""') + '"';
async function lines(v) {
  const all = await app.find({ dirs: v.dir, kind: v.kind.toLowerCase(), deep: v.deep, names: v.names, limit: 1e9 });
  all.sort((a, b) => a.rel.toLowerCase() < b.rel.toLowerCase() ? -1 : 1);
  const date = (f) => { const d = new Date(f.modified), z = (n) => ('0' + n).slice(-2); return d.getFullYear() + '-' + z(d.getMonth() + 1) + '-' + z(d.getDate()) + ' ' + z(d.getHours()) + ':' + z(d.getMinutes()); };
  const name = (f) => v.full ? f.path : f.rel;
  if (v.format === 'Spreadsheet (CSV)') return ['Name,Size,Modified'].concat(all.map(f => [quote(name(f)), f.isDir ? '' : f.size, date(f)].join(',')));
  return all.map(f => name(f) + (v.more ? '\t' + (f.isDir ? 'folder' : app.formatSize(f.size)) + '\t' + date(f) : ''));
}
app.command({ title: 'Folder listing', group: 'Files', run: () => app.panel({
  title: 'Folder listing',
  fields: [
    { key: 'dir', label: 'Folder', type: 'folder', value: app.pane.path },
    { key: 'kind', label: 'List', type: 'choice', options: ['Files', 'Folders', 'Both'], value: 'Files' },
    { key: 'names', label: 'Only these', hint: '*.jpg;*.png' },
    { key: 'format', label: 'As', type: 'choice', options: ['Text', 'Spreadsheet (CSV)'], value: 'Text' },
    { key: 'deep', label: 'Include subfolders', type: 'check', value: false },
    { key: 'full', label: 'Full paths', type: 'check', value: false },
    { key: 'more', label: 'Sizes and dates', type: 'check', value: false }
  ],
  change: async (v, p) => { if (!app.exists(v.dir)) return p.status('Choose a folder'); const l = await lines(v); p.preview(l.slice(0, 2000)); p.status(l.length + ' lines'); },
  buttons: [
    { label: 'Copy', run: async (v, p) => { const l = await lines(v); app.clipboard = l.join('\r\n'); p.status('Copied ' + l.length + ' lines'); } },
    { label: 'Save…', run: async (v, p) => {
      const csv = v.format !== 'Text', to = app.ask('Save as', v.dir.replace(/\\$/, '') + '\\listing' + (csv ? '.csv' : '.txt'));
      if (!to || (app.exists(to) && !app.confirm('Replace ' + to + '?'))) return;
      app.writeText(to, (csv ? '\uFEFF' : '') + (await lines(v)).join('\r\n')); p.status('Saved ' + to);
    } }
  ]
}) });
