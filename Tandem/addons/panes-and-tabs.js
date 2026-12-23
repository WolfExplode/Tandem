// Short names for folders, saved tabs and layouts, and panes that move together.

// Short names for folders. Type /name in the path box, or the name in the palette (Ctrl+K).
const S = app.settings, G = 'Panes and tabs';
app.command({ title: 'Name this folder…', group: G, run: () => {
  if (!app.pane.path) return app.toast('Open a folder first');
  const n = (app.ask('Short name for ' + app.pane.path, app.pane.path.split('\\').pop().toLowerCase().replace(/\s+/g, '-')) || '').trim().toLowerCase();
  if (!n) return;
  if (/[\\/\s]/.test(n)) return app.toast('Use one word');
  S.set('aliases', Object.assign({}, S.get('aliases', {}), { [n]: app.pane.path })); app.toast('/' + n + ' now goes here');
} });
app.command({ title: 'Forget a folder name…', group: G, run: () => { const a = Object.assign({}, S.get('aliases', {})), k = Object.keys(a); if (!k.length) return app.toast('No folders have names yet'); const i = app.choose(k.map(x => '/' + x + '   ' + a[x])); if (i >= 0) { delete a[k[i]]; S.set('aliases', a); } } });

// Saves all the tabs of a pane, or of both panes, under a name and brings them back later.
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

// While linked, opening a subfolder or going up in one pane does the same in the other.
let linked = app.store.get('linked', false);
app.command({ title: 'Link the two panes (on or off)', group: G, run: () => { linked = !linked; app.store.set('linked', linked); app.toast(linked ? 'The panes now move together' : 'The panes move separately'); } });
app.on('navigate', (path, info) => {
  const was = info.from;
  if (!linked || !info.active || !was || !path || !app.other.path) return;
  const other = app.other.path.replace(/\\$/, ''), a = was.replace(/\\$/, ''), b = path.replace(/\\$/, '');
  let to = '';
  if (b.toLowerCase().startsWith(a.toLowerCase() + '\\')) to = other + b.slice(a.length);
  else if (a.toLowerCase().startsWith(b.toLowerCase() + '\\')) { const up = a.slice(b.length + 1).split('\\').length; to = other.split('\\').slice(0, -up).join('\\'); if (/^.:$/.test(to)) to += '\\'; }
  if (to && app.exists(to)) app.other.go(to);
});
