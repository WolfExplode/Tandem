// Saves all the tabs of a pane, or of both panes, under a name and brings them back later.
// To keep just one group of tabs, right-click its label and save it to the bookmarks bar instead.
const G = 'Panes and tabs';
const sets = () => app.store.get('groups', {});
const pick = () => { const n = Object.keys(sets()); if (!n.length) { app.toast('No tabs saved yet'); return null; } const i = app.choose(n); return i < 0 ? null : n[i]; };
app.command({ title: 'Save the tabs of this pane…', group: G, run: () => { const n = app.ask('Name for these tabs', ''); if (!n) return; const g = sets(); g[n] = app.pane.tabs; app.store.set('groups', g); app.toast('Saved ' + n); } });
app.command({ title: 'Open saved tabs…', group: G, run: () => { const n = pick(); if (n) app.pane.tabs = sets()[n]; } });
app.command({ title: 'Add saved tabs to these…', group: G, run: () => { const n = pick(); if (n) app.pane.tabs = app.pane.tabs.concat(sets()[n].map(t => Object.assign({}, t, { current: false }))); } });
app.command({ title: 'Delete saved tabs…', group: G, run: () => { const n = pick(); if (!n || !app.confirm('Delete the saved tabs "' + n + '"? The folders themselves are not touched.')) return; const g = sets(); delete g[n]; app.store.set('groups', g); } });
// A layout is the tabs of both panes.
const layouts = () => app.store.get('layouts', {});
app.command({ title: 'Save layout of both panes…', group: G, run: () => { const n = app.ask('Name for this layout', ''); if (!n) return; const l = layouts(); l[n] = [app.pane.tabs, app.other.tabs]; app.store.set('layouts', l); app.toast('Saved ' + n); app.act('reload'); } });
Object.keys(layouts()).forEach(n => app.command({ title: 'Layout: ' + n, group: G, run: () => { const [a, b] = layouts()[n]; app.pane.tabs = a; app.other.tabs = b; } }));
app.command({ title: 'Delete layout…', group: G, run: () => { const l = layouts(), n = Object.keys(l); if (!n.length) return app.toast('No layouts saved yet'); const i = app.choose(n); if (i < 0) return; delete l[n[i]]; app.store.set('layouts', l); app.act('reload'); } });
