// Finds files by name, contents, size and date. Results open as a list you can sort, select and act on.
const DAYS = { 'Any time': 0, 'Today': 1, 'Last 7 days': 7, 'Last 30 days': 30, 'Last year': 365 };
const wild = (s) => s.split(';').map(x => x.trim()).filter(x => x).map(x => /[*?]/.test(x) ? x : '*' + x + '*').join(';');
function open(preset) {
  const saved = app.store.get('saved', {}), v = preset || app.store.get('last', {});
  app.panel({
    title: 'Find files',
    fields: [
      { key: 'dir', label: 'Look in', type: 'folder', value: app.pane.path || v.dir },
      { key: 'names', label: 'Name', value: v.names || '', hint: 'holiday  or  *.jpg;*.png' },
      { key: 'contains', label: 'Containing', value: v.contains || '', hint: 'text inside the file' },
      { key: 'skip', label: 'Leave out', value: v.skip || '', hint: 'node_modules;*.tmp' },
      { key: 'kind', label: 'Show', type: 'choice', options: ['Files', 'Folders', 'Both'], value: v.kind || 'Files' },
      { key: 'min', label: 'At least (MB)', type: 'number', value: v.min },
      { key: 'max', label: 'At most (MB)', type: 'number', value: v.max },
      { key: 'when', label: 'Changed', type: 'choice', options: Object.keys(DAYS), value: v.when || 'Any time' },
      { key: 'deep', label: 'Include subfolders', type: 'check', value: v.deep !== false },
      { key: 'hidden', label: 'Include hidden files', type: 'check', value: !!v.hidden },
      { key: 'matchCase', label: 'Match case in contents', type: 'check', value: !!v.matchCase }
    ],
    buttons: [
      { label: 'Find', run: async (v, p) => {
        app.store.set('last', v);
        const start = new Date(); start.setHours(0, 0, 0, 0);
        p.status('Searching…');
        let found;
        try {
          found = await app.find({
            dirs: v.dir, names: wild(v.names), skip: v.skip, contains: v.contains, kind: v.kind.toLowerCase(), deep: v.deep, hidden: v.hidden, matchCase: v.matchCase,
            minSize: v.min === null ? -1 : v.min * 1048576, maxSize: v.max === null ? -1 : v.max * 1048576,
            after: DAYS[v.when] ? start.getTime() - (DAYS[v.when] - 1) * 864e5 : 0
          });
        } catch (e) { return p.status(e.message); }
        p.status(found.length + ' found');
        app.pane.show('Found: ' + (v.names || v.contains || v.kind), found.map(f => f.path));
      } },
      { label: 'Stop', run: () => app.stop() },
      { label: 'Save search', run: (v) => { const n = app.ask('Name for this search', v.names || v.contains); if (n) { saved[n] = v; app.store.set('saved', saved); app.toast('Saved. Find it under Tools > Find > Saved searches'); } } }
    ]
  });
}
app.command({ title: 'Find files', key: 'Ctrl+Shift+F', group: 'Find', run: () => open() });
app.command({ title: 'Saved searches…', group: 'Find', run: () => {
  const saved = app.store.get('saved', {}), names = Object.keys(saved);
  if (!names.length) return app.toast('No saved searches yet');
  const i = app.choose(names.concat(['', 'Forget one…']));
  if (i >= 0 && i < names.length) open(saved[names[i]]);
  if (i > names.length) { const j = app.choose(names); if (j >= 0) { delete saved[names[j]]; app.store.set('saved', saved); } }
} });
