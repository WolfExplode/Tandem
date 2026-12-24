const R = app.env('TANDEM_FIXTURE'), A = R + '\\A', B = R + '\\B', OUT = app.env('TANDEM_OUT');
const lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const state = (c) => app.test('state', c || 99);
const settle = async (ms) => { for (let i = 0; i < 200; i++) { await app.sleep(50); if (!state().loading) break; } await app.sleep(ms || 60); };
const until = async (f, ms) => { for (let i = 0; i < (ms || 8000) / 50; i++) { if (f()) return true; await app.sleep(50); } return false; };  // for answers that take longer while the other tests keep the PC busy
const names = () => app.pane.items.map(i => i.name);
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
(async () => {
  await settle(300);
  await step('browse', async () => {
    app.pane.go(A); await settle();
    ok('folders first, natural order', names().slice(0, 5).join() === 'empty,sub,file1.txt,file2.txt,file10.txt', names());
    app.pane.view = 'sort:-Size'; await settle();
    ok('sort by size, largest first', app.pane.items.filter(i => !i.isDir)[0].name === 'file1.txt', names());
    app.pane.view = 'sort:Name'; await settle();
    app.pane.go(R + '\\nope'); ok('missing folder is reported', /Can't find/.test(state().toast), state());
  });
  await step('metadata', async () => {
    app.pane.view = 'sort:-Length'; await settle(500);
    ok('sort by a metadata column', names().filter(n => /wav/.test(n))[0] === 'long.wav' && app.pane.items.filter(i => !i.isDir)[0].name === 'long.wav', names());
    app.pane.view = 'group:Type'; await settle();
    ok('group by type', state().heads.length >= 4 && /=2$/.test(state().heads[0]), state().heads);
    app.pane.view = 'group:Modified'; await settle();
    ok('group by date', /^Today=/.test(state().heads[0]) && state().heads.length >= 3, state().heads);
    app.pane.view = 'group:Size'; await settle();
    ok('group by size', /Folders=2/.test(state().heads[0]), state().heads);
    app.pane.view = 'group:none'; app.pane.view = 'sort:Name'; await settle();
  });
  await step('info', async () => {
    app.pane.select(['pic.png']); app.test('key', 32); app.test('key', 32); await until(() => /320/.test(state().facts));
    ok('picture facts', /320/.test(state().facts), state().facts);
    app.pane.select(['sub']); app.test('key', 32); app.test('key', 32); await until(() => /2 files, 1 folder/.test(state().facts));
    ok('folder facts', /2 files, 1 folder/.test(state().facts), state().facts);
    app.pane.select(['sub', 'empty']); app.test('key', 32); app.test('key', 32); await until(() => /^9\.\d+ KB in total   3 files, 1 folder inside$/.test(state().facts));
    ok('several folders are added up', /^9\.\d+ KB in total   3 files, 1 folder inside$/.test(state().facts), state().facts);
    app.pane.select(['sub', 'empty', 'file1.txt']); app.test('key', 32); app.test('key', 32); await until(() => /in total   3 files, 1 folder inside$/.test(state().facts));
    ok('selected files count in the size', /in total   3 files, 1 folder inside$/.test(state().facts) && !/^9\.\d+ KB/.test(state().facts), state().facts);
    app.test('snap', OUT + '\\several.png');
    app.pane.select(['sub']); app.test('key', 32); app.test('key', 32); await app.sleep(700);
    app.test('snap', OUT + '\\details.png'); await app.sleep(900);
    app.test('snap', OUT + '\\details.png');
    ok('disk space', state().disk > 1e9, state().disk);
    await until(() => state().cells.some(c => /^sub=9\.7/.test(c)));
    ok('folder size addon', state().cells.some(c => /^sub=9\.7/.test(c)), state().cells);
  });
  await step('views', async () => {
    app.pane.view = 'flat'; await settle(); ok('flat, mixed', app.pane.items.length === 15, names());
    app.pane.view = 'flat-files'; await settle(); ok('flat, files only', app.pane.items.length === 12 && !app.pane.items.some(i => i.isDir), names());
    app.pane.view = 'flat-grouped'; await settle(); ok('flat, each folder followed by its contents', names().slice(0, 7).join() === 'empty,.keep,sub,deep,bottom.txt,inner.txt,file1.txt' && !state().heads.length, names());
    app.pane.select(['sub', 'deep', 'bottom.txt', 'inner.txt']); await until(() => /^9\.\d+ KB in total   2 files, 1 folder inside$/.test(state().facts));
    ok('nothing is counted twice in flat view', /^9\.\d+ KB in total   2 files, 1 folder inside$/.test(state().facts), state().facts);
    app.test('snap', OUT + '\\flat.png');
    app.pane.view = 'flat-off'; await settle();
    app.pane.filter = 'FILE1'; ok('filter', names().length === 2, names()); app.pane.filter = '';
    app.act('dual'); ok('one pane', state().dual === false); app.act('dual'); ok('two panes', state().dual === true);
    app.act('newtab'); await settle(); ok('new tab', state().tabs === 2); app.act('closetab'); await settle(); ok('close tab', state().tabs === 1);
    app.pane.go(A + '\\sub'); await settle(); app.act('back'); await settle(); ok('back', app.pane.path === A, app.pane.path);
    app.act('up'); await settle(); ok('up selects where you were', app.pane.path === R && app.pane.selected.map(i => i.name).join() === 'A', app.pane.selected);
    app.pane.go(A); await settle();
  });
  await step('file actions', async () => {
    const odd = app.pane.items.filter(i => /odd/.test(i.name))[0];
    ok('copy', await app.copy([odd.path, A + '\\sub'], B) === true && app.exists(B + '\\' + odd.name) && app.exists(B + '\\sub\\deep\\bottom.txt'));
    app.rename(B + '\\' + odd.name, 'plain.txt'); ok('rename', app.exists(B + '\\plain.txt'));
    let msg = ''; try { app.rename(B + '\\plain.txt', 'sub'); } catch (e) { msg = e.message; } ok('rename never overwrites', /already exists/.test(msg), msg);
    msg = ''; try { app.rename(B + '\\plain.txt', 'a/b?.txt'); } catch (e) { msg = e.message; } ok('bad names refused', /can't contain/.test(msg), msg);
    app.mkdir(B + '\\made\\deep'); await app.move([B + '\\plain.txt'], B + '\\made\\deep'); ok('move', app.exists(B + '\\made\\deep\\plain.txt') && !app.exists(B + '\\plain.txt'));
    app.pane.go(B); await settle(); app.writeText(B + '\\late.txt', 'hi'); await app.sleep(900); ok('notices new files', names().indexOf('late.txt') >= 0, names());
  });
  await step('programs', async () => {
    const odd = app.list(A).filter(i => /odd/.test(i.name))[0];
    const py = 'import sys;print(sys.argv[1]);print(open(sys.argv[2],encoding="utf-8").read().strip()==sys.argv[1]);sys.exit(3)';
    const r = await app.run(['python', '-c', py, odd.path, app.listFile([odd.path])], { title: 'args' });
    ok('odd names survive', r.output.indexOf(odd.path) === 0 && /True/.test(r.output), r); ok('exit code', r.code === 3, r.code);
    let m = ''; try { await app.run(['no-such-program-x']); } catch (e) { m = e.message; } ok('missing program explained', /Couldn't start/.test(m), m);
    app.writeText(B + '\\t.cmd', '@echo got %1\r\n'); m = ''; try { await app.run([B + '\\t.cmd', '%PATH%']); } catch (e) { m = e.message; } ok('unsafe batch argument refused', /safely/.test(m), m);
    const p = await app.run(['python', '-c', 'import sys,time\nfor i in range(3): sys.stdout.write("\\rstep %d"%i); sys.stdout.flush(); time.sleep(.05)\nprint()'], { title: 'progress' });
    ok('progress lines rewrite', /^step 2\r?\n?$/.test(p.output), p.output);
  });
  await step('everything', async () => { let f; for (let i = 0; !f; i++) try { f = await app.everything('"C:\\Windows\\" notepad.exe', { max: 20 }); } catch (e) { if (i > 4 || !/busy/.test(e)) throw e; await app.sleep(500); }  // the other tests keep it busy too
    ok('Everything search', f.some(x => /notepad\.exe$/i.test(x)), f); });
  await step('search box', async () => {
    const d = R + '\\Looking', put = (n) => app.writeText(d + '\\' + n, 'x'); try { app.mkdir(d); app.mkdir(d + '\\Deep cat'); } catch (e) {}
    ['Cat photo.txt', 'concat.txt', 'caf\u00e9 cat.txt', 'dog.txt', 'Deep cat\\bird.txt'].forEach(put);
    const E = { folder: 0, all: 1, windows: 2, tandem: 3, matchCase: 5, wholeWords: 6, regex: 7, accents: 8, path: 9 }, flip = (k) => app.test('search', '', E[k]);
    const look = async (text) => { app.pane.go(d); await settle(); app.test('search', text); for (let i = 0; i < 100 && !/ found|finished|answer|running/.test(state().toast); i++) await app.sleep(50); await settle(); const r = state().title.indexOf('Search') < 0 ? state().toast : names().sort().join(); app.toast('-'); return r; };
    const is = async (name, text, want) => { const got = await look(text); ok('search: ' + name, got === want, got); };
    const both = async (e) => {
      await is(e + ' any case', 'CAT', ['Cat photo.txt', 'Deep cat', 'caf\u00e9 cat.txt', 'concat.txt'].sort().join());
      await is(e + ' several words', 'photo cat', 'Cat photo.txt');
      await is(e + ' ignores accents', 'cafe', 'caf\u00e9 cat.txt');
      flip('accents'); await is(e + ' minds accents', 'cafe', ''); flip('accents');
      flip('matchCase'); await is(e + ' match case', 'Cat', 'Cat photo.txt'); flip('matchCase');
      flip('wholeWords'); await is(e + ' whole words', 'cat', ['Cat photo.txt', 'Deep cat', 'caf\u00e9 cat.txt'].sort().join()); flip('wholeWords');
      flip('regex'); await is(e + ' regular expression', '^(dog|con).*txt$', 'concat.txt,dog.txt'); flip('regex');
      flip('path'); await is(e + ' whole path', '"deep cat\\bird"', 'bird.txt'); flip('path');
    };
    ok('search hint follows the choice', flip('tandem') === 'Files in {folder}'); await both('Tandem');
    flip('regex'); await is('unfinished expression explained', '(', "That regular expression isn't finished"); flip('regex');
    for (let i = 0, n = 0; i < 60 && n < 6; i++) { await app.sleep(250); try { n = (await app.everything('"' + d + '\\"', { matchPath: true })).length; } catch (e) { if (!/busy/.test(e)) throw e; } }  // Everything hears of new files a little later
    flip('folder'); await both('Everything');
    flip('all'); app.pane.go(d); await settle(); app.test('search', 'notepad.exe'); await app.sleep(800); ok('search: all drives', app.pane.items.some(i => /\\Windows\\/i.test(i.path)), names().slice(0, 5));
    flip('windows'); const w = await look("it's 100% cat"); ok('search: Windows Search answers', !/answer|running/.test(w), w);
    flip('folder');
  });
  await step('scale', async () => {
    const t = Date.now(); app.pane.go(R + '\\Big'); for (let i = 0; i < 400 && state().loading; i++) await app.sleep(10);
    const ms = Date.now() - t; ok('20,000 files', app.pane.items.length === 20000, app.pane.items.length); lines.push('      20,000 files shown in ' + ms + ' ms');
  });
  await step('pictures', async () => {
    app.pane.go(A); await settle(); app.pane.view = 'group:Modified'; app.pane.view = 'thumbs'; app.other.go(A); await settle(1500);
    app.act('detail'); app.pane.select(['pic.png']); app.test('key', 32); app.test('key', 32); app.test('snap', OUT + '\\thumbs.png'); await app.sleep(1500); app.test('snap', OUT + '\\thumbs.png');
  });
  await step('zoom', async () => {
    app.other.view = 'thumbs'; await settle(900);
    const zoom = (...a) => app.test('zoom', ...a), before = zoom();
    zoom(0, 1); zoom(0, 1); let z = zoom(1, -1);
    ok('each pane has its own zoom', before.here === 134 && z.here === 147 && z.other === 127, z);
    await app.sleep(400); z = zoom(); ok('the zoom pop-up shows', z.hud === 1 && z.otherHud === 1, z);
    app.test('snap', OUT + '\\zoom.png');
    await app.sleep(1600); z = zoom(); ok('and goes away', z.hud === 0 && z.otherHud === 0, z);
    for (let i = 0; i < 40; i++) zoom(0, 1);
    ok('zoom stops at the largest size', zoom().here === 268, zoom());
    zoom(0, -1); ok('and comes back down in steps of 5%', zoom().here === 261, zoom()); zoom(0, 1);
    await app.sleep(400); app.settings.set('theme', 'light'); app.test('snap', OUT + '\\zoom-light.png'); app.settings.set('theme', 'dark');
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\result.txt', lines.join('\n')); app.test('quit');
})();
