// Photographs the tool panels, list view and themes. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), shot = n => app.test('grab', OUT + '\\' + n + '.png'), cmd = t => app.test('command', t);
const LONG = 'All of these:\n  Contents contains compare our algorithm (match case, whole words)\n  Size less than 10 MB\n  # Tags has any of the words +paper draft\n  Any of these:\n    Kind is Document\n    Changed in the last 2 weeks\n    Length between 1 and 5 minutes\n  Artist isn\'t blank';
const flip = () => { app.test('pick', 3); app.test('press', 2); app.test('pick', 0); };
(async () => {
  app.pane.tabs = [{ path: R + '\\A', current: true }, { path: R + '\\B', name: 'Work', lock: true, color: '#589CDE' }, { path: R + '\\Tags', color: '#D65454' }]; app.other.go(R + '\\A'); app.test('show', 1600, 950); await app.sleep(700);
  app.other.view = 'pictures'; app.pane.select(['file1.txt', 'file2.txt', 'pic.png']); app.test('item', 'Green'); app.pane.select(['old.log']); app.test('item', 'Important');
  app.pane.select(['file1.txt', 'file2.txt', 'file10.txt']); cmd('Batch rename'); app.test('fill', { find: 'file', to: 'Photo ', name: '{date} {name} {n:3}' }); await app.sleep(900); shot('panel-rename');
  cmd('Find files'); app.pane.select(['file2.txt']); await app.sleep(700); shot('panel-find'); flip(); app.test('fill', { text: LONG }); await app.sleep(200); shot('panel-find-text'); flip(); await app.sleep(500); app.test('cell', 'extra'); await app.sleep(300); shot('panel-find-rules'); app.test('cell', 'extra');
  app.act('detail'); app.pane.view = 'list'; cmd('Settings'); app.test('fill', { checkboxes: true, gridLines: true }); app.pane.select(['pic.png']); await app.sleep(1000); shot('settings');
  app.test('fill', { theme: 'Light', accent: 'Blue' }); await app.sleep(700); shot('light'); cmd('Batch rename'); app.pane.select(['file2.txt']); app.pane.view = 'thumbs'; await app.sleep(900); shot('light2'); cmd('Find files'); flip(); app.test('fill', { text: LONG }); await app.sleep(200); flip(); await app.sleep(500); shot('light-find'); cmd('Settings'); app.test('fill', { theme: 'Dark', accent: 'Teal' });
  for (const m of ['search', 'view', 'tools', 'places', 'undo']) app.test('menu', m, OUT + '\\menu2-' + m + '.png');
  app.test('quit');
})();
