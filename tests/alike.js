// Finding assets that look like another one. Run it through tests/hidden.py. Needs czkawka and its model in Tandem\look.
const F = app.env('TANDEM_FIXTURE'), R = F + '\\Alike', OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); app.writeText(OUT + '\\alike.txt', lines.join('\n')); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const until = async (f, ms) => { for (let i = 0; i < (ms || 5000) / 50; i++) { if (f()) return true; await app.sleep(50); } return false; };
const names = () => app.pane.items.map(i => i.label), V = (...a) => app.test('view', 'places', ...a), row = (id) => (V() || { rows: [] }).rows.filter(r => r.id === id)[0], inList = () => app.pane.list === 'assets|library';
const has = (l, w) => l.every(n => n.indexOf(w) >= 0), idle = () => row('x:') && names().length && !/looking|searching/.test(app.test('tools').status || '');
const settled = async (f) => { await until(() => idle() && f(names()), 15000); return names(); };
(async () => {
  app.test('show', 1500, 900); app.pane.go(F + '\\Elsewhere'); await until(() => app.pane.items.length === 2);
  if (!app.exists(app.env('TANDEM_LOOK') + '\\czkawka_cli.exe')) lines.push('skipped: czkawka is not in Tandem\\look');
  else {
    await step('look-alikes', async () => {
      app.pane.select(['new.png']); app.test('command', 'Find look-alikes in the library'); ok('without a library it says so', /Add a folder/.test(app.test('state', 9).toast), app.test('state', 9).toast);
      app.test('command', 'Library'); await until(inList); app.test('answer', R); app.test('cell', 'add'); await until(() => names().length === 10); ok('the samples are there', names().length === 10, names());
      const at = app.pane.items.filter(i => i.label === 'thing stripes 0')[0]; app.pane.select([at.path]); await app.sleep(100);
      ok('it is on the menu', (app.test('menuitem') || []).indexOf('Find look-alikes') >= 0, app.test('menuitem')); app.test('menuitem', 'Find look-alikes');
      let l = await settled(l => l.length === 10); ok('itself comes first', l[0] === 'thing stripes 0', l); ok('then the same pattern in other colors', /stripes/.test(l[1]) && l.slice(0, 5).filter(n => /stripes/.test(n)).length === 3, l); ok('also of a material, by its color map', l.slice(0, 5).indexOf('Cloth') >= 0, l);
      ok('the panel says what they are like', /thing stripes 0/.test(row('x:').text), row('x:')); app.test('grab', OUT + '\\alike.png');
      V('pick', ['k:Materials']); await until(() => names().length === 1); ok('within one kind', names().join() === 'Cloth', names()); V('pick', ['k:']); await until(() => names().length === 10);
      app.test('fill', { find: 'dots' }); await until(() => names().length === 3); ok('with words as well', has(names(), 'dots'), names()); app.test('fill', { find: '' }); await until(() => names().length === 10);
      V('pick', ['x:']); await until(() => !row('x:')); ok('and back to everything', !row('x:') && names().length === 10 && names()[0] === 'Cloth', names());
    });
    await step('from elsewhere', async () => {
      app.pane.go(F + '\\Elsewhere'); await until(() => !inList() && app.pane.items.length === 2); app.pane.select(['notes.txt']); await app.sleep(100); ok('not for other files', (app.test('menuitem') || []).indexOf('Find look-alikes') < 0, app.test('menuitem'));
      app.pane.select(['new.png']); await app.sleep(100); app.test('menuitem', 'Find look-alikes'); await until(inList); const l = await settled(l => l.length === 10 && l[0].indexOf('dots') > 0); ok('a picture outside the library', has(l.slice(0, 3), 'dots'), l);
    });
    await step('descriptions', async () => {
      app.test('fill', { find: 'blue stripes' }); await until(() => !names().length); ok('typing searches the names', !names().length && !!row('d:'), [names(), row('d:')]);
      V('pick', ['d:']); let l = await settled(l => l.length === 10); ok('a description finds what fits it', l[0] === 'thing stripes 1', l); ok('the box is free for names', app.test('field', 'find').text === '' && /blue stripes/.test(row('x:').text), [app.test('field', 'find'), row('x:')]);
      app.test('fill', { find: 'red polka dots' }); await app.sleep(100); app.test('enter', 'find'); await until(() => row('x:') && /red polka/.test(row('x:').text)); l = await settled(l => l.length === 10); ok('Enter does the same', l[0] === 'thing dots 0', l); app.test('grab', OUT + '\\alike-words.png');
    });
    await step('new files', async () => {
      await app.copyAs([[F + '\\Elsewhere\\new.png', R + '\\d\\new.png']]); await until(() => app.test('view', 'places').rows.some(r => r.id === 'k:' && r.side === '11'), 9000); app.pane.go(F + '\\Elsewhere'); await until(() => !inList() && app.pane.items.length === 2); app.pane.select(['new.png']); await app.sleep(100); app.test('menuitem', 'Find look-alikes');
      await until(inList); const l = await settled(l => l[0] === 'new'); ok('are looked at when needed', l[0] === 'new' && l.length === 11, l);
      app.test('command', 'Library'); await until(() => !inList()); ok('no addon problem', !/problem/i.test(app.test('state', 9).toast), app.test('state', 9).toast);
    });
  }
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\alike.txt', lines.join('\n')); app.test('quit');
})();
