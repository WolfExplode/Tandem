const R = app.env('TANDEM_FIXTURE'), A = R + '\\A', B = R + '\\B', OUT = app.env('TANDEM_OUT');
const lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const state = (c) => app.test('state', c || 99);
const settle = async (ms) => { for (let i = 0; i < 200; i++) { await app.sleep(50); if (!state().loading) break; } await app.sleep(ms || 60); };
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
    app.pane.select(['pic.png']); app.test('key', 32); app.test('key', 32); await app.sleep(700);
    ok('picture facts', /320/.test(state().facts), state().facts);
    app.pane.select(['sub']); app.test('key', 32); app.test('key', 32); await app.sleep(700);
    ok('folder facts', /2 files, 1 folder/.test(state().facts), state().facts);
    app.test('snap', OUT + '\\details.png'); await app.sleep(900);
    app.test('snap', OUT + '\\details.png');
    ok('disk space', state().disk > 1e9, state().disk);
    ok('folder size addon', state().cells.some(c => /^sub=9\.7/.test(c)), state().cells);
  });
  await step('views', async () => {
    app.pane.view = 'flat'; await settle(); ok('flat, mixed', app.pane.items.length === 15, names());
    app.pane.view = 'flat-files'; await settle(); ok('flat, files only', app.pane.items.length === 12 && !app.pane.items.some(i => i.isDir), names());
    app.pane.view = 'flat-grouped'; await settle(); ok('flat, grouped', state().heads.some(h => h === 'sub\\deep=1'), state().heads);
    app.test('snap', OUT + '\\flat.png');
    app.pane.view = 'flat-off'; await settle();
    app.pane.filter = 'FILE1'; ok('filter', names().length === 2, names()); app.pane.filter = '';
    app.test('key', 114); ok('one pane', state().dual === false); app.test('key', 114); ok('two panes', state().dual === true);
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
  await step('everything', async () => { const f = await app.everything('"C:\\Windows\\" notepad.exe', { max: 20 }); ok('Everything search', f.some(x => /notepad\.exe$/i.test(x)), f); });
  await step('scale', async () => {
    const t = Date.now(); app.pane.go(R + '\\Big'); for (let i = 0; i < 400 && state().loading; i++) await app.sleep(10);
    const ms = Date.now() - t; ok('20,000 files', app.pane.items.length === 20000, app.pane.items.length); lines.push('      20,000 files shown in ' + ms + ' ms');
  });
  await step('pictures', async () => {
    app.pane.go(A); await settle(); app.pane.view = 'group:Modified'; app.pane.view = 'thumbs'; app.other.go(A); await settle(1500);
    app.act('detail'); app.pane.select(['pic.png']); app.test('key', 32); app.test('key', 32); app.test('snap', OUT + '\\thumbs.png'); await app.sleep(1500); app.test('snap', OUT + '\\thumbs.png');
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\result.txt', lines.join('\n')); app.test('quit');
})();
