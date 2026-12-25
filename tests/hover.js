// Rests the mouse on files of each kind and reads the box that appears. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const hover = (...a) => app.test('hover', ...a), until = async (f) => { for (let i = 0; i < 150; i++) { if (f()) return true; await app.sleep(40); } return false; };
const go = async (d) => { app.pane.go(d); await until(() => app.pane.path === d && !app.test('state').loading && app.pane.items.length); };
const rest = async (n) => { hover('on', n); await until(() => { const h = hover(); return h.on && h.ready && h.name === n; }); return hover(); };
let tell = false;
app.detail({ label: 'Of an addon', value: (i) => tell ? i.name + '!' : '' });
(async () => {
  try {
    app.test('show', 1500, 900); app.pane.view = 'details'; await go(R + '\\A');
    let h = (hover('on', 'long.wav'), hover()); ok('waits a moment', !h.on, h);
    h = await rest('long.wav'); ok('sound', h.on && h.rows.Length === '00:01:05' && /kbps/.test(h.rows['Bit rate']) && /kHz/.test(h.rows['Sample rate']) && h.rows.Channels === 'Mono' && h.rows.Modified && h.rows.Size && h.rows.Type, h);
    hover('snap', OUT + '\\hover-sound.png');
    app.test('key', 40); ok('a key closes it', !hover().on); hover('on', 'long.wav'); await app.sleep(800); ok('and it stays away from that file', !hover().on);
    h = await rest('pic.png'); ok('picture', /320.*200/.test(h.rows.Dimensions) && !h.rows.Length, h);
    h = await rest('file1.txt'); ok('text', h.rows.Lines === '1', h);
    h = await rest('sub'); ok('folder', h.rows.Contains === '1 file, 1 folder' && /9.7/.test(h.rows.Size), h); hover('snap', OUT + '\\hover-folder.png');
    h = await rest('empty'); ok('nearly empty folder', h.rows.Contains === '1 file, 0 folders', h);
    tell = true; h = await rest('old.log'); ok('an empty file, and a line of an addon', h.on && h.rows['Of an addon'] === 'old.log!', h); tell = false;
    app.test('click', 30, 60); ok('a click closes it', !hover().on);
    await go(R + '\\Look'); h = await rest('two.mp3'); ok('music', h.rows.Title === 'Two' && /A.*B/.test(h.rows.Artist) && h.rows.Year === '2019', h);
    if (app.exists(R + '\\Look\\clip.mp4')) { h = await rest('clip.mp4'); ok('video', h.rows.Dimensions === '64 x 48' && /frame/.test(h.rows['Frame rate']) && h.rows.Title === 'Clip', h); hover('snap', OUT + '\\hover-video.png'); }
    if (app.exists(R + '\\Look\\place.jpg')) { h = await rest('place.jpg'); ok('photo', h.rows.Camera === 'Camera X', h); }
    await go(R + '\\Texts'); h = await rest('code.js'); ok('code', h.rows.Lines === '1600', h);
    h = await rest('link.url'); ok('link', /example\.com/.test(h.rows.Opens), h);
    await app.link(R + '\\Texts\\code.js', R + '\\Texts\\cut.lnk', 'shortcut'); app.pane.refresh(); await until(() => app.pane.items.some(i => i.name === 'cut.lnk')); h = await rest('cut.lnk'); ok('shortcut', /code\.js$/.test(h.rows.Opens), h);
    const sys = app.env('SystemRoot') + '\\System32\\notepad.exe'; app.pane.show('Programs', [sys]); await until(() => app.pane.items.length === 1 && !app.test('state').loading); h = await rest('notepad.exe'); ok('program, in a list', h.rows.Version && /Microsoft/.test(h.rows.Company) && /System32$/i.test(h.rows.Folder), h);
    app.settings.set('theme', 'light'); await go(R + '\\A'); const odd = app.pane.items.filter(i => /odd/.test(i.name))[0].name; h = await rest(odd); ok('an odd name', h.on, h); hover('snap', OUT + '\\hover-light.png');
    app.settings.set('hoverInfo', false); hover('on', 'pic.png'); await app.sleep(800); ok('can be turned off', !hover().on);
  } catch (e) { ok('runs', false, String(e.stack || e)); }
  lines.push(bad ? bad + ' failed' : 'all passed'); app.writeText(OUT + '\\hover.txt', lines.join('\n') + '\n'); app.test('quit');
})();
