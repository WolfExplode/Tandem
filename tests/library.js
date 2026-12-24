// The library: an addon with a panel and a list tab that belong together. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE') + '\\Library', OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } app.writeText(OUT + '\\library.txt', lines.concat('stopped after ' + n).join('\n')); };
const until = async (f, ms) => { for (let i = 0; i < (ms || 7000) / 50; i++) { if (f()) return true; await app.sleep(50); } return false; };
const D = () => app.test('docks'), shot = (n) => app.test('grab', OUT + '\\library-' + n + '.png'), V = (...a) => app.test('view', 'places', ...a), row = (id) => ((V() || { rows: [] }).rows).filter(r => r.id === id)[0] || {};
const f = (p) => 'f:' + (R + '\\' + p).toLowerCase(), names = () => app.pane.items.map(i => i.label).sort().join(), here = (d) => D()[d].tabs.join(), inList = () => app.pane.list === 'assets|library', toast = () => app.test('state', 9).toast;
const pick = (...ids) => V('pick', ids), menu = async (id, entry) => { app.test('pick', entry); V('menu', [id]); await app.sleep(200); };
(async () => {
  app.test('show', 1500, 900); app.pane.go(R); app.other.go(R + '\\Models'); await until(() => app.pane.items.length > 1);
  await step('opening', async () => {
    app.test('command', 'Library'); await until(inList); const d = D(); ok('the panel opens left and the assets among the folders', d.left.tabs.join() === 'Library' && d.middle.tabs.join() === 'Library,Assets' && d.middle.cur === 1, d);
    ok('it says what to do first', /Add the folders/.test(V().empty) && !V().rows.length, V()); ok('the other pane is still a folder', app.other.path === R + '\\Models', app.other.path); await app.sleep(200); shot('empty');
  });
  await step('folders', async () => {
    app.test('answer', R + '\\Textures'); app.test('cell', 'add'); ok('a folder is added', await until(() => names() === 'Brick,Oak,Pine'), names());
    ok('with its counts', row('k:').side === '3' && row('k:Materials').side === '3' && row(f('Textures')).side === '3', V().rows); ok('its folders unfold', row(f('Textures\\Wood')).side === '2' && row(f('Textures\\Wood')).indent === 1, V().rows);
    ok('one asset alone needs no folder', !row(f('Textures\\Brick')).id, V().rows);
    app.test('cell', 'add'); await app.sleep(100); ok('not twice', /already in the library/.test(toast()), toast());
    app.test('answer', R); app.test('cell', 'add'); ok('the folder above takes its place', await until(() => names() === 'Brick,Oak,Pine,chair,sky') && !row(f('Textures')).indent !== true && V().rows.filter(r => /^f:./.test(r.id) && !r.indent).length === 1, [names(), V().rows]);
    app.test('answer', '');
  });
  await step('narrowing down', async () => {
    pick('k:Materials'); await until(() => names() === 'Brick,Oak,Pine'); ok('one kind', names() === 'Brick,Oak,Pine', names()); ok('the folders count that kind', row('f:' + R.toLowerCase()).side === '3' && row(f('Models')).side === undefined, V().rows);
    pick(f('Textures')); await app.sleep(150); V('fold', [f('Textures')]); await until(() => row(f('Textures\\Wood')).id); pick(f('Textures\\Wood')); await until(() => names() === 'Oak,Pine'); ok('and one folder', names() === 'Oak,Pine', names());
    ok('both stay picked', row('k:Materials').sel && row(f('Textures\\Wood')).sel, V().rows.filter(r => r.sel)); ok('the kinds count that folder', row('k:Materials').side === '2' && row('k:Models').side === '0', V().rows);
    shot('picked'); app.test('fill', { find: 'oak 2k' }); await until(() => names() === 'Oak'); ok('words can be a name and a size', names() === 'Oak', names()); app.test('fill', { find: 'oak 8k' }); await app.sleep(100); ok('nothing found', !app.pane.items.length, names());
    app.test('fill', { find: '' }); pick('k:'); await app.sleep(100); pick('f:'); await until(() => app.pane.items.length === 5); ok('everything again', app.pane.items.length === 5, names());
    app.test('fill', { find: 'wood' }); await app.sleep(100); ok('the folder counts as a word', names() === 'Oak,Pine', names()); app.test('fill', { find: '' }); await app.sleep(100);
  });
  await step('the tab', async () => {
    const at = app.pane.items.filter(i => i.label === 'Oak')[0]; app.pane.select([at.path]); await app.sleep(100); ok('a tile stands for its files', app.pane.paths.length === 2 && app.pane.tiles.length === 1, app.pane.paths);
    app.pane.go(R + '\\Models'); await until(() => !inList()); ok('a folder opens beside it', app.pane.path === R + '\\Models' && here('middle') === 'Library,Assets,Models', [app.pane.path, D().middle]); ok('addons see only folders as tabs', app.pane.tabs.length === 2, app.pane.tabs);
    pick('k:Models'); await until(inList); ok('picking in the panel brings it back', inList() && names() === 'chair', names()); pick('k:'); await until(() => app.pane.items.length === 5); ok('the selection is kept in it', D().middle.tabs.length === 3);
    app.act('closetab'); await until(() => !inList()); ok('it can be closed', here('middle') === 'Library,Models', D().middle); app.act('reopen'); await app.sleep(150); ok('and is not reopened as a folder', here('middle').indexOf('Assets') < 0, D().middle);
    pick('k:Models'); await until(() => names() === 'chair'); ok('it comes back filled and narrowed down', inList() && names() === 'chair', names()); pick('k:'); await until(() => app.pane.items.length === 5);
  });
  await step('changes on the disk', async () => {
    app.pane.select([app.pane.items.filter(i => i.label === 'Pine')[0].path]); app.mkdir(R + '\\Textures\\Wood\\Elm'); await app.copyAs([[R + '\\Textures\\Wood\\Oak_2K_Color.png', R + '\\Textures\\Wood\\Elm\\Elm_2K_Color.png'], [R + '\\Textures\\Wood\\Oak_2K_Normal.png', R + '\\Textures\\Wood\\Elm\\Elm_2K_Normal.png']]);
    ok('new files show by themselves', await until(() => /Elm/.test(names()), 9000), names()); ok('the selection stays', app.pane.tiles.length === 1 && app.pane.tiles[0].label === 'Pine', app.pane.tiles.map(t => t.label)); ok('the counts follow', row(f('Textures\\Wood')).side === '3', row(f('Textures\\Wood')));
    const hid = app.pane.items.filter(i => i.label === 'Elm')[0]; app.pane.go(R); await until(() => !inList()); await app.trash([R + '\\Textures\\Wood\\Elm']); ok('and go, also while out of view', await until(() => row(f('Textures\\Wood')).side === '2', 9000), row(f('Textures\\Wood'))); pick('f:'); await until(inList); ok('without a trace', !/Elm/.test(names()) && !!hid, names());
  });
  await step('leaving out and removing', async () => {
    await menu(f('Textures\\Wood'), 'Leave out of the library'); ok('a folder can be left out', await until(() => names() === 'Brick,chair,sky'), names()); ok('its files are still there', app.exists(R + '\\Textures\\Wood\\Oak_2K_Color.png'));
    app.test('cell', 'again'); await app.sleep(700); ok('and stays out', names() === 'Brick,chair,sky', names());
    await menu('f:' + R.toLowerCase(), 'Bring back what was left out (1)'); ok('and brought back', await until(() => names() === 'Brick,Oak,Pine,chair,sky'), names());
  });
  await step('settings', async () => {
    const cell = (k) => app.test('cell', k), value = (k) => app.test('panelvalue', k), shut = () => { app.test('tools', 'close', 'Library settings'); };
    cell('set'); ok('they open in a tab', await until(() => /Library settings/.test(here('middle'))), D().middle); await app.sleep(200); shot('settings-tab');
    pick('k:'); await until(inList); app.test('tools', 'undock', 'Library settings'); await app.sleep(150); app.test('tools', 'dock', 'Library settings', 'bottom'); await until(() => value('skip') === ''); ok('with every kind on', value('kind:Images') === true, value('kind:Images'));
    app.test('answer', R + '\\Textures\\Wood'); cell('out:0'); ok('a folder can be left out there', await until(() => names() === 'Brick,chair,sky'), names()); await app.sleep(200); shot('settings');
    app.test('answer', 'C:\\'); cell('out:0'); await app.sleep(100); ok('only one inside', /Pick a folder inside/.test(toast()), toast()); cell('back:0:0'); ok('and brought back', await until(() => names() === 'Brick,Oak,Pine,chair,sky'), names());
    app.test('fill', { skip: 'wood; nothing*' }); ok('folders with a name are left out everywhere', await until(() => names() === 'Brick,chair,sky'), names()); app.test('fill', { skip: '' }); ok('until it is taken away', await until(() => names() === 'Brick,Oak,Pine,chair,sky'), names());
    cell('kind:Models'); ok('a kind can be hidden', await until(() => names() === 'Brick,Oak,Pine,sky'), names()); cell('kind:Models'); ok('and shown', await until(() => names() === 'Brick,Oak,Pine,chair,sky'), names());
    app.test('answer', ''); shut(); app.test('tools', 'show', 'Library'); await app.sleep(200); ok('closing them leaves the library', JSON.stringify(D()).indexOf('Library settings') < 0 && row('k:').side === '5', V());
    cell('set'); await until(() => /settings/.test(JSON.stringify(D()))); app.test('tools', 'show', 'Library'); app.test('command', 'Library'); if (D().left.up) app.test('command', 'Library'); ok('they close with it', await until(() => !D().left.up && JSON.stringify(D()).indexOf('Library settings') < 0), D()); app.test('command', 'Library'); await until(() => names() === 'Brick,Oak,Pine,chair,sky');
  });
  await step('its order', async () => {
    app.pane.view = 'sort:-Name'; await until(() => !app.test('state', 9).heads.length); ok('it can be sorted', app.pane.items[0].label === 'sky', app.pane.items.map(i => i.label)); app.test('cell', 'again'); await app.sleep(500);
    await app.copyAs([[R + '\\Textures\\Wood\\Oak_2K_Color.png', R + '\\tree.png']]); await until(() => /tree/.test(names()), 9000); await app.sleep(300); ok('which new files keep', app.pane.items[0].label === 'tree', app.pane.items.map(i => i.label)); await app.trash([R + '\\tree.png']); await until(() => !/tree/.test(names()), 9000); app.pane.view = 'sort:Name';
  });
  await step('one app', async () => {
    const s = app.test('session'), t = s.panes[0].tabs.filter(x => x.list); ok('the tab is saved', t.length === 1 && t[0].title === 'Assets', s.panes[0].tabs); ok('and the library', /oak_2k/i.test(app.readText(app.dataFolder + '\\library.json')));
    app.test('command', 'Library'); await until(() => !D().left.up); ok('the same key closes both', !D().left.up && here('middle').indexOf('Assets') < 0, D()); app.test('command', 'Library'); await until(() => names() === 'Brick,Oak,Pine,chair,sky'); ok('and opens both, with everything there', inList() && here('left') === 'Library' && app.pane.items.length === 5, names());
    app.act('detail'); app.pane.select([app.pane.items.filter(i => i.label === 'Brick')[0].path]); await app.sleep(500); shot('all'); app.settings.set('theme', 'light'); await app.sleep(300); shot('light'); app.settings.set('theme', 'dark');
    ok('no addon problem', !/problem/i.test(toast()), toast());
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\library.txt', lines.join('\n')); app.test('quit');
})();
