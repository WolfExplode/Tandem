// Photographs previews of text files, in both themes, large, and as small pictures in the details. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), shot = n => app.test('grab', OUT + '\\' + n + '.png');
(async () => {
  app.pane.go(R + '\\Texts'); app.other.go(R + '\\Texts'); app.test('show', 1500, 900); await app.sleep(800);
  app.pane.view = 'thumbs'; app.other.view = 'pictures'; await app.sleep(2500); shot('texts');
  app.settings.set('theme', 'light'); await app.sleep(1500); shot('texts-light');
  for (let i = 0; i < 40; i++) app.test('zoom', 0, 1);
  await app.sleep(2500); shot('texts-large');
  app.test('quit');
})();
