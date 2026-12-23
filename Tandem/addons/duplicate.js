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
