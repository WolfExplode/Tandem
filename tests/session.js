// Starts from a session saved before there were docks (written by run.ps1), rearranges it, restarts Tandem and looks again. The second copy runs this file too.
const F = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), lines = app.store.get('lines', []); let bad = app.store.get('bad', 0);
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const D = (...a) => app.test('docks', ...a), T = () => app.test('tools'), settle = () => app.sleep(500), R = app.env('TANDEM_OUT') + '\\session', one = R + '\\one', two = R + '\\two';
(async () => {
  try {
    if (!app.store.get('again', false)) {
      app.test('show', 1500, 900); await settle(); let d = D();
      ok('old sessions keep their folders', d.middle.tabs.join() === 'A,B' && d.middle.cur === 1 && d.middle2.tabs.join() === 'Big' && app.pane.path === F + '\\B', d);
      ok('the tree and the details', d.left.tabs.join() === 'Folders' && d.left.open && d.right.tabs.join() === 'Details' && d.right.open && d.right.size === 333, d);
      ok('the tools at the bottom', d.bottom.tabs.join() === 'Find files,Git' && d.bottom.cur === 0 && d.bottom.open && d.bottom.size === 301, d.bottom); app.test('grab', OUT + '\\session-old.png');
      for (const r of [one, two]) { app.mkdir(r); await app.exec(['git', 'init', '-q', '-b', r === one ? 'first' : 'second', r]); app.writeText(r + '\\new.txt', 'x'); }
      app.pane.tabs = [{ path: F + '\\A', current: true }, { path: one }, { path: two }]; await settle();
      D('move', 'bottom', 1, 'middle'); D('group', 'middle', [1, 2, 3], 'Project'); D('pick', 'middle', 2); await settle(); D('pick', 'middle', 0); await settle(); D('move', 'left', 0, 'right'); D('move', 'bottom', 0, 'left'); D('shut', 'right');
      const s = () => app.test('field', 'branch'); D('shut', 'left'); D('pick', 'middle', 3); await app.sleep(1200); ok('Git follows the folder of its group', app.pane.path === F + '\\A' && /second/.test((s() || {}).text), [app.pane.path, s(), D().middle]);
      app.test('grab', OUT + '\\session-group.png'); D('shut', 'left'); await settle();
      app.test('answer', F + '\\LibraryKept'); app.test('command', 'Library'); await settle(); app.test('cell', 'add'); await app.sleep(1500); D('pick', 'middle', 0); await settle(); app.store.set('was', D()); app.store.set('lines', lines); app.store.set('bad', bad); app.store.set('again', true); app.act('restart'); return;
    }
    await app.sleep(1200); app.test('show', 1500, 900); await settle(); const d = D(), was = app.store.get('was', {}), g = app.test('group'); app.test('grab', OUT + '\\session-new.png');
    for (const k of ['middle', 'middle2', 'left', 'right', 'bottom']) ok(k + ' is as it was', ['tabs', 'cur', 'up', 'open', 'size'].every(x => JSON.stringify(d[k][x]) === JSON.stringify(was[k][x])), [d[k], was[k]]);
    ok('with its group', g.length === 1 && g[0].name === 'Project' && g[0].here === 3, g); ok('and the active folder', d.act === was.act, [d.act, was.act]);
    ok('the library and its tab came back', d.left.tabs.includes('Library') && d.middle.tabs.includes('Assets'), d); D('pick', 'middle', d.middle.tabs.indexOf('Assets')); await settle(); ok('with what is in it', app.pane.list === 'assets|library' && app.pane.items.length === 5, app.pane.items.map(i => i.label));
  } catch (e) { ok('session', false, String(e.stack || e)); }
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\session.txt', lines.join('\n')); app.test('quit');
})();
