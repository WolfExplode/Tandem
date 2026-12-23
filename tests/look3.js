// Photographs the details pane and the palette. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE') + '\\Look', OUT = app.env('TANDEM_OUT'), shot = n => app.test('grab', OUT + '\\' + n + '.png'), info = (...a) => app.test('info', ...a);
app.section({ title: 'Sample section', search: true, rows: () => ['File', ['File type', 'MP3'], ['MIME type', 'audio/mpeg'], 'ID3', ['Title', 'Old title'], ['Original release time', '2019-04-05 with a value long enough to wrap'], ['Track', '3/12']] });
const S = () => info().sections.map(s => s.title).indexOf('Sample section');
const pick = async (...n) => { app.pane.select(n); await app.sleep(700); };
(async () => {
  app.pane.go(R); app.other.go(R); app.act('detail'); app.test('show', 1500, 900); await app.sleep(700);
  app.pane.view = 'column:Rating'; app.pane.view = 'column:Tags';
  await app.setMeta([{ path: R + '\\one.mp3', album: 'Night drive', albumartist: 'Various', tags: ['live', 'favourite', 'to sort', 'long drive music'], rating: 4, cover: R + '\\cover.png', comment: 'A longer comment that needs more than one line to be read in full, so it wraps.' }, { path: R + '\\two.mp3', tags: ['live'], rating: 2, album: 'Night drive' }, { path: R + '\\notes.txt', tags: ['todo'], comment: 'Check this' }]);
  await app.sleep(500); await pick('one.mp3'); shot('info-mp3');
  info('view', true, 0); await app.sleep(200); info('view', true, 500); await app.sleep(300); shot('info-more'); info('view', false, 0);
  info('type', 'album', 'Night', true); await app.sleep(300); shot('info-typing'); info('key', 27);
  await pick('one.mp3', 'two.mp3', 'song.flac'); shot('info-several');
  await pick('notes.txt'); shot('info-text'); await pick('clip.mp4'); shot('info-video'); await pick(); shot('info-none');
  await pick('place.jpg'); shot('info-photo'); info('section', S()); await app.sleep(300); shot('info-section'); info('filter', S(), 'track'); await app.sleep(200); shot('info-filter'); info('section', S()); 
  app.test('command', 'Settings'); await app.sleep(300); shot('info-settings');
  await pick('one.mp3'); app.test('snap', OUT + '\\snap3.png'); app.test('palette', 'co', false, true); app.test('snap', OUT + '\\palette.png'); app.settings.set('theme', 'light'); app.test('palette', '', false, true); app.test('snap', OUT + '\\palette-light.png');
  app.test('quit');
})();
