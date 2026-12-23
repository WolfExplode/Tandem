// Edits details through the real pane, copies the results to "Edited" for checkmeta.py, then undoes everything.
const M = app.env('TANDEM_FIXTURE') + '\\Media', E = app.env('TANDEM_FIXTURE') + '\\Edited', OUT = app.env('TANDEM_OUT');
const lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const state = () => app.test('state', 99), info = (...a) => app.test('info', ...a);
const until = async (f, ms) => { for (let i = 0; i < (ms || 9000) / 40; i++) { if (f()) return true; await app.sleep(40); } return false; };
const saved = () => until(() => info().loaded);
const pick = async (...n) => { await until(() => n.every(x => app.pane.items.some(i => i.name === x))); app.pane.select(n); await until(() => { const i = info(); return i.loaded && i.names.slice().sort().join() === n.slice().sort().join(); }); return info(); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
let asked = 0, installed = true;
app.section({ title: 'Test section', search: true, when: (s) => installed && s.length === 1, rows: async ([f]) => { asked++; await app.sleep(f.name === 'one.mp3' ? 700 : 30); if (f.name === 'bare.mp3') throw new Error('Could not read it'); return ['Group', ['Name', f.name], { label: 'Size', value: f.size }]; } });
(async () => {
  app.pane.go(M); if (!app.test('state').detail) app.act('detail'); await app.sleep(500); await until(() => !state().loading);
  await step('mp3', async () => {
    let i = await pick('one.mp3');
    ok('reads an MP3', i.values.title === 'Old title' && i.values.artist === '\u5fc3 Artist' && i.values.genre === 'Rock' && i.values.track === '3/12' && i.values.rating === '3', i.values);
    const before = app.pane.selected[0].modified;
    info('type', 'title', 'New \u2603 title'); info('type', 'album', 'An album'); info('type', 'year', '1999'); info('type', 'comment', 'Nice; one'); info('tag', 'live'); info('tag', 'caf\u00e9'); info('cover', M + '\\cover.png'); app.act('rate5'); await saved(); await app.sleep(400);
    i = info(); ok('saves each field', i.values.title === 'New \u2603 title' && i.values.album === 'An album' && i.values.year === '1999' && i.values.comment === 'Nice; one' && i.values.tags === 'live; caf\u00e9' && i.values.rating === '5' && i.cover, i);
    ok('modified time moves by seconds only', Math.abs(app.pane.selected[0].modified - before) < 20000 && app.pane.selected[0].modified > before, app.pane.selected[0].modified - before);
    ok('columns see tags and stars', (await app.property(M + '\\one.mp3', 'System.Keywords')) === 'live; caf\u00e9' && (await app.property(M + '\\one.mp3', 'System.Rating')) === '5 stars');
    ok('Windows reads the result', (await app.property(M + '\\one.mp3', 'System.Title')) === 'New \u2603 title' && (await app.property(M + '\\one.mp3', 'System.Music.AlbumTitle')) === 'An album');
    ok('a wrong number is refused', (info('type', 'year', 'soon'), /isn't a number/.test(state().toast) && info().values.year === '1999'), state().toast);
    i = await pick('two.mp3'); ok('reads v2.4', i.values.artist === 'A; B' && i.values.year === '2019', i.values); info('type', 'artist', 'C; D'); await saved();
    i = await pick('bare.mp3'); ok('no tag yet', !i.values.title, i.values); info('type', 'title', 'Fresh'); await saved();
    i = await pick('old22.mp3'); ok('reads v2.2', i.values.title === 'Ancient' && i.values.artist === '\u5fc3' && i.cover, i); info('type', 'album', 'Kept'); await saved();
    i = await pick('broken.mp3'); ok('a damaged tag is left alone', /damaged|cut short/.test(i.problem) && !i.order.includes('title'), i);
  });
  await step('flac', async () => { let i = await pick('song.flac'); ok('reads FLAC', i.values.title === 'Flac one' && i.values.artist === 'X; Y', i.values); info('type', 'title', 'Flac \u2603'); info('type', 'genre', 'Jazz; Soul'); info('cover', M + '\\cover.png'); app.act('rate4'); await saved(); i = info(); ok('saves FLAC', i.values.title === 'Flac \u2603' && i.values.rating === '4' && i.cover, i); });
  await step('others', async () => {
    await app.convertImage(M + '\\cover.png', M + '\\photo.jpg'); app.pane.refresh(); await app.sleep(400);
    let i = await pick('photo.jpg'); info('type', 'title', 'Sea'); info('tag', 'beach'); info('type', 'taken', '2021-03-04 05:06:07'); info('type', 'authors', 'Me; You'); await saved(); await app.sleep(300); i = info(); ok('saves a JPEG', i.values.title === 'Sea' && i.values.tags === 'beach' && i.values.taken === '2021-03-04 05:06:07' && i.values.authors === 'Me; You', i.values);
    info('type', 'taken', '-1y +2h'); await saved(); ok('shifts a date', info().values.taken === '2020-03-04 07:06:07', info().values.taken);
    i = await pick('notes.txt'); info('tag', 'todo'); info('type', 'comment', 'read me'); app.act('rate2'); await saved(); ok('tags a text file', (await app.property(M + '\\notes.txt', 'System.Keywords')) === 'todo' && app.readText(M + '\\notes.txt') === 'plain', info().values);
    i = await pick('IMG_20210304_050607.png'); info('type', '#modified', 'name'); await saved(); await app.sleep(600); ok('date from the name', new Date(app.pane.selected[0].modified).getFullYear() === 2021 && new Date(app.pane.selected[0].modified).getMinutes() === 6, new Date(app.pane.selected[0].modified).toString());
    if (app.exists(M + '\\place.jpg')) { i = await pick('place.jpg'); const had = i.place; info('place'); await saved(); await app.sleep(300); ok('removes a location', had && !info().place && info().values.camera === 'Camera X', info()); app.act('undo'); await app.sleep(100); await until(() => info().loaded && info().place); ok('and puts it back', info().place, [info(), state().toast]); info('place'); await saved(); }
    if (app.exists(M + '\\clip.mp4')) { i = await pick('clip.mp4'); info('type', 'title', 'Movie'); info('tag', 'fun'); info('cover', M + '\\cover.png'); info('type', 'director', 'Someone'); await saved(); i = info(); ok('saves an MP4', i.values.title === 'Movie' && i.values.tags === 'fun' && i.values.director === 'Someone' && i.cover, i); }
  });
  await step('several', async () => {
    let i = await pick('one.mp3', 'two.mp3', 'song.flac'); ok('differing values show as such', i.values.title === '*' && i.values.album === '*' && i.files === 3, i.values);
    info('type', 'title', '', false); ok('leaving "Multiple values" alone changes nothing', info().values.title === '*');
    info('type', 'album', 'Together'); info('tag', 'set'); info('number'); await saved(); i = info(); ok('edits several at once', i.values.album === 'Together' && i.values.track === '*', i.values);
    i = await pick('two.mp3'); ok('numbered in list order', i.values.track === '3' && i.values.tags === 'set', i.values);
    await app.run(['robocopy', M, E], { show: 'silent' });
    await pick('one.mp3'); info('copy'); await pick('bare.mp3'); info('paste'); await saved(); ok('paste details', info().values.album === 'Together' && info().values.artist === '\u5fc3 Artist' && info().cover, info());
  });
  await step('keys and addons', async () => {
    await pick('two.mp3'); info('type', 'title', 'Typing', true); info('key', 9); ok('Tab goes to the next field', info().typing === 'artist' && info().values.title === 'Typing', info()); info('key', 27); await saved();
    const m = await app.meta(M + '\\two.mp3'); ok('addons read details', m.title === 'Typing' && m.tags.join() === 'set' && m.editable.includes('cover'), m);
    const p = await app.setMeta([{ path: M + '\\two.mp3', title: 'By addon', tags: ['a', 'b'], rating: 1 }, { path: M + '\\broken.mp3', title: 'x' }], 'Addon edit'); const n = await app.meta(M + '\\two.mp3'); ok('addons change details', n.title === 'By addon' && n.tags.join() === 'a,b' && n.rating === 1 && p.length === 1 && /broken/.test(p[0]), [n, p]);
  });
  await step('sections', async () => {
    const at = info().sections.map(s => s.title).indexOf('Test section'), sec = () => info().sections[at], open = () => info('section', at);
    await pick('two.mp3'); await app.sleep(300); ok('a closed section asks nothing', asked === 0 && sec().shown, [asked, sec()]);
    open(); await until(() => sec().rows.length); ok('an open one gets rows', asked === 1 && sec().rows[0].join() === 'Group' && sec().rows[1].join() === 'Name,two.mp3' && /^Size,\d+$/.test(sec().rows[2].join()), sec());
    await pick('one.mp3'); await until(() => asked === 2); await pick('song.flac'); await until(() => sec().rows.length); await app.sleep(900); ok('late answers are dropped', sec().rows[1][1] === 'song.flac', sec());
    await pick('bare.mp3'); await until(() => sec().error); ok('errors are shown', sec().error === 'Could not read it' && !sec().loading, sec());
    await pick('one.mp3', 'two.mp3'); await until(() => !sec().shown); ok('when can hide it', !sec().shown, sec()); open(); const n = asked; await pick('two.mp3'); await app.sleep(300); ok('closed again', asked === n, [asked, n]);
  });
  await step('undo', async () => {
    for (let n = state().undo; n > 0; n--) { app.act('undo'); await until(() => state().undo < n); await saved(); }
    const m = await app.meta(M + '\\one.mp3'), f = await app.meta(M + '\\song.flac'), j = await app.meta(M + '\\photo.jpg'), t = await app.meta(M + '\\notes.txt');
    ok('undo puts everything back', m.title === 'Old title' && m.genre === 'Rock' && !m.album && !m.tags && m.rating === 3 && !m.cover && f.title === 'Flac one' && !f.cover && !f.genre && !j.title && !j.tags && !j.taken && !t.tags && !t.rating, [m, f, j, t, state()]);
    if (app.exists(M + '\\clip.mp4')) { const c = await app.meta(M + '\\clip.mp4'); ok('undo an MP4', c.title === 'Clip' && !c.tags && !c.cover, c); }
  });
  await step('palette', async () => {
    ok('finds by letters', app.test('palette', 'nf')[0] === 'New folder' && app.test('palette', 'undo')[0] === 'Undo' && /^View as thumb/.test(app.test('palette', 'thumb')[0]), [app.test('palette', 'nf'), app.test('palette', 'thumb')]);
    ok('finds folders', app.test('palette', 'downl')[0] === 'Downloads', app.test('palette', 'downl')); ok('takes a path', app.test('palette', 'C:\\Windows')[0] === 'Go to C:\\Windows');
    ok('nonsense finds nothing', app.test('palette', 'zqxjv').length === 0, app.test('palette', 'zqxjv'));
  });
  lines.push(bad ? bad + ' FAILED' : 'all passed'); app.writeText(OUT + '\\meta.txt', lines.join('\r\n')); app.test('quit');
})();
