// Replaces the running program, presses Update, and checks from the new copy that everything is as it was. Run it through tests/hidden.py.
const F = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), exe = OUT.replace(/out$/, 'data\\app\\Tandem.exe');
const lines = app.store.get('lines', []), ok = (name, cond, extra) => lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra)));
const tabs = () => app.pane.tabs.map(t => t.path.slice(F.length)).join(), ready = () => app.test('where').update[2] > 0;
const finish = () => { const bad = lines.filter(l => l.startsWith('FAIL')).length; lines.push(bad ? bad + ' FAILED' : 'All passed'); app.writeText(OUT + '\\update.txt', lines.join('\r\n')); app.test('quit'); };
(async () => {
  if (app.store.get('lines', null)) {
    await app.sleep(1500);
    ok('it starts again with the same tabs', tabs() === '\\A,\\B,\\Look' && app.pane.tabs[1].current, tabs());
    const d = app.test('tools');
    ok('the tools are open again, with the same one in view', d.tabs.join() === 'Find files,Create several folders' && d.front === 'Create several folders' && d.up, d);
    ok('one with a window of its own has it back', d.out.length === 1 && d.out[0].title === 'Git' && !d.out[0].shown && d.out[0].at.join() === '70,80,900,500', d.out);
    app.test('tray', 'show'); ok('and shows it along with the main window', app.test('tools').out[0].shown, app.test('tools').out);
    ok('and as tall', d.tall === app.store.get('tall', 0), [d.tall, app.store.get('tall', 0)]);
    ok('the new copy has nothing to update to', !ready(), app.test('where').update);
    return finish();
  }
  app.test('show', 1500, 900); app.pane.tabs = ['A', 'B', 'Look'].map((n, i) => ({ path: F + '\\' + n, current: i === 1 }));
  ['Find files', 'Create several folders', 'Git'].forEach(t => app.test('command', t)); app.panel({ title: 'Halfway', fields: [{ key: 'a' }] });
  app.test('tools', 'undock', 'Git'); app.test('tools', 'move', 'Git', 70, 80, 900, 500);
  app.store.set('tall', app.test('tools', 'show', 'Create several folders').tall);
  await app.sleep(5000); ok('no Update button without a new version', !ready(), app.test('where').update);
  await app.run(['cmd', '/c', 'ren', exe, 'Tandem.old.exe'], { show: 'hidden' }); await app.sleep(2500); ok('nor while the program is missing', !ready());
  await app.run(['powershell', '-NoProfile', '-Command', "Copy-Item '" + exe.replace('Tandem.exe', 'Tandem.old.exe') + "' '" + exe + "'; (Get-Item '" + exe + "').LastWriteTime = Get-Date"], { show: 'hidden' });
  for (let i = 0; i < 100 && !ready(); i++) await app.sleep(100);
  ok('a new version brings the button', ready(), app.test('where').update); await app.sleep(300); app.test('grab', OUT + '\\update.png');
  app.store.set('lines', lines);
  const r = app.test('where').update, x = (r[0] + r[2]) / 2 | 0, y = (r[1] + r[3]) / 2 | 0; app.test('mouse', x, y, x, y);
})().catch(e => { ok('update', false, String(e.stack || e)); finish(); });
