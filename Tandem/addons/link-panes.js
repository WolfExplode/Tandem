// While linked, opening a subfolder or going up in one pane does the same in the other.
let on = app.store.get('on', false);
app.command({ title: 'Link the two panes (on or off)', group: 'Panes and tabs', run: () => { on = !on; app.store.set('on', on); app.toast(on ? 'The panes now move together' : 'The panes move separately'); } });
app.on('navigate', (path, info) => {
  const was = info.from;
  if (!on || !info.active || !was || !path || !app.other.path) return;
  const other = app.other.path.replace(/\\$/, ''), a = was.replace(/\\$/, ''), b = path.replace(/\\$/, '');
  let to = '';
  if (b.toLowerCase().startsWith(a.toLowerCase() + '\\')) to = other + b.slice(a.length);
  else if (a.toLowerCase().startsWith(b.toLowerCase() + '\\')) { const up = a.slice(b.length + 1).split('\\').length; to = other.split('\\').slice(0, -up).join('\\'); if (/^.:$/.test(to)) to += '\\'; }
  if (to && app.exists(to)) app.other.go(to);
});
