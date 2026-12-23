// Tests the console with real programs: live output, answering a question, colors, long lines, stopping, programs with windows of their own, and what opens in it.
const D = app.env('TANDEM_FIXTURE') + '\\Con' + app.env('TANDEM_PART') + ' & (1)', OUT = app.env('TANDEM_OUT');
const lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const con = (...a) => app.test('console', ...a), state = () => app.test('state', 99);
const until = async (f, ms) => { for (let i = 0; i < (ms || 8000) / 40; i++) { if (f()) return true; await app.sleep(40); } return false; };
const PART = app.env('TANDEM_PART'), NAME = OUT + '\\console' + PART + '.txt', PARTS = { terminal: '1', live: '2', children: '3', app: '3', opening: '4', shell: '4' };  // the parts run side by side
const step = async (n, f) => { if (PART && PARTS[n] !== PART) return; try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } app.writeText(NAME, lines.join('\n') + '\nNOT FINISHED'); };
const py = (code, o) => app.run(['python', '-c', code], Object.assign({ title: 'py' }, o));
const open = async (name) => { app.pane.go(D); await until(() => !state().loading && app.pane.items.some(i => i.name === name)); app.pane.select([name]); app.test('key', 13); };
const last = () => { const r = con().runs; return r[r.length - 1]; };
(async () => {
  app.mkdir(D); app.pane.go(D);
  await step('terminal', async () => {
    let r = await py('import sys;print(sys.stdout.isatty(), sys.stdin.isatty());print("\\x1b[31mred\\x1b[0m caf\u00e9 \u5fc3\u5fc3 ok")');
    ok('programs see a real console', /^True True\r\n/.test(r.output), r); ok('colors are kept and odd letters survive', /\nred caf\u00e9 \u5fc3\u5fc3 ok$/.test(r.output) && con().styles > 1, [r.output, con().styles]);
    ok('console opens', con().open && con().title === 'py', con());
    r = await py('print("x"*700+"END");print("next")'); ok('long lines stay whole', r.output === 'x'.repeat(700) + 'END\r\nnext', r.output);
    r = await py('for i in range(3000): print("line", i)'); const l = r.output.split('\r\n'); r = await py('print("="*' + con().cols + ');print("below")'); ok('a ruled line is a line', /=\r\nbelow$/.test(r.output), r.output); ok('nothing is lost', l.length === 3000 && l.every((x, i) => x === 'line ' + i), [l.length, l.slice(0, 3), l.slice(-3)]);
    r = await py('import sys;sys.exit("went wrong")'); ok('errors shown', r.code === 1 && r.output === 'went wrong', r);
    const hid = await py('import sys;print(sys.stdout.isatty());print("a\\tb"+"y"*500)', { show: 'hidden' }); ok('hidden output is exact', hid.output === 'False\r\na\tb' + 'y'.repeat(500) + '\r\n', hid);
  });
  await step('live', async () => {
    const p = py('import time\nfor i in range(3): print("tick",i); time.sleep(.5)'); ok('output arrives while it runs', await until(() => /tick 1/.test(con().text)) && !last().done, con().text); await p;
    app.writeText(D + '\\ask.cmd', '@echo off\r\nset /p N=Name? \r\necho Hello %N%\r\npause\r\n'); await open('ask.cmd');
    ok('a batch file opens in the console', await until(() => /Name\?/.test(con().text)) && last().title === 'ask.cmd', con());
    con('type', 'Bobb\bby\r'); ok('and can be answered', await until(() => /Hello Bobby/.test(con().text)), con().text); await until(() => /Press any key/.test(con().text)); con('type', ' '); ok('and ends', await until(() => last().done) && last().code === 0, last());
    const s = py('import time,sys\ntry:\n  time.sleep(30)\nexcept KeyboardInterrupt:\n  print("tidied up"); sys.exit(5)'); await app.sleep(900); con('stop'); const r = await s; ok('Stop lets a program finish up', r.stopped && /tidied up/.test(r.output) && r.code === 5, r);
    const t0 = Date.now(), z = py('import time,signal\nsignal.signal(signal.SIGINT, signal.SIG_IGN)\ntime.sleep(30)'); await app.sleep(900); con('stop'); const q = await z; ok('and ends one that will not', q.stopped && Date.now() - t0 < 6500, [q, Date.now() - t0]);
  });
  await step('children', async () => {
    app.writeText(D + '\\kid.py', 'import subprocess,sys\nprint("parent", flush=True)\nsubprocess.run([sys.executable, "-c", "import ctypes; k=ctypes.windll.kernel32; print(\'child\', ctypes.windll.user32.IsWindowVisible(k.GetConsoleWindow()))"])\nsubprocess.run("echo from the shell", shell=True)\n');
    for (const show of ['console', 'app']) { const r = await app.run(['python', D + '\\kid.py'], { show }); ok('what it starts shares the console, with no window (' + show + ')', /parent[\r\n]+child 0[\r\n]+from the shell/.test(r.output), r); }
    const p = await app.run(['pythonw', '-c', 'print("heard")'], { show: 'app' }); ok('pythonw is heard too', p.output === 'heard', [p, last()]);
    const n = con().runs.length, w = app.run(['cmd', '/c', 'start /b ping -n 3 127.0.0.1 >nul & echo off it goes']), t0 = Date.now(), r = await w; ok('does not wait for what it leaves behind', /off it goes/.test(r.output) && Date.now() - t0 < 1800, [r, Date.now() - t0]);
  });
  await step('app', async () => {
    con('finished'); app.act('output'); ok('closed', !con().open && !con().runs.length, con());
    const p = app.run(['python', '-c', 'import time;time.sleep(.8);print("started a job");time.sleep(.8)'], { show: 'app', title: 'Tool' }); await app.sleep(300); ok('a program with a window waits quietly', !con().open && con().runs.length === 1, con());
    ok('and opens the console when it speaks', await until(() => con().open) && /started a job/.test(con().text), con()); await p;
    const b = await app.run(['python', '-c', 'import sys;sys.stdout.write("a long first line\\rshort\\r");sys.stdout.flush();print("done")'], { show: 'app' }); ok('progress lines from a pipe', b.output === 'done', b.output);
  });
  await step('opening', async () => {
    app.writeText(D + '\\env.cmd', '@echo "%CD%" %TANDEM_CONSOLE%\r\n'); await open('env.cmd'); await until(() => last().title === 'env.cmd' && last().done); ok('runs in its own folder', con().text === '"' + D + '" 1', con().text);
    app.open(D + '\\env.cmd'); await app.sleep(100); ok('app.open does the same', con().runs.filter(x => x.title === 'env.cmd').length === 2, con().runs);
    app.settings.set('bars', [{ name: 'M', items: [{ type: 'run', name: 'Say', command: 'cmd.exe /c echo {folder}' }] }]); app.test('bars', 'press', 0, 0); ok('toolbar programs too', await until(() => /^cmd/.test(last().title) && last().done) && con().text.indexOf(' & (1)') > 0, [last(), con().text]); app.settings.set('bars', null);
  });
  await step('shell', async () => {
    app.act('shell'); ok('a shell', await until(() => /PS .*& \(1\)> ?$/.test(con().text), 15000), con().text); con('type', 'Write-Output (6*7)\r'); ok('answers', await until(() => /\n42\r\n/.test(con().text)), con().text);
    const was = con().cols; app.test('snap', OUT + '\\console.png'); con('height', 400); await app.sleep(500); ok('grows', con().rows > 15, con()); con('type', 'exit\r'); ok('and leaves', await until(() => last().done), con().text);
    ok('select all', con('all').indexOf('42') > 0, con('all'));
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(NAME, lines.join('\n')); app.test('quit');
})();
