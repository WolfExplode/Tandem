// A shelf for files picked up in several folders, to copy or move together later. It only remembers where they are.
const G = 'Shelf', get = () => app.store.get('files', []).filter(p => app.exists(p));
const say = n => n + (n === 1 ? ' item' : ' items');
const put = l => { app.store.set('files', l); app.pane.refresh(); };
const add = paths => { const l = get(), had = {}; l.forEach(p => { had[p.toLowerCase()] = 1; }); const more = paths.filter(p => !had[p.toLowerCase()]); put(l.concat(more)); app.toast(say(l.length + more.length) + ' on the shelf'); };
const show = () => { const l = get(); if (!l.length) return app.toast('The shelf is empty. Select files, then Ctrl+Shift+C.'); app.pane.show('Shelf', l); };
const here = async (move) => {
  const l = get(), to = app.pane.path;
  if (!l.length) return app.toast('The shelf is empty');
  if (!to) return app.toast('Open the folder they should go to first');
  if (await (move ? app.move : app.copy)(l, to)) { if (move) put([]); app.toast((move ? 'Moved ' : 'Copied ') + say(l.length) + ' from the shelf'); }
};
app.command({ title: 'Put on the shelf', key: 'Ctrl+Shift+C', group: G, run: () => { const p = app.pane.paths; if (p.length) add(p); else show(); } });
app.command({ title: 'Show the shelf', group: G, run: show });
app.command({ title: 'Copy the shelf here', key: 'Ctrl+Shift+V', group: G, run: () => here(false) });
app.command({ title: 'Move the shelf here', group: G, run: () => here(true) });
app.command({ title: 'Take off the shelf', group: G, run: () => { const s = {}; app.pane.paths.forEach(p => { s[p.toLowerCase()] = 1; }); const l = get().filter(p => !s[p.toLowerCase()]); put(l); app.toast(say(l.length) + ' left on the shelf'); } });
app.command({ title: 'Empty the shelf', group: G, run: () => { put([]); app.toast('The shelf is empty. The files stay where they are.'); } });
app.menu({ label: 'Put on the shelf', when: items => items.length > 0, run: items => add(items.map(i => i.path)) });
app.status(() => { const n = app.store.get('files', []).length; return n ? 'Shelf: ' + n : ''; });
