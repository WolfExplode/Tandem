// Saves the tabs of a pane under a name and brings them back later.
const G = 'Panes and tabs';
const pick = () => { const g = app.store.get('groups', {}), n = Object.keys(g); if (!n.length) { app.toast('No tab groups saved yet'); return null; } const i = app.choose(n); return i < 0 ? null : n[i]; };
app.command({ title: 'Save tabs as a group…', group: G, run: () => { const n = app.ask('Name for this group of tabs', ''); if (!n) return; const g = app.store.get('groups', {}); g[n] = app.pane.tabs; app.store.set('groups', g); app.toast('Saved ' + n); } });
app.command({ title: 'Open tab group…', group: G, run: () => { const n = pick(); if (n) app.pane.tabs = app.store.get('groups', {})[n]; } });
app.command({ title: 'Add tab group to these tabs…', group: G, run: () => { const n = pick(); if (n) app.pane.tabs = app.pane.tabs.concat(app.store.get('groups', {})[n].map(t => Object.assign({}, t, { current: false }))); } });
app.command({ title: 'Delete tab group…', group: G, run: () => { const n = pick(); if (!n || !app.confirm('Delete the tab group "' + n + '"? The folders themselves are not touched.')) return; const g = app.store.get('groups', {}); delete g[n]; app.store.set('groups', g); } });
