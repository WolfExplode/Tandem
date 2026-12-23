// The Run entry for Git projects: what it guesses, what it remembers, and a real server whose page is opened. In tests, web pages are only announced.
const F = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), D = F + '\\Projects', lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const until = async (f, ms) => { for (let i = 0; i < (ms || 10000) / 50; i++) { if (f()) return true; await app.sleep(50); } return false; };
const state = () => app.test('state', 99), con = (...a) => app.test('console', ...a), names = () => app.test('menuitem', ''), runs = () => names().filter(n => /^Run/.test(n));
const go = async (p, sel) => { app.pane.go(p); await app.sleep(80); await until(() => !state().loading); app.pane.select(sel || []); await app.sleep(550); };  // what was found is kept for a moment
const make = (name, files, git) => { const p = D + '\\' + name; app.mkdir(p); if (git !== false) app.mkdir(p + '\\.git'); Object.keys(files).forEach(f => { if (f.includes('\\')) app.mkdir(p + '\\' + f.replace(/\\[^\\]*$/, '')); app.writeText(p + '\\' + f, typeof files[f] === 'string' ? files[f] : JSON.stringify(files[f])); }); return p; };
const click = (label) => app.test('item', label);
(async () => {
  await step('guesses', async () => {
    const want = async (what, name, files, label, git) => { await go(make(name, files, git)); const r = runs(); ok(what, label ? r[0] === 'Run: ' + label && r[1] === 'Run other\u2026' : !r.length, r); };
    await want('a launcher named after the project', 'Tier Forge', { 'TierForge.cmd': '', 'build.cmd': '', 'package.json': { scripts: { start: 'node a.js' } } }, 'TierForge.cmd');
    await want('a script that serves', 'Beat', { 'index.html': '', 'package.json': { scripts: { build: 'node b.js', test: 'node --test', serve: 'node server.js' } } }, 'npm run serve');
    await want('with the package manager it uses', 'Pn', { 'pnpm-lock.yaml': '', 'package.json': { scripts: { dev: 'vite' } } }, 'pnpm run dev');
    await want('a start that deploys is no guess', 'Dep', { 'package.json': { scripts: { start: 'npm run up', up: 'wrangler deploy' } } }, '');
    await want('a built program', 'Better Aula', { 'dist\\BetterAula.exe': '', 'dist\\BetterAula.new.exe': '', 'dist\\setup.exe': '', 'build.ps1': '' }, 'dist\\BetterAula.exe');
    await want('release before debug', 'Rusty', { 'target\\debug\\rusty.exe': '', 'target\\release\\rusty.exe': '', 'target\\debug\\deps\\rusty.exe': '' }, 'target\\release\\rusty.exe');
    await want('a page', 'Ecg', { 'index.html': '' }, 'index.html');
    await want('odd names are shown as they are', 'A & B', { 'run & go.cmd': '' }, 'run & go.cmd');
    await want('nothing for an Obsidian plugin', 'Plug', { 'manifest.json': { minAppVersion: '1' }, 'package.json': { scripts: { dev: 'vite' } } }, '');
    await want('nothing for a script that only builds', 'Watch', { 'package.json': { scripts: { dev: 'node esbuild.config.mjs' } } }, '');
    await want('nothing for a library', 'Lib', { '__init__.py': '' }, ''); await want('nor a broken package.json', 'Broken', { 'package.json': '{' }, '');
    await want('nothing outside Git', 'Loose', { 'index.html': '' }, '', false);
  });
  await step('where', async () => {
    app.mkdir(D + '\\Beat\\js\\deep'); await go(D + '\\Beat\\js\\deep'); ok('a blank spot further inside', runs()[0] === 'Run: npm run serve', runs());
    await go(D + '\\Beat', ['js']); ok('not on a folder inside', !runs().length, runs()); await go(D, ['Beat']); ok('on the project itself', runs()[0] === 'Run: npm run serve', runs());
    await go(D, ['Beat', 'Ecg']); ok('not on two', !runs().length, runs()); await go(D); ok('nor beside them', !runs().length, runs());
  });
  await step('a server', async () => {
    const js = "const s = require('http').createServer((q, r) => r.end('x')); s.listen(0, '127.0.0.1', () => { console.log('\\n  Ready at \\x1b[36mhttp://localhost:\\x1b[1m' + s.address().port + '\\x1b[22m/app\\x1b[0m'); });";
    await go(make('Serve', { 'server.js': js, 'package.json': { scripts: { start: 'npm run serve', serve: 'node server.js' } } })); ok('it is offered', runs()[0] === 'Run: npm run start', runs());
    click('Run: npm run start'); const up = await until(() => /^Web page: /.test(state().toast)); ok('its page opens once it is ready', up && /^Web page: http:\/\/localhost:\d+\/app$/.test(state().toast), [state().toast, con().text]);
    const n = con().runs.length, was = state().toast; app.toast('-'); click('Run: npm run start'); await until(() => state().toast === was, 3000); ok('again shows the page, without a second server', state().toast === was && con().runs.length === n, [state().toast, con().runs]);
    con('stop'); await until(() => !/^live|running/.test(JSON.stringify(con().runs.slice(-1))), 5000); await app.sleep(3500);
  });
  await step('a server that opens its own page', async () => {
    await go(make('Own', { 'server.js': "function openBrowser() {} console.log('http://localhost:1234/ ');", 'package.json': { scripts: { serve: 'node server.js' } } })); app.toast('-'); click('Run: npm run serve'); await until(() => /1234/.test(con().text)); await app.sleep(800); ok('is left to do so', state().toast === '-', state().toast);
  });
  await step('choosing', async () => {
    const p = make('Many', { 'a.js': "require('fs').writeFileSync('ran.txt', process.argv[2])", 'package.json': { scripts: { serve: 'node a.js serve', other: 'node a.js other', deploy: 'node a.js deploy' } } }), ran = async () => { await until(() => app.exists(p + '\\ran.txt')); await app.sleep(500); const t = app.exists(p + '\\ran.txt') ? app.readText(p + '\\ran.txt') : ''; app.writeText(p + '\\ran.txt', ''); return t; };
    const filled = async () => { await until(() => app.readText(p + '\\ran.txt')); await app.sleep(700); const t = app.readText(p + '\\ran.txt'); app.writeText(p + '\\ran.txt', ''); return t; };
    await go(p); app.test('pick', 'npm run other   \u2013   node a.js other'); click('Run other\u2026'); ok('runs what was picked', await ran() === 'other'); await app.sleep(550); ok('and remembers it', runs()[0] === 'Run: npm run other', runs());
    app.test('pick', 'npm run deploy   \u2013   node a.js deploy'); click('Run other\u2026'); ok('a deploy runs', await filled() === 'deploy'); await app.sleep(550); ok('but is never the default', runs()[0] === 'Run: npm run other', runs());
    app.test('pick', 'Go back to the guess'); click('Run other\u2026'); await app.sleep(100); ok('back to the guess', runs()[0] === 'Run: npm run serve', runs());
    app.test('pick', 'Custom command\u2026'); app.test('answer', 'node a.js "two words"'); click('Run other\u2026'); ok('a command of your own', await filled() === 'two words'); ok('is shown whole', runs()[0] === 'Run: node a.js "two words"', runs());
    app.test('pick', 'Custom command\u2026'); app.test('answer', 'node a.js first && node a.js "caf\u00e9 last"'); click('Run other\u2026'); await app.sleep(1500); ok('also with &&', await filled() === 'caf\u00e9 last'); app.test('pick', 'Go back to the guess'); click('Run other\u2026');
  });
  await step('outside Git', async () => {
    await go(D + '\\Loose'); app.test('answer', 'cmd /c echo loose'); app.test('command', 'Set the run command for this folder\u2026'); await until(() => /loose/.test(con().text)); await app.sleep(300); ok('a folder with a command of its own is offered', runs()[0] === 'Run: cmd /c echo loose', runs());
  });
  await step('scripts', async () => { await go(D + '\\Many', ['a.js']); ok('a script can be run in the console', names().includes('Run in console'), names()); });
  await step('the real menu', async () => { app.test('show', 1200, 800); await go(D + '\\A & B'); const m = app.test('right', ['list', 500, 400], ''); ok('is at the top of it', m[0].replace(/&&/g, '&') === 'Run: run & go.cmd' && m[1] === 'Run other\u2026', m); });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\projects.txt', lines.join('\n')); app.test('quit');
})();
