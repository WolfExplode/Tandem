// The 3D view: Space, textures that are found by themselves, and a material on a ball. Run it through tests/hidden.py. Needs F3D.
const R = app.env('TANDEM_FIXTURE') + '\\View', OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); app.writeText(OUT + '\\view3d.txt', lines.join('\n')); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const until = async (f, ms) => { for (let i = 0; i < (ms || 3000) / 50; i++) { if (f()) return true; await app.sleep(50); } return false; };
const SPACE = 32, ESC = 27, DOWN = 40;
const seen = () => app.test('view', 'model') || { w: 0 }, out = () => app.test('tools').out.map(o => o.title);
const looks = async (f) => { let v; await until(() => { v = seen(); return v.w && f(v.middle); }); v.middle = v.middle || [0, 0, 0]; return v; };
const green = (m) => m[1] > m[0] + 40 && m[1] > m[2] + 40, red = (m) => m[0] > m[1] + 40 && m[0] > m[2] + 40, gray = (m) => m[0] > 60 && Math.abs(m[0] - m[1]) < 12 && Math.abs(m[1] - m[2]) < 12;
(async () => {
  app.test('show', 1500, 900); app.pane.go(R); await until(() => app.pane.items.length > 5);
  if (!app.exists(app.env('TANDEM_VIEW3D'))) { lines.push('skipped: view3d.exe is not there, as F3D was not found when Tandem was built'); }
  else {
    await until(() => { app.pane.select(['crate.obj']); app.test('key', SPACE); return out().length; });
    await step('Space', async () => {
      ok('Space opens it in its own window', out().join() === '3D view', out());
      await until(() => seen().w, 15000); let v = await looks(green); ok('textures with the name of the material', green(v.middle), v); await until(() => seen().fits); ok('it fills the window', seen().fits, seen());
      ok('the keyboard stays in the list', app.pane.selected.length === 1 && app.pane.focused.name === 'crate.obj', app.pane.paths); app.test('tools', 'snap', '3D view', OUT + '\\view3d-window.png');
      const was = seen().sum; app.test('view', 'model', 'drag', 60, 30); ok('dragging turns it', await until(() => seen().sum !== was), was);
      const now = seen().sum; app.test('view', 'model', 'wheel', 2); ok('the wheel comes closer', await until(() => seen().sum !== now), now);
      app.pane.select(['barrel.obj']); v = await looks(red); ok('follows the selection, and finds a texture that has moved', red(v.middle), v);
      app.pane.select(['plain.obj']); v = await looks(gray); ok('one without textures is gray', gray(v.middle), v);
      app.pane.select(['crate.obj']); await looks(green); app.test('cell', 'plain'); v = await looks(gray); ok('textures can be left out', gray(v.middle), v);
      const on = () => (app.test('field', 'wires') || {}).on, tabs = app.pane.tabs.length; app.test('key', 87, true); ok('Ctrl+W shows the wireframe', await until(on), app.test('field', 'wires')); app.test('view', 'model', 'press', 87, true); ok('and hides it, with the keyboard in the view', await until(() => !on()) && app.pane.tabs.length === tabs, [on(), app.pane.tabs]);
      app.test('view', 'model', 'press', 87); await app.sleep(150); ok('W alone does nothing', !on(), on());
      app.pane.select(['zz.txt']); await app.sleep(400); ok('without QuickLook it stays for other files', out().length === 1, out());
      app.test('key', ESC); ok('Esc closes it', await until(() => !out().length), out());
      app.pane.select(['zz.txt']); app.test('key', SPACE); await app.sleep(200); ok('Space on other files is not for the view', !out().length, out());
      app.pane.select(['crate.obj']); app.test('key', SPACE); await until(() => out().length); app.test('key', SPACE); ok('Space closes it as well', await until(() => !out().length), out());
      app.test('key', SPACE); await until(() => out().length); app.test('view', 'model', 'press', SPACE); ok('also with the keyboard in it', await until(() => !out().length), out());
    });
    await step('with QuickLook', async () => {
      const LOG = OUT + '\\view3d-heard.txt', heard = () => app.exists(LOG) ? app.readText(LOG) : '';
      const server = app.exec(['powershell', '-NoProfile', '-Command', `$sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
$s = New-Object IO.Pipes.NamedPipeServerStream ("${app.test('pipe')}QuickLook.App.Pipe." + $sid), 'In'
$r = New-Object IO.StreamReader $s
while ($true) { $s.WaitForConnection(); $m = $r.ReadLine(); $s.Disconnect(); if ($m -eq 'quit') { break }; [IO.File]::AppendAllText('${LOG}', $m + "\`n") }`]);
      await until(() => app.pipe('QuickLook.App.Pipe.{user}', 'ready\n'), 8000);
      app.pane.select(['crate.obj']); app.test('key', SPACE); await until(() => out().length); app.pane.select(['zz.txt']);
      ok('another kind of file goes to QuickLook', await until(() => !out().length && /Toggle\|[^|]*zz\.txt/.test(heard())), heard());
      app.pane.select(['crate.obj']); ok('and a model comes back from it', await until(() => out().length && /Close\|/.test(heard())), heard());
      app.test('key', SPACE); ok('and closes', await until(() => !out().length), out()); app.pipe('QuickLook.App.Pipe.{user}', 'quit\n'); await server;
    });
    await step('docked', async () => {
      app.test('key', SPACE); await looks(green); app.test('tools', 'dock', '3D view'); await until(() => !out().length); const v = await looks(green); ok('it can go in a dock', green(v.middle) && !out().length, v);
      app.test('key', SPACE); await app.sleep(200); app.test('key', SPACE); await looks(green); ok('and opens there from then on', !out().length && green(seen().middle), out());
      const on = () => (app.test('field', 'wires') || {}).on, tabs = app.pane.tabs.length; app.pane.go(R, { newTab: true }); await until(() => app.pane.tabs.length === tabs + 1 && app.pane.items.length > 5); app.test('key', 87, true); ok('beside a docked one Ctrl+W closes a tab', await until(() => app.pane.tabs.length === tabs) && !on(), [app.pane.tabs, on()]);
      app.test('view', 'model', 'press', 87, true); ok('unless the view has the keyboard', await until(on), on()); app.test('view', 'model', 'press', 87, true); await until(() => !on()); app.pane.select(['crate.obj']); app.test('grab', OUT + '\\view3d.png'); app.test('key', SPACE);
    });
    await step('light', async () => {
      const blue = (m) => m[2] > m[0] + 40 && m[2] > m[1] + 40, field = (k) => app.test('field', k) || {}, still = async () => { let was; do { was = seen().sum; await app.sleep(300); } while (seen().sum !== was); return was; };
      app.pane.select(['plain.obj']); app.test('key', SPACE); await looks(gray); let was = await still();
      app.test('view', 'model', 'light', 150, 0); ok('Shift and dragging turns the light', await until(() => seen().sum !== was), was); let now = await still();
      app.test('key', SPACE); await until(() => !out().length); app.test('key', SPACE); await looks(gray); ok('which stays turned', await until(() => seen().sum === now), [was, now, seen().sum]);
      app.test('view', 'model', 'level'); ok('double-click with Shift turns it back', await until(() => seen().sum === was), [was, now, seen().sum]);
      app.test('cell', 'light'); await until(() => (app.test('view', 'lights').rows || []).length); ok('the list starts with the studio', app.test('view', 'lights').rows[0].text === 'Studio', app.test('view', 'lights')); app.test('cell', 'light'); app.test('key', SPACE);
      app.pane.go(R + '\\skies'); await until(() => app.pane.items.length === 2); app.pane.select(['Red_1k.hdr']); app.test('key', SPACE); await until(() => seen().w && red(seen().middle), 5000); ok('an HDRI shows with what it does to two balls', red(seen().middle), seen());
      app.test('grab', OUT + '\\view3d-hdri.png'); app.test('cell', 'use'); ok('and can be the light', field('use').on, field('use')); app.test('key', SPACE);
      app.pane.go(R); await until(() => app.pane.items.length > 5); app.pane.select(['plain.obj']); app.test('key', SPACE); let v = await looks(red); ok('from then on, for models too', red(v.middle), v);
      app.test('cell', 'light'); await until(() => (app.test('view', 'lights').rows || []).length > 1); await app.sleep(300); app.test('grab', OUT + '\\view3d-lights.png'); app.test('view', 'lights', 'pick', ['studio']); v = await looks(gray); ok('the list goes back to the studio', gray(v.middle), v); app.test('key', SPACE);
    });
    await step('materials', async () => {
      app.test('command', 'Show this folder as assets'); let i = -1; await until(() => (i = app.pane.items.map(x => x.label).indexOf('Crate')) >= 0);
      app.pane.select([app.pane.items[i].path]); await until(() => app.pane.focused && app.pane.focused.files); app.test('key', SPACE); let v = await looks(green); ok('a material on a ball', green(v.middle), v);
      const was = v.sum; app.test('cell', 'sheet'); await until(() => seen().sum !== was); v = seen(); ok('or side by side', green(v.middle) && v.sum !== was, v); app.test('key', SPACE);
    });
  }
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\view3d.txt', lines.join('\n')); app.test('quit');
})();
