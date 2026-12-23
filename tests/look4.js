// Photographs the toolbars, tab groups, history, flat view, This PC and the Customize window. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), shot = n => app.test('grab', OUT + '\\' + n + '.png');
const wait = async ms => { for (let i = 0; i < 60; i++) { await app.sleep(50); if (!app.test('state').loading) break; } await app.sleep(ms || 300); };
(async () => {
  app.pane.go(R + '\\A\\sub\\deep'); app.other.go(''); app.test('show', 1500, 900); await wait(1500); app.pane.go(R + '\\A'); await wait(); shot('pc');
  app.other.view = 'thumbs'; app.pane.view = 'flat'; await wait(); shot('pc-tiles'); app.pane.view = 'flat-grouped'; app.other.view = 'details'; await wait(); shot('flat-grouped'); app.pane.view = 'thumbs'; await wait(); shot('flat-grouped-thumbs'); app.pane.view = 'details'; app.pane.view = 'flat-off'; await wait();
  app.pane.tabs = ['A', 'B', 'Look', 'A\\sub', 'Tags', 'C'].map((n, i) => ({ path: R + '\\' + n, current: i === 0 })); await wait();
  app.test('group', 'new', [1, 2], 'Music'); app.test('group', 'new', [3, 4], 'Work'); app.pane.tab(2); await wait(); shot('groups'); app.test('group', 'fold', app.test('group')[1].id, true); await wait(); shot('groups-folded');
  app.act('history'); await wait(); shot('history');
  const b = app.test('where').buttons.filter(x => x.bar === 1)[3].r; app.test('bars', 'drop', [R + '\\A'], b[0] + 1, b[1] + 9, true); await app.sleep(200); shot('bar-drop'); app.test('bars', 'drop', [R + '\\A'], b[0] + 1, b[1] + 9);
  app.test('bars', 'custom', true, 1, 3); await app.sleep(400); app.test('bars', 'shot', OUT + '\\customize.png'); shot('customizing');
  const q = app.test('where'), c = q.buttons.filter(x => x.bar === 1)[2].r; app.test('mouse', c[0] + 9, c[1] + 9, q.width - 90, c[1] + 9, false, true); await app.sleep(300); shot('docking'); app.test('bars', 'custom', false);
  for (const m of ['places', 'tab', 'group', 'bar', 'crumb', 'history']) { app.test('menu', m, OUT + '\\menu4-' + m + '.png', 2); await app.sleep(650); }
  app.pane.go(R + '\\A'); await wait();
  const D = R + '\\Display'; app.mkdir([D + '\\four', D + '\\one\\below', D + '\\three', D + '\\two', D + '\\empty', D + '\\text']);
  await app.copyAs([['four', 'a.png'], ['four', 'b.png'], ['four', 'c.png'], ['four', 'd.png'], ['one\\below', 'a.png'], ['three', 'a.png'], ['three', 'b.png'], ['three', 'c.png'], ['two', 'a.png'], ['two', 'b.png']].map(([d, f], i) => [R + '\\Pics\\' + f, D + '\\' + d + '\\' + f])); app.writeText(D + '\\text\\x.txt', 'x');
  app.pane.go(D); await wait(); app.pane.view = 'thumbs'; await app.sleep(1500); shot('folders'); const a = app.test('where').arrows[1].r; app.test('click', a[0] + 9, a[1] + 9); await wait(900); shot('folders-open');
  app.settings.set('theme', 'light'); await wait(); shot('bars-light');
  app.test('quit');
})();
