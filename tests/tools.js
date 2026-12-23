// Tests undo, tabs and the file tools through their real panels and menu entries, on files made here.
const T = app.env('TANDEM_FIXTURE') + '\\T', PIC = app.env('TANDEM_FIXTURE') + '\\A\\pic.png', OUT = app.env('TANDEM_OUT');
const lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const state = () => app.test('state', 99), names = () => app.pane.items.map(i => i.name);
const until = async (f, ms) => { for (let i = 0; i < (ms || 8000) / 40; i++) { if (f()) return true; await app.sleep(40); } return false; };
const settle = async () => { await app.sleep(60); await until(() => !state().loading); await app.sleep(60); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const put = (dir, files) => { app.mkdir(T + '\\' + dir); Object.keys(files).forEach(k => app.writeText(T + '\\' + dir + '\\' + k, files[k])); return T + '\\' + dir; };
const has = (p) => app.exists(p), read = (p) => { try { return has(p) ? app.readText(p) : null; } catch (e) { return null; } };  // it may still be being copied
const undo = async (f) => { app.act('undo'); return until(f); };
const go = async (d, sel) => { app.pane.go(d); await settle(); if (sel) { app.pane.select(sel); await app.sleep(20); } };
(async () => {
  app.pane.tabs = [{ path: T.slice(0, -2) }]; app.other.tabs = [{ path: T.slice(0, -2) }]; await settle();
  await step('newer addons', async () => {
    const d = put('newer', { '01 Band - First song.mp3': '', '02 Band - Other.mp3': '', 'plain.txt': 'p' }), cmd = (n) => app.test('command', n), press = (n) => app.test('press', n || 0);
    await go(d); cmd('Create several folders'); app.test('fill', { list: 'Day {08-10}\nPhotos/2024' }); press(); ok('create folders', ['Day 08', 'Day 10', 'Photos\\2024'].every(x => has(d + '\\' + x))); ok('undone in one step', await undo(() => !has(d + '\\Day 09') && !has(d + '\\Photos')), names()); await settle();
    app.pane.select(['plain.txt']); cmd('Duplicate'); ok('duplicate', await until(() => has(d + '\\plain - copy.txt'))); await settle();
    app.pane.select(['01 Band - First song.mp3', '02 Band - Other.mp3']); cmd('Fill details from file names'); app.test('fill', { pattern: '{track} {artist} - {title}' }); press(); await until(() => /Saved|couldn/.test(state().status));
    const m = await app.meta(d + '\\01 Band - First song.mp3'); ok('details from names', m.title === 'First song' && m.artist === 'Band' && m.track === '1', [m, state().status]);
    await settle(); app.pane.select(['01 Band - First song.mp3', '02 Band - Other.mp3']); cmd('Batch rename'); app.test('fill', { find: '', to: '', name: '{artist}, {track:3} {title}', casing: 'Keep' }); await until(() => /Band, 001 First song/.test(state().text)); press(); await settle();
    ok('rename from details', names().includes('Band, 001 First song.mp3') && names().includes('Band, 002 Other.mp3'), [names(), state().text]);
    await app.setMeta([{ path: d + '\\plain.txt', tags: ['Keep me', 'x'], rating: 4 }]); const menu = (n) => { app.test('pick', n); app.test('press', 2); app.test('pick', 0); }; cmd('Find files'); menu(3); app.test('fill', { skip: '', text: 'Tags is keep me\nRating at least 3' }); await app.sleep(60); press(); await until(() => /found/.test(state().status)); await settle();
    ok('find by tag and rating', names().join() === 'plain.txt', [names(), state().status]); menu(4); await go(d);
    app.settings.set('aliases', { spot: d }); app.pane.go('/spot'); await settle(); ok('named folder', app.pane.path === d, app.pane.path); app.settings.set('aliases', {});
  });
  await step('undo', async () => {
    const a = put('undo', { 'one.txt': '1', 'two.txt': '2', 'keep.txt': 'old' }), b = put('undo-to', { 'keep.txt': 'new' });
    let r = app.renameAll([[a + '\\one.txt', a + '\\two.txt'], [a + '\\two.txt', a + '\\one.txt']]);
    ok('rename can swap two names', r.done === 2 && read(a + '\\one.txt') === '2', r);
    ok('undo a rename', await undo(() => read(a + '\\one.txt') === '1' && read(a + '\\two.txt') === '2'), read(a + '\\one.txt'));
    r = app.renameAll([[a + '\\one.txt', a + '\\x.txt'], [a + '\\two.txt', a + '\\x.txt']]);
    ok('two files never get one name', r.done === 0 && /Two files/.test(r.problem) && has(a + '\\one.txt'), r);
    await app.copy([a + '\\one.txt'], b); ok('undo a copy', await undo(() => !has(b + '\\one.txt')) && has(a + '\\one.txt'));
    await app.move([a + '\\one.txt', a + '\\two.txt'], b); ok('move', has(b + '\\two.txt') && !has(a + '\\one.txt'));
    ok('undo a move', await undo(() => read(a + '\\one.txt') === '1' && read(a + '\\two.txt') === '2') && !has(b + '\\two.txt'));
    await app.trash([a + '\\one.txt']); ok('delete', !has(a + '\\one.txt'));
    ok('undo a delete', await undo(() => read(a + '\\one.txt') === '1'), names());
    app.mkdir(a + '\\fresh'); app.writeText(a + '\\fresh\\work.txt', 'w'); app.act('undo'); await app.sleep(200);
    ok('undo never removes a folder with files in it', has(a + '\\fresh\\work.txt'), state().toast);
    app.mkdir(a + '\\blank'); ok('undo a new folder', await undo(() => !has(a + '\\blank')));
    await app.moveAs([[a + '\\two.txt', b + '\\deep\\er\\2.txt']]); ok('move to a new name and folder', read(b + '\\deep\\er\\2.txt') === '2');
    ok('undo it', await undo(() => read(a + '\\two.txt') === '2'));
  });
  await step('find', async () => {
    const d = put('find', { 'alpha.txt': 'the needle is here', 'beta.txt': 'NEEDLE', 'gamma.log': 'x' }); put('find\\in', { 'alpha2.txt': 'needle' }); put('find\\skipme', { 'alpha3.txt': 'needle' });
    const f = async (o) => (await app.find(Object.assign({ dirs: d }, o))).map(x => x.name).sort().join();
    ok('find by name', await f({ names: '*alpha*' }) === 'alpha.txt,alpha2.txt,alpha3.txt', await f({ names: '*alpha*' }));
    ok('find by contents', await f({ contains: 'needle', matchCase: true, skip: 'skipme' }) === 'alpha.txt,alpha2.txt', await f({ contains: 'needle', matchCase: true, skip: 'skipme' }));
    ok('find by size and folder', await f({ minSize: 5, maxSize: 7, deep: false }) === 'beta.txt', await f({ minSize: 5, maxSize: 7, deep: false }));
    ok('find by date', await f({ before: 1e12 }) === '', await f({ before: 1e12 }));
    await go(d); app.test('command', 'Find files'); app.test('pick', 4); app.test('press', 2); app.test('pick', 0); app.test('fill', { '1.v': 'alpha', skip: 'skipme' }); await app.sleep(60); app.test('press', 0); await until(() => /found$/.test(state().status)); await settle();
    ok('Find files panel', state().panel === 'Find files' && state().status === '2 found' && names().length === 2, [state().status, names()]);
  });
  await step('duplicates', async () => {
    const d = put('dup', { 'a.txt': 'same words', 'b.txt': 'same words', 'c.txt': 'diff words' }); put('dup\\sub', { 'a.txt': 'same words' });
    await go(d); app.test('command', 'Find duplicates'); app.test('fill', { min: 0 }); app.test('press', 0); await until(() => /extra|No dup/.test(state().status)); await settle();
    ok('duplicates by contents', /^2 extra copies/.test(state().status) && names().length === 3 && state().heads.length === 1, [state().status, state().heads]);
    app.test('press', 2); await app.sleep(50); ok('all but one copy selected', app.pane.selected.length === 2, app.pane.paths);
    await app.trash(app.pane.paths); await settle(); ok('deleted ones leave the list', names().length === 1 && has(d + '\\c.txt'), names());
    await undo(() => has(d + '\\b.txt') && has(d + '\\sub\\a.txt'));
  });
  await step('synchronize', async () => {
    const l = put('sync-l', { 'new.txt': 'n', 'changed.txt': 'longer text', 'same.txt': 's' }), r = put('sync-r', { 'changed.txt': 'old', 'extra.txt': 'e' }); put('sync-l\\dir\\deep', { 'x.txt': 'x' }); app.mkdir(l + '\\hollow');
    await app.copyAs([[l + '\\same.txt', r + '\\same.txt']]); ok('a clash never asks in a test', await app.copyAs([[l + '\\same.txt', r + '\\same.txt']]) === true); await go(l); app.other.go(r); await settle();
    app.test('command', 'Synchronize folders'); app.test('press', 0); await until(() => /to copy/.test(state().status));
    ok('compare', /^3 to copy, 1 to replace/.test(state().status) && /replace  changed\.txt/.test(state().text) && !has(r + '\\new.txt'), [state().status, state().text]);
    app.test('press', 1); await until(() => /^Done|Stopped/.test(state().status));
    ok('synchronize', read(r + '\\changed.txt') === 'longer text' && read(r + '\\dir\\deep\\x.txt') === 'x' && has(r + '\\hollow') && has(r + '\\extra.txt'), state().status);
    app.test('fill', { mode: 'Mirror: also remove extras' }); app.test('press', 1); await until(() => !has(r + '\\extra.txt')); await until(() => /^Done/.test(state().status));
    ok('mirror removes extras only', !has(r + '\\extra.txt') && has(r + '\\same.txt') && has(l + '\\new.txt'), state().status);
    app.test('press', 0); await until(() => /^0 to copy/.test(state().status)); ok('then they match', /already match/.test(state().text), state().text);
    const shut = (how) => app.exec(['icacls', l + '\\dir'].concat(how));
    await shut(['/deny', '*S-1-1-0:(RD)']);
    app.test('press', 1); await until(() => /couldn't be read/.test(state().status)); ok('mirror stops at a folder it can\'t read', /^1 folder couldn't be read/.test(state().status) && has(r + '\\dir\\deep\\x.txt'), state().status);
    await shut(['/remove:d', '*S-1-1-0']);
    app.writeText(r + '\\back.txt', 'b'); app.test('fill', { mode: 'Both ways, newest wins' }); app.test('press', 1); ok('both ways', await until(() => read(l + '\\back.txt') === 'b'), state().status); await until(() => /^Done/.test(state().status));
    app.test('fill', { to: l + '\\dir' }); app.test('press', 1); await app.sleep(150); ok('refuses a folder inside itself', /inside the other/.test(state().status), state().status);
  });
  await step('batch rename', async () => {
    const d = put('ren', { 'IMG one.TXT': '1', 'IMG two.txt': '2', 'other.txt': '3' });
    await go(d, ['IMG one.TXT', 'IMG two.txt']); app.test('command', 'Batch rename'); app.test('fill', { find: 'img ', to: 'photo ', name: '{n:3} {name}', casing: 'Title Case', start: 5 });
    ok('preview', /005 Photo One\.TXT/.test(state().text) && has(d + '\\IMG one.TXT'), state().text);
    app.test('press', 0); await settle(); ok('batch rename', names().join() === '005 Photo One.TXT,006 Photo Two.txt,other.txt', names());
    ok('files stay selected', app.pane.selected.length === 2, app.pane.paths);
    app.test('fill', { find: '(', regex: true }); ok('unfinished pattern explained', /isn't finished/.test(state().status), state().status);
    ok('undo all at once', await undo(() => has(d + '\\IMG one.TXT') && has(d + '\\IMG two.txt')));
  });
  await step('pictures', async () => {
    const d = put('pics', {}); await app.copy([PIC], d); await go(d, ['pic.png']); app.test('command', 'Convert, resize or rotate'); app.test('fill', { type: 'jpg', width: 100, rotate: '90' }); app.test('press', 0);
    await until(() => /saved/.test(state().status)); const w = await app.property(d + '\\pic.jpg', 'System.Image.HorizontalSize'), h = await app.property(d + '\\pic.jpg', 'System.Image.VerticalSize');
    ok('convert, rotate, resize', /100/.test(w) && /160/.test(h), [w, h, state().status]);
  });
  await step('small tools', async () => {
    const d = put('small', { 'big.txt': new Array(300001).join('0123456789') }), h = await app.hash(d + '\\big.txt');
    await app.splitFile(d + '\\big.txt', 1048576, d); ok('split', has(d + '\\big.txt.003') && !has(d + '\\big.txt.004'));
    await app.joinFiles([1, 2, 3].map(i => d + '\\big.txt.00' + i), d + '\\joined.txt'); ok('join gives the same file', await app.hash(d + '\\joined.txt') === h);
    await go(d, ['joined.txt']); app.test('command', 'Attributes and dates'); app.test('fill', { readonly: 'On', modified: '2020-02-03 04:05' }); app.test('press', 0); await app.sleep(100);
    const f = app.list(d).filter(i => i.name === 'joined.txt')[0]; ok('dates', new Date(f.modified).getFullYear() === 2020, f); app.attributes(d + '\\joined.txt', { readonly: false });
    app.link(d + '\\big.txt', d + '\\s.lnk', 'shortcut'); app.link(d + '\\big.txt', d + '\\hard.txt', 'hard'); ok('shortcut and hard link', has(d + '\\s.lnk') && await app.hash(d + '\\hard.txt') === h);
    app.test('command', 'Folder listing'); app.test('fill', { full: true, format: 'Spreadsheet (CSV)' }); await until(() => /lines/.test(state().status)); ok('folder listing', /big\.txt",3000000,/.test(state().text), state().text);
    const odd = put('odd & [x]', { "it's \u5fc3 100%.txt": 'odd' }); await go(T, ['odd & [x]']); app.test('item', 'Compress to zip'); await until(() => has(odd + '.zip') && /Made/.test(state().toast), 15000);
    await go(T, ['odd & [x].zip']); app.test('item', 'Extract to a new folder'); ok('zip and extract, odd names', await until(() => read(odd + ' 2\\odd & [x]\\it\'s \u5fc3 100%.txt') === 'odd', 15000), names());
    await go(T, ['odd & [x]']); app.test('item', 'Compress to 7z'); await until(() => has(odd + '.7z') && /Made/.test(state().toast), 15000);
    await go(T, ['odd & [x].7z']); app.test('item', 'Extract to a new folder'); ok('7z and extract', await until(() => read(odd + ' 3\\odd & [x]\\it\'s \u5fc3 100%.txt') === 'odd', 15000), names());
    const reg = (...a) => app.exec([app.env('SystemRoot') + '\\System32\\reg.exe'].concat(a)), K = 'HKCU\\Software\\TandemTests\\7-Zip', O = K + '\\Compression\\Options\\7z';
    put('seven', { 'big.txt': new Array(300001).join('0123456789') });  // 7-Zip shrinks its memory for small files
    const made = async () => { await go(T, ['seven']); const was = names(); app.test('item', 'Compress to 7z'); await until(() => /^Made/.test(state().toast) && names().length > was.length, 15000); const f = names().filter(n => was.indexOf(n) < 0)[0]; const l = await app.run([app.env('ProgramFiles') + '\\7-Zip\\7z.exe', 'l', '-slt', '-spd', '--', T + '\\' + f], { show: 'hidden' }); await app.trash([T + '\\' + f]); await settle(); return (l.output.match(/^Method = \S+/gm) || []).map(x => x.slice(9)).pop(); };
    if (app.env('SEVENZIP_KEY') !== K) ok('the tests have 7-Zip settings of their own', false, app.env('SEVENZIP_KEY'));
    else {
      let m = await made(); ok('7z without saved settings', /^LZMA2/.test(m), m);
      for (const [n, t, v] of [['Level', 'DWORD', 7], ['Method', 'SZ', 'PPMd'], ['Dictionary', 'DWORD', 1 << 24], ['Order', 'DWORD', 9], ['BlockSize', 'DWORD', 27], ['NumThreads', 'DWORD', 2], ['MemUse64', 'SZ', '80%'], ['Options', 'SZ', 'tc=on']]) await reg('add', O, '/v', n, '/t', 'REG_' + t, '/d', String(v), '/f');
      m = await made(); ok('7z uses the settings last used in 7-Zip', m === 'PPMD:o9:mem24', m);
      await reg('add', O, '/v', 'Method', '/t', 'REG_SZ', '/d', 'Copy', '/f'); m = await made(); ok('settings that do not suit the method are left out', m === 'Copy', m);
      await reg('delete', 'HKCU\\Software\\TandemTests', '/f');
    }
    const tgz = T + '\\pack.tar.gz'; await app.run([app.env('SystemRoot') + '\\System32\\tar.exe', '-czf', tgz, '-C', T, 'odd & [x]'], { show: 'hidden' });
    await go(T, ['pack.tar.gz']); app.test('item', 'Extract to a new folder'); await until(() => /Extracted pack/.test(state().toast), 15000);
    const mv = put('mv', { 'one.txt': '1', 'two.txt': '2' }); await go(mv, ['one.txt', 'two.txt']); app.test('answer', 'Both'); app.test('command', 'Move into a new folder\u2026'); ok('move into a new folder', await until(() => has(mv + '\\Both\\one.txt') && has(mv + '\\Both\\two.txt') && !has(mv + '\\one.txt')), app.list(mv).map(i => i.name));
    ok('tar.gz unpacks in one go', has(T + '\\pack\\odd & [x]') && app.list(T + '\\pack').length === 1, has(T + '\\pack') && app.list(T + '\\pack').map(i => i.name));
  });
  await step('labels', async () => {
    const d = put('lab', { 'l.txt': 'l' }); await go(d, ['l.txt']); ok('label', app.test('item', 'Green') && state().marks.join() === 'l.txt', state().marks);
    app.rename(d + '\\l.txt', 'm.txt'); await until(() => state().marks.join() === 'm.txt'); ok('labels follow a rename', state().marks.join() === 'm.txt', state().marks);
  });
  await step('recycle bin', async () => {
    const d = put('bin', { 'gone.txt': 'back' }), inBin = () => app.pane.items.filter(i => i.name === 'gone.txt'); await go(d);
    await app.trash([d + '\\gone.txt']); await settle(); const t0 = Date.now(); app.pane.go('shell:RecycleBinFolder'); await until(() => !state().loading, 20000); lines.push('      Recycle Bin: ' + app.pane.items.length + ' items in ' + (Date.now() - t0) + ' ms');
    ok('the Recycle Bin opens in the pane', app.pane.tabs.length && inBin().length > 0 && /recycle\.bin/i.test(inBin()[0].path), [state().toast, inBin().length]);
    app.test('snap', OUT + '\\bin.png'); const newest = inBin().sort((a, b) => b.modified - a.modified)[0]; app.pane.select([newest.path]); app.act('rename'); app.act('cut'); ok('its files are not cut or renamed', /Restore it first/.test(state().toast), state().toast);
    app.act('bin-restore'); ok('restore', await until(() => read(d + '\\gone.txt') === 'back'), state().toast); await settle(); ok('and it leaves the bin', !app.pane.items.some(i => i.path === newest.path));
    app.act('bin'); await settle(); ok('back to the folder', app.pane.path === d && names().join() === 'gone.txt', [app.pane.path, names()]);
  });
  await step('places open here', async () => {
    const d = put('here', { 'f.txt': 'f' }); put('here\\in', {}); await go(d); const n = app.pane.tabs.length;
    app.open(d + '\\in'); await settle(); ok('app.open shows a folder in a tab', app.pane.tabs.length === n + 1 && app.pane.path === d + '\\in', app.pane.path);
    app.pane.go('shell:Fonts'); await settle(); ok('names such as shell:Fonts work', /\\fonts$/i.test(app.pane.path), app.pane.path);
    app.pane.go(d + '\\f.txt', { newTab: true }); await settle(); ok('a file opened in a tab shows its folder', app.pane.path === d && app.pane.paths.join() === d + '\\f.txt', [app.pane.path, app.pane.paths]);
  });
  await step('tabs', async () => {
    const a = put('tab-a', {}), b = put('tab-b', {}); put('tab-a\\in', {}); put('tab-b\\in', {});
    app.pane.tabs = [{ path: a, name: 'First', color: '#5890E0' }, { path: b, lock: true, current: true }, { path: T }]; app.other.tabs = [{ path: b }]; await settle();
    app.pane.go(a); await settle(); ok('a locked tab stays put', app.pane.tabs.length === 4 && app.pane.tabs[1].path === b, app.pane.tabs);
    app.test('snap', OUT + '\\tabs.png'); const w = app.test('where').tabs, mid = (r) => [(r[0] + r[2]) / 2 | 0, (r[1] + r[3]) / 2 | 0];
    app.test('mouse', ...mid(w[0][0]), w[0][3][2] - 5, mid(w[0][3])[1]); await settle(); ok('drag a tab along', app.pane.tabs[3].name === 'First', app.pane.tabs);
    app.test('snap', OUT + '\\tabs.png'); const x = app.test('where').tabs; app.test('mouse', ...mid(x[0][3]), x[1][0][2] - 5, mid(x[1][0])[1]); await settle();
    ok('drag a tab to the other pane', state().act === 1 && app.pane.tabs.length === 2 && app.other.tabs.length === 3 && app.pane.tabs[1].name === 'First', app.pane.tabs);
    app.act('dual'); app.act('dual'); app.pane.tabs = [{ path: a }]; app.other.tabs = [{ path: b }]; await settle(); app.test('command', 'Link the two panes (on or off)'); app.pane.go(a + '\\in'); await settle();
    ok('linked panes go in together', app.other.path === b + '\\in', app.other.path); app.act('up'); await settle(); ok('and out', app.other.path === b, app.other.path); app.test('command', 'Link the two panes (on or off)');
  });
  await step('views', async () => {
    await go(T.slice(0, -2) + '\\A'); app.pane.select(['pic.png']);
    app.pane.view = 'details'; const h = app.test('where').heads, at = (n) => h.filter(x => x[0] === n)[0]; app.test('mouse', at('Size')[1] + 20, 8, at('Modified')[1] + 5, 8, true); await app.sleep(50);
    ok('drag a column', state().shownCols.slice(0, 3).join() === 'Name,Size,Modified', state().shownCols);
    app.pane.view = 'list'; ok('list view', names().length > 5); app.test('command', 'Settings'); app.test('fill', { theme: 'Light', checkboxes: true }); ok('settings', app.settings.get('theme') === 'light' && app.settings.get('checkboxes') === true);
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\tools.txt', lines.join('\n')); app.test('quit');
})();
