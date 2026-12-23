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
