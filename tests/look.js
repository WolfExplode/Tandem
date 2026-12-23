// Photographs the main views and menus for a visual check. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), shot = n => app.test('grab', OUT + '\\' + n + '.png');
(async () => {
  app.pane.go(R + '\\A'); app.other.go(R + '\\Big'); app.test('show', 1500, 900); await app.sleep(800);
  app.pane.view = 'group:Modified'; app.act('newtab'); app.act('newtab'); await app.sleep(500); app.pane.view = 'group:Modified'; app.pane.view = 'thumbs'; app.other.go(R + '\\A'); await app.sleep(1200);
  app.pane.select(['pic.png']); app.test('key', 32); app.test('key', 32); await app.sleep(900); shot('look');
  for (const m of ['view', 'tools', 'header']) app.test('menu', m, OUT + '\\menu-' + m + '.png');
  app.test('drag', -380); app.pane.view = 'details'; await app.sleep(600); shot('narrow');
  app.pane.go(R + '\\Tags'); app.other.go(R + '\\Tags'); await app.sleep(500); app.other.view = 'thumbs'; await app.sleep(500); shot('tags');
  app.test('quit');
})();
