// Finding a picture by a part of it. Run it through tests/hidden.py. Needs czkawka and its models in Tandem\look.
// Faces are not covered, as there are none to put here.
const F = app.env('TANDEM_FIXTURE'), R = F + '\\Scenes', OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); app.writeText(OUT + '\\findpicture.txt', lines.join('\n')); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const until = async (f, ms) => { for (let i = 0; i < (ms || 5000) / 50; i++) { if (f()) return true; await app.sleep(50); } return false; };
const names = () => app.pane.items.map(i => i.name), inList = () => app.pane.list === 'find-picture|found', toast = () => app.test('state', 9).toast, heads = () => app.test('state', 9).heads, DATA = app.dataFolder + '\\addon-data.json', data = () => (app.exists(DATA) ? JSON.parse(app.readText(DATA)) : {})['find-picture'] || {}, about = () => (data().about || {}).pictures;
const find = async (name) => { app.pane.go(F + '\\Cuts'); await until(() => !inList() && app.pane.items.length === 3); app.pane.select([name]); await app.sleep(100); app.test('menuitem', 'Find this on my computer'); };
(async () => {
  app.test('show', 1500, 900); app.pane.go(F + '\\Cuts'); await until(() => app.pane.items.length === 3);
  if (!app.exists(app.env('TANDEM_LOOK') + '\\czkawka_cli.exe')) lines.push('skipped: czkawka is not in Tandem\\look');
  else {
    await step('folders', async () => {
      await find('cut 3.png'); ok('without folders it says so', await until(() => /Add the folders/.test(toast())), toast()); ok('and opens its settings', app.test('tools').title === 'Picture search' || /Picture search/.test(JSON.stringify(app.test('tools'))), app.test('tools'));
      app.test('answer', R); app.test('cell', 'add'); ok('it looks at the pictures', await until(() => about() === 7, 25000), data());
      app.test('answer', R + '\\a'); app.test('cell', 'add'); await app.sleep(100); ok('a folder inside is searched already', /already/.test(toast()), toast()); app.test('grab', OUT + '\\findpicture-settings.png');
    });
    if (!bad) await step('a part', async () => {
      await find('cut 3.png'); ok('the results open', await until(() => inList() && names().length > 0, 25000), [toast(), names()]);
      ok('the picture it was cut from comes first', names()[0] === 'scene 3.png' && names().length === 7, names()); ok('under a heading of its own', heads().join('|').indexOf('Contains this') === 0 && /Looks similar/.test(heads().join('|')), heads()); ok('and it says so', /1 match$/.test(toast()), toast()); await app.sleep(500); app.test('grab', OUT + '\\findpicture.png');
      const t = Date.now(); await find('cut 6.png'); ok('another', await until(() => inList() && names()[0] === 'scene 6.png', 9000), names()); lines.push('      took ' + (Date.now() - t) + ' ms');
      await find('cut 9.png'); await until(() => /No exact/.test(toast()), 9000); ok('one that is not there', /No exact match/.test(toast()) && heads().join() === 'Looks similar=7', [toast(), heads()]);
    });
    if (!bad) await step('left out', async () => {
      app.test('command', 'Picture search settings'); await app.sleep(200); app.test('cell', 'drop:0'); ok('without folders nothing is known', await until(() => about() === 0, 15000), data());
      const all = JSON.parse(app.readText(DATA)); all['find-picture'].skip = 'private'; app.writeText(DATA, JSON.stringify(all));  // as typed in another window
      app.test('answer', R); app.test('cell', 'add'); ok('a folder by its name', await until(() => about() === 6, 15000), data());
      await find('cut 6.png'); ok('is not found any more', await until(() => inList() && /No exact/.test(toast()) && names().length === 6, 9000), [toast(), names()]);
    });
    if (!bad) await step('erasing', async () => {
      app.test('command', 'Picture search settings'); await app.sleep(200); app.test('cell', 'erase'); ok('everything is forgotten', await until(() => !data().about && !app.exists(app.dataFolder + '\\pictures.bin') && !app.exists(app.dataFolder + '\\pictures.txt'), 9000), data()); ok('no addon problem', !/problem/i.test(toast()), toast());
    });
  }
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\findpicture.txt', lines.join('\n')); app.test('quit');
})();
