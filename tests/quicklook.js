// Space, Esc and the arrows against a stand-in for QuickLook. In tests, app.pipe only reaches pipes whose names start with app.test('pipe')
const F = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const D = F + '\\QuickLook', LOG = OUT + '\\quicklook-heard.txt', SPACE = 32, ESC = 27, DOWN = 40;
const heard = () => app.exists(LOG) ? app.readText(LOG).trim().split(/\r?\n/).filter(x => x).map(x => x.replace('QuickLook.App.PipeMessages.', '').replace(D + '\\', '')) : [];
const SERVER = `$sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
$s = New-Object IO.Pipes.NamedPipeServerStream ("${app.test('pipe')}QuickLook.App.Pipe." + $sid), 'In'
$r = New-Object IO.StreamReader $s
while ($true) { $s.WaitForConnection(); $m = $r.ReadLine(); $s.Disconnect(); if ($m -eq 'quit') { break }; [IO.File]::AppendAllText('${LOG}', $m + "\`n") }`;
const key = async (k) => { app.test('key', k); await app.sleep(150); };
(async () => {
  try {
    app.mkdir(D); ['a.txt', 'b \u00e9.txt', 'c.txt'].forEach(n => app.writeText(D + '\\' + n, n));
    app.pane.go(D); await app.sleep(400); app.pane.select(['a.txt']);
    await key(SPACE); ok('without QuickLook, Space still selects', app.pane.selected.length === 0, app.pane.paths);
    app.pane.select(['a.txt']); const server = app.exec(['powershell', '-NoProfile', '-Command', SERVER]);
    const up = () => app.pipe('QuickLook.App.Pipe.{user}', 'ready\n'); let on = false; for (let i = 0; i < 100 && !(on = up()); i++) await app.sleep(100); ok('finds the pipe', on);
    await app.sleep(300);
    const step = async (name, k, want) => { const n = heard().length; await key(k); const got = heard().slice(n); ok(name, JSON.stringify(got) === JSON.stringify(want), got); };
    await step('arrows are quiet before the first preview', DOWN, []);
    await step('Space previews the file', SPACE, ['Toggle|b \u00e9.txt|']); ok('and keeps it selected', app.pane.selected.length === 1, app.pane.paths);
    await step('the preview follows the arrows', DOWN, ['Switch|c.txt|']);
    await step('Esc closes it', ESC, ['Close||']); ok('and keeps the selection', app.pane.selected.length === 1, app.pane.paths);
    await step('then arrows are quiet', 38, []);
    await step('Space opens again', SPACE, ['Toggle|b \u00e9.txt|']); await step('and closes', SPACE, ['Toggle|b \u00e9.txt|']);
    await key(ESC); ok('Esc is ordinary once it is closed', app.pane.selected.length === 0, app.pane.paths);
    app.pipe('QuickLook.App.Pipe.{user}', 'quit\n'); await server;
  } catch (e) { ok('runs', false, String(e.stack || e)); }
  lines.push(bad ? bad + ' failed' : 'all passed'); app.writeText(OUT + '\\quicklook.txt', lines.join('\n') + '\n'); app.test('quit');
})();
