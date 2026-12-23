// Tests the search rules, first by themselves and then through the Find files panel.
const F = app.env('TANDEM_FIXTURE') + '\\Find', OUT = app.env('TANDEM_OUT');
const lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const same = (name, got, want) => ok(name, got === want, got);
const state = () => app.test('state', 99), names = () => app.pane.items.map(i => i.name).sort().join();
const until = async (f, ms) => { for (let i = 0; i < (ms || 8000) / 40; i++) { if (f()) return true; await app.sleep(40); } return false; };
const settle = async () => { await app.sleep(60); await until(() => !state().loading); await app.sleep(60); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const f = async (where, o) => (await app.find(Object.assign({ dirs: F, where }, o))).map(x => x.name).sort().join();
const says = async (where) => { try { await app.find({ dirs: F, where }); return ''; } catch (e) { return e.message; } };
const press = (n) => app.test('press', n || 0), fill = async (v) => { app.test('fill', v); await app.sleep(80); };
const menu = (n) => { app.test('pick', n); press(2); app.test('pick', 0); }, flip = () => menu(3), clear = () => menu(4);
const find = async () => { press(); await until(() => /^\d+ found(?!, looking)/.test(state().status) || !/found|Searching/.test(state().status)); await settle(); return names(); };
const byText = async (text, o) => { clear(); flip(); await fill(Object.assign({ text }, o)); return find(); };
(async () => {
  app.pane.go(F); app.other.go(F); await settle();
  const C = (value, o) => Object.assign({ what: 'contents', value }, o), all = (...rules) => ({ match: 'all', rules }), any = (...rules) => ({ match: 'any', rules }), none = (...rules) => ({ match: 'none', rules });
  await step('contents', async () => {
    same('sentence over two lines, in PDF, Word and text', await f(C('compare our algorithm')), 'letter.docx,notes.txt,paper.pdf,utf16.txt');
    same('whole sentence from a PDF', await f(C('compare our algorithm with the existing state of the art algorithm')), 'paper.pdf');
    same('& in Word files', await f(C('algorithm & others')), 'letter.docx');
    same('unreadable files never pass, even turned around', await f(C('zzz', { not: true })), 'big.bin,last.txt,letter.docx,notes.txt,paper.pdf,song.mp3,utf16.txt');
    let news; await app.find({ dirs: F, where: C('x'), progress: (x) => { news = x; } }); await app.sleep(50); ok('and are counted', news && news.unread === 1, news);
    same('part of a word', await f(all(C('cat'), { what: 'name', value: '.txt' })), 'last.txt,notes.txt'); same('whole words', await f(C('concat', { wholeWords: true })), '');
    same('match case', await f(C('COMPARE', { matchCase: true })), ''); same('accents ignored', await f(C('cafe')), 'notes.txt'); same('accents matched', await f(C('cafe', { matchAccents: true })), '');
    same('any of the words', await f(C('second -zzz +compare "state of the"', { is: 'any' })), 'letter.docx,paper.pdf'); same('all the words', await f(C('algorithm existing', { is: 'all' })), 'paper.pdf');
    same('regular expression', await f(C('comp\\w+\\s+our\\s+alg', { is: 'regex' })), 'letter.docx,notes.txt,paper.pdf,utf16.txt'); same('wildcards', await f(C('exist*art', { is: 'like' })), 'paper.pdf');
  });
  await step('other rules', async () => {
    same('groups', await f(any(all({ what: 'ext', is: 'equals', value: 'TXT' }, { what: 'name', value: 'notes' }), { what: 'size', min: 1e6 })), 'big.bin,notes.txt');
    same('none of', await f(all({ what: 'is', value: 'file' }, none({ what: 'ext', is: 'like', value: 'txt;docx' }))), 'big.bin,paper.pdf,song.mp3');
    same('empty folder', await f({ what: 'items', max: 0 }), 'hollow'); same('folder size', await f({ what: 'folderSize', min: 3e6 }), 'sub');
    same('folder holding something', await f({ match: 'all', inside: true, rules: [{ what: 'name', value: 'song' }] }), 'sub'); same('size says nothing about folders', await f({ what: 'size', max: 10, not: true }), 'big.bin,broken.docx,letter.docx,notes.txt,paper.pdf,song.mp3,utf16.txt');
    same('leave out', await f({ what: 'is', value: 'file' }, { skip: 'sub\\deep;*.docx;*.pdf' }), 'big.bin,notes.txt,song.mp3,utf16.txt'); same('leave out what is inside', await f({ what: 'name', is: 'like', value: '*' }, { skip: 'sub\\*;*.docx;' + F + '\\notes.txt' }), 'hollow,paper.pdf,sub,utf16.txt');
    same('from a list', await f({ what: 'is', value: 'file' }, { from: [F + '\\notes.txt', F + '\\sub\\big.bin', F + '\\sub\\deep\\last.txt', F + '\\gone.txt', 'C:\\Windows\\notepad.exe'], skip: 'deep' }), 'big.bin,notes.txt'); same('one folder inside another', await f({ what: 'name', value: 'last' }, { dirs: [F, F + '\\sub'] }), 'last.txt');
    await app.setMeta([{ path: F + '\\sub\\song.mp3', artist: 'Someone', tags: ['live set', 'x'], rating: 4 }]);
    same('tag', await f({ what: 'System.Keywords', is: 'equals', value: 'live set' }), 'song.mp3'); same('any of several details', await f({ what: ['System.Title', 'System.Music.Artist'], value: 'some' }), 'song.mp3'); same('rating', await f({ what: 'System.Rating', min: 3, max: 4 }), 'song.mp3');
    app.mark(F + '\\notes.txt', { color: '#E57373', icon: '\uE73E' }); same('label', await f({ what: 'label', value: '#e57373' }), 'notes.txt'); app.mark(F + '\\notes.txt', null);
    ok('mistakes are explained', /isn't a finished regular/.test(await says({ what: 'name', is: 'regex', value: '(' })) && /can't look at/.test(await says({ what: 'nam', value: '' })), await says({ what: 'nam', value: '' }));
    ok('a slow expression gives up', await f({ what: 'contents', is: 'regex', value: '(q+)+z' }).then(() => true));
  });
  await step('many folders at once', async () => {
    const M = app.env('TANDEM_OUT') + '\\many', want = [], dirs = [];
    for (let i = 10; i < 40; i++) for (const d of ['d' + i, 'd' + i + '\\in', 'd' + i + '\\in\\deep']) dirs.push(d);
    app.mkdir(dirs.map(d => M + '\\' + d)); for (const d of dirs) app.writeText(M + '\\' + d + '\\z' + d.length + '.txt', d);
    for (let i = 10; i < 40; i++) want.push('d' + i, 'in', 'deep', 'z11.txt', 'z6.txt', 'z3.txt');
    const all = await app.find({ dirs: M, kind: 'both' }), again = await app.find({ dirs: M, kind: 'both' }), rel = (r) => r.map(x => x.rel).join();
    ok('every item once, in the same order each time', all.length === 180 && new Set(all.map(x => x.path)).size === 180 && rel(all) === rel(again), all.length);
    same('two folders to look in keep their order', rel(await app.find({ dirs: [M + '\\d20', M + '\\d11'], names: 'z3*' })), 'z3.txt,z3.txt'); same('text in any of them', (await app.find({ dirs: M, contains: 'd25\\IN\\deep' })).map(x => x.rel).join(), 'd25\\in\\deep\\z11.txt');
    app.pane.go(M); await settle(); app.pane.view = 'flat-grouped'; await settle(); same('flat view keeps browsing order', app.pane.items.map(i => i.name).join(), want.join()); app.pane.view = 'flat-off'; app.pane.go(F); await settle();
  });
  await step('the panel', async () => {
    app.test('command', 'Find files'); await fill({ skip: 'x' }); await fill({ skip: '' }); await fill({ '1.v': '', '2.v': 'compare our algorithm' }); same('panel: contents', await find(), 'letter.docx,notes.txt,paper.pdf,utf16.txt');
    app.pane.go(F); await settle(); await fill({ '0.rule': true }); await fill({ '3.f': 'Size' }); await fill({ '3.op': 'less than' }); await fill({ '3.v': '70', '3.u': 'bytes' }); same('panel: another rule', await find(), 'notes.txt,utf16.txt');
    await fill({ '3.on': false }); same('panel: rule turned off', await find(), 'letter.docx,notes.txt,paper.pdf,utf16.txt'); await fill({ '0.group': true }); await fill({ '4.g': 'None of these' }); await fill({ '5.v': 'utf' }); same('panel: group', await find(), 'letter.docx,notes.txt,paper.pdf');
    await fill({ '4.del': true }); await fill({ '2.v': 'cat' }); menu(0); await until(() => /^1 found/.test(state().status)); await settle(); same('panel: only in this list', names(), 'notes.txt');
    app.pane.go(F); await settle(); flip(); await app.sleep(50); const shown = app.test('panelvalue', 'text'); same('rules as text', shown, 'All of these:\n  Name contains \n  Contents contains cat\n  # Size less than 70 bytes'); flip();
  });
  await step('text', async () => {
    const T = async (t, want) => same(t.replace(/\n/g, ' / '), await byText(t), want); app.pane.go(F); await settle();
    await T('Kind is Document\nChanged older than 1 years', 'utf16.txt'); await T('Kind is File\nChanged in the last 3 days', 'big.bin,broken.docx,last.txt,paper.pdf'); await T('Kind is Folder', 'deep,hollow,sub');
    await T('Any of these:\n  Name matches *.mp3;*.bin\n  All of these:\n    Extension is txt\n    Contents has all the words concatenate', 'big.bin,notes.txt,song.mp3'); await T('Name contains *.mp3;*.bin', 'big.bin,song.mp3'); await T('Size is 3 MB', 'big.bin'); await T('Size between 2MB and 4 MB', 'big.bin');
    const y = new Date(); y.setDate(y.getDate() - 10); const day = y.getFullYear() + '-' + ('0' + (y.getMonth() + 1)).slice(-2) + '-' + ('0' + y.getDate()).slice(-2);
    await T('Changed on ' + day, 'notes.txt'); await T('Changed before ' + day + '\nKind is File', 'song.mp3,utf16.txt'); await T('Changed on today\nKind is File', 'broken.docx,paper.pdf'); await T('Tags is live set', 'song.mp3'); await T('Artist contains SOME (match case)', ''); await T('Contents contains cat (whole words)', 'last.txt,notes.txt');
    await T('A folder holding something with all of these:\n  Kind is Music', 'sub');
    await byText('Changed after 2026-13-01'); ok('bad date', /isn't a date/.test(state().status), state().status); await byText('Size more than ten MB'); ok('bad number', /isn't a number/.test(state().status), state().status); await byText('Colour is red'); ok('bad line', /^Line 1/.test(state().status), state().status);
    const long = 'Any of these:\n  Name contains a b (match case, whole words, match accents)\n  # None of these:\n    Rating at least 4 stars\n    Date taken between 2024 and 2025-06\n  Length less than 1.5 minutes\n  Artist is blank'; clear(); flip(); await fill({ text: long }); flip(); await app.sleep(60); flip(); await app.sleep(60); same('text and rows agree', app.test('panelvalue', 'text'), long);
    app.pane.go(F); await settle(); const tabs = app.pane.tabs.length; await byText('Name contains notes', { where: 'New tab' }); ok('new tab', app.pane.tabs.length === tabs + 1 && names() === 'notes.txt', [app.pane.tabs.length, names()]); app.pane.go(F); await settle();
    await byText('Name contains utf', { where: 'This tab', keep: true }); same('added to the last results', names(), 'notes.txt,utf16.txt');
  });
  ok('no addon errors', !app.exists(app.dataFolder + '\\addon-log.txt'), app.exists(app.dataFolder + '\\addon-log.txt') && app.readText(app.dataFolder + '\\addon-log.txt').slice(0, 1500));
  app.writeText(OUT + '\\find.txt', lines.concat(bad ? 'find: ' + bad + ' FAILED' : 'find: all ' + lines.length + ' passed').join('\n')); app.test('quit');
})();
