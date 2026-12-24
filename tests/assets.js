// The Assets view: what is grouped, and that a tile acts for all of its files. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE') + '\\Assets', TO = app.env('TANDEM_FIXTURE') + '\\AssetsTo', OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const until = async (f, ms) => { for (let i = 0; i < (ms || 6000) / 50; i++) { if (f()) return true; await app.sleep(50); } return false; };
const state = () => app.test('state', 99), T = () => app.pane.items, tile = (label, ext) => T().filter(i => i.label === label && (!ext || i.ext === ext))[0], short = () => T().map(i => i.label + ':' + (i.files || []).length);
const pick = (t) => app.pane.select([t.path]), leafs = (l) => l.map(p => p.slice(p.lastIndexOf('\\') + 1)).sort().join();
(async () => {
  app.mkdir(TO); app.test('show', 1500, 900); app.pane.go(R); app.other.go(TO); await until(() => !state().loading && T().length > 4);
  const plain = T().length;
  await step('grouping', async () => {
    app.test('command', 'Assets: materials, models and HDRIs'); ok('the view opens', await until(() => app.pane.title === 'Assets in Assets'), app.pane.title);
    ok('headings', state().heads.join() === 'Materials=6,Models=2,HDRIs=1,Projects=2,Images=3', state().heads);
    const b = tile('Bricks076'); ok('both sizes and the preview are one material', b && b.files.length === 9 && /1K, 2K/.test(b.note), b);
    ok('a name inside a name', tile('Rusty_Metal') && tile('Rusty_Metal').files.length === 4, short()); ok('the workflow at the end is not a map', tile('TilesFish') && tile('TilesFish').files.length === 2, short());
    ok('maps without a name use the folder', tile('Lamp') && tile('Lamp').files.length === 2, short()); ok('a folder that is only a number', tile('Decals 007') && tile('Decals 007').files.length === 4, short()); ok('one map in several sizes', tile('ultufiac') && tile('ultufiac').files.length === 3, short()); ok('one map alone is a picture', tile('lonely_Roughness') && tile('lonely_Roughness').files.length === 1, short());
    ok('a model keeps its materials file', leafs(tile('chair', '.obj').files) === 'chair.mtl,chair.obj,chair_preview.png' || leafs(tile('chair', '.obj').files) === 'chair.mtl,chair.obj', tile('chair', '.obj'));
    ok('sizes of one sky', tile('lounge') && tile('lounge').files.length === 2, short()); ok('frames', tile('rain') && /^20 frames/.test(tile('rain').note), tile('rain')); ok('other files stay out', !T().some(i => /readme/.test(i.name)), short());
    ok('no addon problem', !/problem/i.test(state().toast), state().toast);
  });
  await step('a tile acts for its files', async () => {
    pick(tile('Rusty_Metal')); const want = 'Rusty_Metal_basecolor.png,Rusty_Metal_metallic.png,Rusty_Metal_normal.png,Rusty_Metal_roughness.png';
    ok('addons get every file', leafs(app.pane.paths) === want && app.pane.tiles.length === 1, app.pane.paths);
    const undo = state().undo; app.act('copy-other'); ok('copying takes every file', await until(() => leafs(app.list(TO).map(i => i.path)) === want), app.list(TO).map(i => i.name));
    await until(() => state().undo > undo); app.act('undo'); ok('undone in one step', await until(() => !app.list(TO).length), app.list(TO).map(i => i.name));
    pick(tile('Rusty_Metal')); app.test('edit', ['Old_Iron', 13]); ok('renaming renames every file', await until(() => app.exists(R + '\\Old_Iron_normal.png') && !app.exists(R + '\\Rusty_Metal_basecolor.png')), [state().toast, app.list(R).map(i => i.name)]);
    ok('and the tile', await until(() => tile('Old_Iron')), short()); await app.sleep(200); app.act('undo'); ok('undone in one step too', await until(() => app.exists(R + '\\Rusty_Metal_normal.png') && !app.exists(R + '\\Old_Iron_basecolor.png')), state().toast);
    ok('the tile follows', await until(() => tile('Rusty_Metal'), 9000), short());
    pick(tile('Lamp')); app.test('edit', ['Torch', 13]); ok('names that differ are left alone', /don't all start/.test(state().toast) && app.exists(R + '\\Lamp\\normal.png'), state().toast);
  });
  await step('changes on the disk', async () => {
    app.pane.select([tile('Bricks076').path]); await app.copyAs([[R + '\\photo.jpg', R + '\\Lamp\\height.png']]);
    ok('a new map joins its material', await until(() => tile('Lamp') && tile('Lamp').files.length === 3, 9000), short()); ok('the selection stays', app.pane.tiles.length === 1 && app.pane.tiles[0].label === 'Bricks076', app.pane.tiles.map(t => t.label));
    app.act('undo'); ok('and leaves it', await until(() => tile('Lamp') && tile('Lamp').files.length === 2, 9000), short());
  });
  await step('corrections', async () => {
    app.pane.select([tile('photo').path, tile('lonely_Roughness').path]); ok('two pictures can be grouped', app.test('item', 'Group as one asset'), app.test('menuitem', '')); ok('they are one tile', await until(() => T().some(i => i.files.length === 2 && leafs(i.files) === 'lonely_Roughness.jpg,photo.jpg')), short());
    pick(T().filter(i => leafs(i.files) === 'lonely_Roughness.jpg,photo.jpg')[0]); app.test('item', 'Group automatically again'); ok('and apart again', await until(() => tile('photo') && tile('lonely_Roughness')), short());
    pick(tile('TilesFish')); app.test('item', 'Take apart'); ok('a set can be taken apart', await until(() => !tile('TilesFish') && tile('TilesFish_COL_1K_METALNESS')), short());
    app.pane.select([tile('TilesFish_COL_1K_METALNESS').path, tile('TilesFish_NRM_1K_METALNESS').path]); app.test('item', 'Group automatically again'); ok('and put back', await until(() => tile('TilesFish')), short());
  });
  await step('kinds and filter', async () => {
    app.pane.filter = 'brick'; ok('typing filters by name', short().join() === 'Bricks076:9', short()); app.pane.filter = '.fbx'; ok('and by type', short().join() === 'chair:2' || short().join() === 'chair:1', short()); app.pane.filter = '';
    app.test('pick', 'Images'); app.test('command', 'Kinds of assets to show'); ok('a kind can be left out', !state().heads.some(h => /^Images/.test(h)) && state().heads.length === 4, state().heads); ok('the status bar says so', app.test('status').some(s => s === 'Materials, Models, HDRIs, Projects'), app.test('status'));
    app.test('pick', 'Images'); app.test('command', 'Kinds of assets to show'); ok('and brought back', state().heads.length === 5, state().heads);
  });
  await step('pictures', async () => {
    app.act('detail'); pick(tile('Bricks076')); await app.sleep(700); const i = app.test('info').sections.map(s => s.title).indexOf('Files of the asset'); ok('the details list the files', i >= 0, app.test('info').sections);
    if (i >= 0) { app.test('info', 'section', i); await app.sleep(400); const s = JSON.stringify(app.test('info').sections[i]); ok('with what each one is', /Normal \(DirectX\) 2K/.test(s) && /Color 1K/.test(s), s); }
    app.test('grab', OUT + '\\assets.png'); app.settings.set('theme', 'light'); app.pane.view = 'details'; await app.sleep(400); app.test('grab', OUT + '\\assets-list.png'); app.settings.set('theme', 'dark'); app.pane.view = 'thumbs';
  });
  await step('leaving', async () => {
    pick(tile('Bricks076')); app.test('item', 'Show its files'); ok('its files open in a new tab', await until(() => app.pane.path === R + '\\Bricks' && app.pane.paths.length === 9), [app.pane.path, app.pane.paths]);
    app.act('closetab'); ok('and the assets are still there', await until(() => app.pane.title === 'Assets in Assets'), app.pane.title);
    app.test('command', 'Assets: materials, models and HDRIs'); ok('the same key goes back to the folder', await until(() => !app.pane.title && T().length === plain), [app.pane.title, T().length]);
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\assets.txt', lines.join('\n')); app.test('quit');
})();
