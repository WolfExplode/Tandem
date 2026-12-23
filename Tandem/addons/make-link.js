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
