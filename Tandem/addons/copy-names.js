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
