// The ExifTool addon: the "All metadata" section and copies without metadata. Skipped when ExifTool isn't installed.
const S = app.env('TANDEM_FIXTURE') + '\\Media', D = app.env('TANDEM_FIXTURE') + '\\Exif', OUT = app.env('TANDEM_OUT');
const lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + 'exif: ' + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const info = (...a) => app.test('info', ...a), toast = () => app.test('state', 99).toast;
const until = async (f) => { for (let i = 0; i < 300; i++) { if (f()) return true; await app.sleep(40); } return false; };
const at = () => info().sections.map(s => s.title).indexOf('All metadata'), sec = () => info().sections[at()];
const pick = async (...n) => { await until(() => n.every(x => app.pane.items.some(i => i.name === x))); app.pane.select(n); await until(() => { const i = info(); return i.loaded && i.names.length === n.length && n.every(x => i.names.includes(x)); }); await app.sleep(100); };
const value = (label) => (sec().rows.filter(r => r[0] === label)[0] || [])[1];
const odd = "it's 100% & [odd] %f \u5fc3\u97f3 \u2b50.jpg", bare = "it's 100% & [odd] %f \u5fc3\u97f3 \u2b50 (no metadata).jpg";
(async () => {
  try {
    if (app.exists(D)) await app.trash(D);
    app.mkdir(D); await app.copyAs([[S + '\\place.jpg', D + '\\' + odd], [S + '\\one.mp3', D + '\\one.mp3'], [S + '\\clip.mp4', D + '\\clip.mp4'], [S + '\\notes.txt', D + '\\notes.txt']].filter(p => app.exists(p[0])));
    app.pane.go(D); if (!app.test('state').detail) app.act('detail'); await app.sleep(500);
    await pick(odd);
    if (!sec().shown) lines.push('      exif: ExifTool not found, skipped');
    else {
      info('section', at()); await until(() => sec().rows.length || sec().error);
      ok('reads a photo with an odd name', value('File Type') === 'JPEG' && sec().rows.some(r => r.length === 1 && r[0] === 'Location'), sec());
      ok('leaves out what the pane already shows', !value('File Name') && !value('Directory'), sec().rows);
      await pick('one.mp3'); await until(() => value('File Type') === 'MP3'); ok('reads music', value('Title') === 'Old title', sec());
      if (app.exists(D + '\\clip.mp4')) { await pick('clip.mp4'); ok('reads video', await until(() => value('File Type') === 'MP4'), sec()); }
      await pick('one.mp3', 'notes.txt'); ok('hidden for several files', !sec().shown, sec());
      const hash = await app.hash(D + '\\' + odd);
      await pick('one.mp3'); ok('only offered for pictures', !app.test('item', 'Copy without metadata'));
      await pick(odd); app.test('item', 'Copy without metadata'); await until(() => /^Made|couldn't/.test(toast()));
      ok('makes a copy', app.exists(D + '\\' + bare), [toast(), app.list(D)]);
      await pick(bare); await until(() => value('File Type') === 'JPEG');
      ok('the copy has no location or camera', !sec().rows.some(r => r.length === 1 && r[0] === 'Location') && !value('Make') && !value('Camera Model Name'), sec().rows);
      ok('the original is untouched', (await app.hash(D + '\\' + odd)) === hash);
      app.act('undo'); ok('undo removes the copy', await until(() => !app.exists(D + '\\' + bare)));
      ok('and keeps the original', app.exists(D + '\\' + odd));
    }
  } catch (e) { ok('finished', false, String(e.stack || e)); }
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\exif.txt', lines.join('\n')); app.test('quit');
})();
