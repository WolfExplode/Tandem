// Photographs renaming in each view. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), shot = n => app.test('grab', OUT + '\\' + n + '.png');
(async () => {
  const D = R + '\\Rename', long = 'A rather long name that needs three lines of its own.txt';
  app.mkdir(D + '\\NativeSculpt'); app.writeText(D + '\\' + long, 'x'); app.writeText(D + '\\short.txt', 'x');
  app.pane.go(D); app.other.go(D); app.test('show', 1100, 600); await app.sleep(600);
  for (const v of ['thumbs', 'details', 'list']) {
    app.pane.view = v; await app.sleep(400);
    for (const n of ['NativeSculpt', long]) {
      app.pane.select([n]); app.test('edit', []); await app.sleep(200);
      shot('rename-' + v + (n === long ? '-long' : '')); app.test('edit', [27]);
    }
  }
  app.pane.go(D); app.test('key', 114); await app.sleep(300); shot('key-f3');
  app.test('quit');
})();
