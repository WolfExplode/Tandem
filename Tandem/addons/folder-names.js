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
