// Photographs the tool panels, preview, list view and themes. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), shot = n => app.test('grab', OUT + '\\' + n + '.png'), cmd = t => app.test('command', t);
(async () => {
  app.pane.tabs = [{ path: R + '\\A', current: true }, { path: R + '\\B', name: 'Work', lock: true, color: '#589CDE' }, { path: R + '\\Tags', color: '#D65454' }]; app.other.go(R + '\\A'); app.test('show', 1600, 950); await app.sleep(700);
  app.other.view = 'pictures'; app.act('preview'); app.pane.select(['file1.txt', 'file2.txt', 'pic.png']); app.test('item', 'Green'); app.pane.select(['old.log']); app.test('item', 'Important');
  app.pane.select(['file1.txt', 'file2.txt', 'file10.txt']); cmd('Batch rename'); app.test('fill', { find: 'file', to: 'Photo ', name: '{date} {name} {n:3}' }); await app.sleep(900); shot('panel-rename');
  cmd('Find files'); app.pane.select(['file2.txt']); await app.sleep(700); shot('panel-find');
  app.act('detail'); app.pane.view = 'list'; cmd('Settings'); app.test('fill', { checkboxes: true, gridLines: true }); app.pane.select(['pic.png']); await app.sleep(1000); shot('settings');
  app.test('fill', { theme: 'Light', accent: 'Blue' }); await app.sleep(700); shot('light'); cmd('Batch rename'); app.pane.select(['file2.txt']); app.pane.view = 'thumbs'; await app.sleep(900); shot('light2'); cmd('Settings'); app.test('fill', { theme: 'Dark', accent: 'Teal' });
  for (const m of ['view', 'tools', 'places', 'undo']) app.test('menu', m, OUT + '\\menu2-' + m + '.png');
  app.test('quit');
})();
