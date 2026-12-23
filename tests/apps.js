// The apps from Tandem's side: buttons, right-click entries, a repeat, undo, an open window that takes the selection, and "Show in Tandem".
const D = app.env('TANDEM_OUT') + '\\apps', DATA = app.dataFolder + '\\apps', lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const until = async (f, ms) => { for (let i = 0; i < (ms || 15000) / 50; i++) { if (f()) return true; await app.sleep(50); } return false; };
const names = () => app.pane.items.map(i => i.name), state = () => app.test('state', 99), sel = () => app.pane.selected.map(i => i.name).sort().join();
const pick = async (...n) => { app.pane.select(n); await app.sleep(50); return app.test('menuitem'); };
const settings = (id, o) => app.writeText(DATA + '\\' + id + '\\settings.json', JSON.stringify(o));
(async () => {
  app.sleep(50000).then(() => { ok('finished in time', false, state()); done(); });
  const done = () => { lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(app.env('TANDEM_OUT') + '\\apps.txt', 'apps\n' + lines.join('\n') + '\n'); app.test('quit'); };
  await step('offers', async () => {
    await app.sleep(500); ok('loading leaves nothing to undo', state().undo === 0, state().undo);
    app.mkdir([D, D + '\\sub', DATA, DATA + '\\organize', DATA + '\\pictures']);
    ['song [x].mp4', 'one.png', 'note.txt', 'sub\\deep.txt'].forEach(n => app.writeText(D + '\\' + n, 'x'));
    app.pane.go(D); await until(() => names().includes('note.txt'));
    ok('every app has a button', ['FFmpeg', 'HandBrake', 'Pictures', 'Organize', 'Translate', 'yt-dlp', 'Pinterest'].every(b => app.buttons.includes(b)), app.buttons);
    let m = await pick('note.txt'); ok('a text file is not offered the media apps', m.includes('Organize\u2026') && !m.some(x => /^(HandBrake|FFmpeg|Convert or resize)/.test(x)), m);
    m = await pick('one.png'); ok('a picture is', m.includes('Convert or resize pictures\u2026') && m.includes('FFmpeg\u2026') && !m.some(x => /^HandBrake/.test(x)), m);
    m = await pick('song [x].mp4'); ok('and so is a video', m.includes('HandBrake\u2026') && !m.some(x => /^Convert or resize/.test(x)), m);
  });
  await step('repeat', async () => {
    settings('organize', { last_action: 'bracket-untag', last_mode: 'apply', bracket_tag_text: 'x' });
    app.test('menuitem', 'Organize: repeat the last job');
    ok('a repeat runs with Python', await until(() => app.exists(D + '\\song.mp4')), [names(), state().toast]);
    ok('and says how it went', await until(() => /1 done/.test(state().toast)), state().toast);
    ok('the renamed file is selected', await until(() => sel() === 'song.mp4'), sel());
    app.test('command', 'Undo the last renames by an app'); ok('the rename can be undone', await until(() => app.exists(D + '\\song [x].mp4') && !app.exists(D + '\\song.mp4')), [names(), state().toast]);
  });
  await step('results', async () => {
    const inbox = app.env('TEMP') + '\\tandem-app-results', post = async (o) => { const f = inbox + '\\' + Date.now(); app.writeText(f + '.part', JSON.stringify(o)); await app.exec(['cmd', '/d', '/c', 'move', f + '.part', f + '.json']); };  // as the apps do, never half-written
    await app.sleep(300); await pick('one.png'); app.writeText(D + '\\two.png', 'x');
    await post({ tool: 'pictures', title: 'Convert pictures', ok: true, summary: 'Converted 1 file', inputs: [D + '\\one.png'], files: [D + '\\two.png'], made: [D + '\\two.png'], renames: [] });
    ok('a new file is selected', await until(() => sel() === 'two.png'), sel());
    app.act('undo'); ok('and undo removes it', await until(() => !app.exists(D + '\\two.png')) && app.exists(D + '\\one.png'), names());
    await post({ show: D + '\\sub\\deep.txt' }); ok('an app can show a file', await until(() => app.pane.path === D + '\\sub' && sel() === 'deep.txt'), [app.pane.path, sel()]);
    await post({ show: D }); ok('or a folder', await until(() => app.pane.path === D), app.pane.path); await until(() => names().includes('one.png'));
    ok('nothing is left in the inbox', await until(() => !app.list(inbox).length), app.list(inbox).map(i => i.name));
  });
  await step('window', async () => {
    const shown = D + '\\shown.txt', window = app.exec(['python', '-B', app.env('TANDEM_APPS') + '\\..\\..\\tests\\appwindow.py', shown, '--data', DATA], { cwd: app.env('TANDEM_APPS'), env: { TANDEM_APP_PIPE_PREFIX: app.test('pipe'), QT_QPA_PLATFORM: 'offscreen' } });
    const up = await until(() => app.exists(shown), 20000);
    if (!up) { const r = await window; return /PySide6/.test(r.error) ? lines.push('skip  windows: no PySide6') : ok('a window opens', false, r); }
    await pick('one.png'); app.test('menuitem', 'Convert or resize pictures\u2026');
    ok('an open window takes the new selection', await until(() => app.readText(shown) === D + '\\one.png'), app.readText(shown));
    app.writeText(shown, 'quit');
  });
  done();
})();
