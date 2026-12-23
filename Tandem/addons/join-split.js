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
