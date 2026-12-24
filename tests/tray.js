// Closing hides the window when it should, and it comes back as it was. Run it through tests/hidden.py: it shows a real window.
const OUT = app.env('TANDEM_OUT'), lines = [], ok = (name, cond, extra) => lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra)));
(async () => {
  let w = app.test('tray', 'max'); ok('a maximized window', w.visible && w.max, w);
  w = app.test('tray', 'close'); ok('closing only hides it', !w.visible, w);
  w = app.test('tray', 'show'); ok('it comes back maximized', w.visible && w.max, w);
  app.test('command', 'Settings'); app.test('fill', { startup: true, folders: true, admin: true, closeToTray: false });
  ok('settings', app.startup() && app.opensFolders() && app.admin() && app.settings.get('closeToTray') === false, [app.startup(), app.admin()]);
  app.test('fill', { startup: false, folders: false, admin: false }); ok('and off again', !app.startup() && !app.opensFolders() && !app.admin(), [app.startup(), app.admin()]);
  w = app.test('tray', 'task'); ok('Windows accepts the sign-in task', w.error === 0 || w.error === 0x80070005, w.error.toString(16));  // or only an administrator may ask
  w = app.test('tray', 'explorer'); ok('Explorer can be asked to open things', w.error === 0, w);
})().catch(e => ok('tray', false, String(e.stack || e))).then(() => {
  const bad = lines.filter(l => l.startsWith('FAIL')).length; lines.push(bad ? bad + ' FAILED' : 'All passed'); app.writeText(OUT + '\\tray.txt', lines.join('\r\n'));
  app.settings.set('closeToTray', true); app.act('quit');  // Quit closes for real; if it didn't, hidden.py would report a time-out
});
