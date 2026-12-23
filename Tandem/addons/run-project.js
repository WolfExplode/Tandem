// Right-click a Git project, or a blank spot anywhere inside one, to run it. The entry names what it will run, worked out from
// launcher scripts, package.json, built programs and index.html. "Run other…" has the rest, and what you pick there is remembered.
const BAT = /^\.(bat|cmd|ps1)$/, NOT_APP = /[.-](old|new|bak)|setup|install|unins|crash|elevate|updater|helper/i, RISKY = /(^|[^a-z])(deploy|publish|upload)/i;
const GOOD = ['start', 'serve', 'dev', 'app'], BUILT = ['dist', 'build', 'out', 'bin', 'release', 'publish', 'target'], DULL = /^(obj|deps|_deps|resources|cmakefiles|incremental|node_modules|\..*)$/i;
const join = (a, b) => a.replace(/\\$/, '') + '\\' + b, leaf = (p) => p.slice(p.lastIndexOf('\\') + 1) || p, plain = (s) => s.toLowerCase().replace(/[^a-z0-9]/g, '');
const cut = (s, n) => s.length > n ? s.slice(0, n - 1) + '\u2026' : s, read = (p) => { try { return app.readText(p); } catch (e) { return ''; } }, list = (p) => { try { return app.list(p); } catch (e) { return []; } };

// ---------- which project ----------
const picks = app.store.get('picks', {});  // what you chose for a folder, by its path
const pick = (root, id) => { if (id) picks[root.toLowerCase()] = id; else delete picks[root.toLowerCase()]; app.store.set('picks', picks); seen = {}; };
const isProject = (dir) => !!picks[dir.toLowerCase()] || app.exists(join(dir, '.git'));
const rootOf = (dir) => {
  if (!/^([a-z]:|\\\\)/i.test(dir || '')) return '';
  for (let d = dir.replace(/\\$/, ''); d.length > 2; d = d.slice(0, Math.max(0, d.lastIndexOf('\\')))) if (isProject(d)) return d;
  return '';
};
const target = (items) => !items.length ? rootOf(app.pane.path) : items.length === 1 && items[0].isDir && isProject(items[0].path) ? items[0].path : '';

// ---------- what can be run ----------
// Programs in the folders where builds usually end up, the likeliest first.
const programs = (root, top) => {
  const name = plain(leaf(root)), found = [], until = Date.now() + 400;
  const look = (dir, rel, deep) => {
    if (Date.now() > until) return;
    const l = list(dir);
    for (const i of l) if (!i.isDir && i.ext === '.exe' && !NOT_APP.test(i.name)) found.push({ rel: rel + i.name, path: i.path, time: i.modified, stem: plain(i.name.slice(0, -4)) });
    if (deep) for (const i of l.filter(i => i.isDir && !DULL.test(i.name)).slice(0, 15)) look(i.path, rel + i.name + '\\', deep - 1);
  };
  for (const i of top) {
    if (!i.isDir) { if (i.ext === '.exe' && plain(i.name.slice(0, -4)) === name) found.push({ rel: i.name, path: i.path, time: i.modified, stem: name }); continue; }
    const n = i.name.toLowerCase();
    if (BUILT.includes(n)) look(i.path, i.name + '\\', n === 'bin' ? 2 : 1);
    else if (plain(n) === name) { look(i.path, i.name + '\\', 0); if (app.exists(join(i.path, 'bin'))) look(join(i.path, 'bin'), i.name + '\\bin\\', 2); }
  }
  const fit = (x) => (x.stem === name ? 8 : x.stem.startsWith(name) ? 4 : 0) + (/debug/i.test(x.rel) ? 0 : 2) + (/release|dist|publish/i.test(x.rel) ? 1 : 0);
  return found.sort((a, b) => fit(b) - fit(a) || b.time - a.time);
};
// What a package.json script comes down to, when it only calls another one.
const behind = (scripts, n) => { for (let i = 0; i < 4; i++) { const m = /^(?:npm|pnpm|yarn) (?:run )?([\w:.-]+)$/.exec(String(scripts[n]).trim()); if (!m || !scripts[m[1]]) break; n = m[1]; } return String(scripts[n]); };
const scan = (root) => {
  const top = list(root), file = (n) => top.some(i => !i.isDir && i.name.toLowerCase() === n), name = plain(leaf(root)), likely = [], rest = [];
  const add = (good, o) => (good ? likely : rest).push(o);
  let pkg = {}, plugin = {};
  if (file('package.json')) try { pkg = JSON.parse(read(join(root, 'package.json')).replace(/^\uFEFF/, '')) || {}; } catch (e) { }
  if (file('manifest.json')) try { plugin = JSON.parse(read(join(root, 'manifest.json')).replace(/^\uFEFF/, '')) || {}; } catch (e) { }
  const deps = Object.assign({}, pkg.dependencies, pkg.devDependencies), scripts = pkg.scripts || {};
  const inOther = !!(plugin.minAppVersion || plugin.manifest_version || deps['@modelcontextprotocol/sdk'] || /\bmcp\b/.test(pkg.name));  // Obsidian, a browser or an AI app starts these
  for (const i of top.filter(i => !i.isDir && BAT.test(i.ext))) {
    const stem = plain(i.name.slice(0, -4));
    add(!inOther && (stem === name || /^(run|start|launch|play|serve)/.test(stem)), { id: 'file:' + i.name, label: i.name, file: i.name });
  }
  const pm = file('pnpm-lock.yaml') ? 'pnpm' : file('yarn.lock') ? 'yarn' : file('bun.lock') || file('bun.lockb') ? 'bun' : 'npm';
  const all = Object.keys(scripts).filter(n => typeof scripts[n] === 'string');
  for (const n of GOOD.filter(n => all.includes(n)).concat(all.filter(n => !GOOD.includes(n)))) {
    const text = behind(scripts, n), builds = /esbuild|rollup|tsup|\btsc\b|webpack|--watch/.test(text) && !/vite|next|serve|electron/.test(text);
    add(!inOther && GOOD.includes(n) && !builds && !RISKY.test(text), {
      id: 'npm:' + n, label: pm + ' run ' + n, text, args: [pm, 'run', n], risky: RISKY.test(n) || RISKY.test(text), window: !!deps.electron,
      bare: !top.some(i => i.isDir && i.name === 'node_modules') && (Object.keys(pkg.dependencies || {}).length > 0 || (Object.keys(deps).length > 0 && !/^(node|python|py|npm|npx)\b/.test(text))), pm
    });
  }
  for (const x of programs(root, top)) add(!inOther, { id: 'file:' + x.rel, label: x.rel, file: x.rel, time: x.time });
  for (const i of top.filter(i => !i.isDir && /^\.html?$/.test(i.ext))) add(!inOther && (/^index\./i.test(i.name) || plain(i.name.replace(/\.html?$/i, '')) === name), { id: 'file:' + i.name, label: i.name, file: i.name });
  return { likely, rest: rest.sort((a, b) => !!a.risky - !!b.risky) };
};
const custom = (text) => ({ id: 'cmd:' + text, label: text, text, custom: true });
let seen = {};  // one right-click asks several times
const options = (root) => {
  let s = seen[root];
  if (!s || Date.now() - s.at > 500) {
    s = scan(root); s.at = Date.now();
    const id = picks[root.toLowerCase()];
    s.chosen = !id ? null : id.startsWith('cmd:') ? custom(id.slice(4)) : s.likely.concat(s.rest).filter(o => o.id === id)[0] || null;
    s.now = s.chosen || s.likely[0] || null;
    seen = { [root]: s };
  }
  return s;
};

// ---------- running ----------
const live = {};
// The address a server prints when it is ready, once all of it has arrived.
const address = (raw, ended) => {
  const t = raw.replace(/\x1b\][^\x07\x1b]*(\x07|\x1b\\)/g, '').replace(/\x1b\[[\d;?]*m/g, '').replace(/\x1b\[[\d;?]*[A-Za-z]/g, ' ');
  const m = /https?:\/\/(localhost|127\.0\.0\.1|\[::1?\]|0\.0\.0\.0)(:\d+)?(\/[^\s"'<>)\x1b]*)?/i.exec(t);
  return m && (ended || m.index + m[0].length < t.length) ? m[0].replace(/[.,;]+$/, '').replace(/0\.0\.0\.0|\[::\]/, 'localhost') : '';
};
// Whether it shows its own page or window, so that a second one isn't opened.
const opensItself = (root, o) => {
  if (o.window || /electron|--open\b/.test(o.text)) return true;
  const m = /\b(?:node|python|py|tsx|bun)(?:\s+-\S+)*\s+"?([^\s"]+\.(?:[mc]?[jt]s|pyw?))/.exec(o.text);
  return !!m && /openBrowser|xdg-open|webbrowser|(?:from|require\()\s*['"]open['"]/.test(read(join(root, m[1].replace(/\//g, '\\'))));
};
const words = (t) => (t.match(/(?:"[^"]*"|[^\s"])+/g) || []).map(x => x.replace(/"/g, ''));
const inConsole = async (root, o, args) => {
  const key = root.toLowerCase() + '|' + o.id, quiet = !o.text || opensItself(root, o);
  if (live[key]) { if (live[key].url) app.open(live[key].url); else app.toast('It is already running. Ctrl+J shows it.'); return; }
  const me = live[key] = { url: '' };
  let raw = '';
  const found = (ended) => { const url = me.url || live[key] !== me ? '' : address(raw, ended); if (url) { me.url = url; app.open(url); } };
  const heard = (t) => { raw = (raw + t).slice(-6000); found(false); if (!me.url) app.sleep(500).then(() => found(true)); return !!me.url; };
  try {
    const r = await app.run(args, { cwd: root, title: leaf(root) + (o.id.startsWith('npm:') ? ' ' + o.id.slice(4) : ''), show: /^(pythonw|pyw|javaw)(\.exe)?$/i.test(leaf(args[0])) ? 'app' : 'console', heard: quiet ? undefined : heard });
    if (r.code && !r.stopped && /EADDRINUSE|address already in use|WinError 10048/i.test(r.output)) app.toast('Its port is taken. It may already be running somewhere else.');
  } catch (e) { app.toast(String(e.message || e)); } finally { delete live[key]; }
};
const start = async (root, o) => {
  if (o.risky && !app.confirm('Run "' + o.label + '" in ' + leaf(root) + '?\n\n' + cut(o.text, 300) + '\n\nIt looks like it puts something online.')) return;
  if (o.custom) {
    if (/[|&<>%]/.test(o.text)) {  // needs a shell
      const f = join(app.env('TEMP'), 'tandem-run-' + Math.random().toString(36).slice(2, 8) + '.cmd');
      app.writeText(f, '@echo off\r\nchcp 65001 >nul\r\n' + o.text + '\r\n');
      try { await inConsole(root, o, [f]); } finally { app.exec(['cmd', '/c', 'del', '/q', f]); }
      return;
    }
    const args = words(o.text), own = args[0].replace(/\//g, '\\');
    if (!/^([a-z]:|\\)/i.test(own) && app.exists(join(root, own))) args[0] = join(root, own);
    if (args.length === 1 && /\.(exe|html?|lnk)$/i.test(args[0])) return app.open(args[0], { cwd: root });
    if (/\.ps1$/i.test(args[0])) args.unshift('powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File');
    return inConsole(root, o, args);
  }
  if (o.file) {
    const path = join(root, o.file);
    if (/\.ps1$/i.test(path)) return inConsole(root, o, ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path]);
    if (/\.(bat|cmd)$/i.test(path)) return inConsole(root, o, [path]);
    app.open(path, { cwd: root });
    if (o.time) {
      const r = await app.exec(['git', 'log', '-1', '--format=%ct', '--', '.', ':(exclude)*.md'], { cwd: root });
      if (!r.code && +r.output * 1000 > o.time + 60000) app.toast(leaf(path) + ' was built before the last commit, so it may be out of date');
    }
    return;
  }
  if (o.bare && !app.store.get('bare:' + root.toLowerCase(), false)) {
    const n = app.choose(['Install its packages first (' + o.pm + ' install)', 'Run without installing']);
    if (n < 0) return;
    if (n === 1) app.store.set('bare:' + root.toLowerCase(), true);
    else if ((await app.run([o.pm, 'install'], { cwd: root, title: leaf(root) + ' install' })).code) return app.toast('The packages couldn\'t be installed');
  }
  return inConsole(root, o, o.args);
};
const setCommand = (root) => {
  const s = options(root), t = app.ask('Command that runs ' + leaf(root), s.chosen && s.chosen.custom ? s.chosen.text : '');
  if (t === null || !t.trim()) return;
  pick(root, 'cmd:' + t.trim());
  return start(root, custom(t.trim()));
};
const other = (root) => {
  const s = options(root), row = (o) => o && ({ label: cut(o.label + (o.text && !o.custom ? '   \u2013   ' + o.text : ''), 90).replace(/[\t\r\n]/g, ' ').replace(/&/g, '&&'), dot: !!s.now && s.now.id === o.id });
  const l = (s.chosen && s.chosen.custom ? [s.chosen] : []).concat(s.likely), rows = l.concat(l.length && s.rest.length ? [null] : [], s.rest);
  const n = app.choose(rows.map(o => row(o) || '').concat(rows.length ? [''] : [], ['Custom command\u2026'], s.chosen ? ['Go back to the guess'] : []));
  if (n < 0) return;
  if (n < rows.length) { if (!rows[n].risky) pick(root, rows[n].id); return start(root, rows[n]); }
  if (n === rows.length + (rows.length ? 1 : 0)) return setCommand(root);
  pick(root, '');
};

// ---------- menus ----------
let offered = null;  // what the entry said when the menu opened, whatever has changed since
app.menu({
  label: (items) => { const root = target(items), o = root && options(root).now; offered = o ? { root, o } : null; return o ? 'Run: ' + cut(o.label, 100) : ''; },
  run: () => offered && start(offered.root, offered.o)
});
app.menu({ label: 'Run other\u2026', when: (items) => { const root = target(items); return !!root && !!options(root).now; }, run: (items) => other(target(items)) });
const here = (f) => () => { const root = rootOf(app.pane.path); return root ? f(root) : app.toast('This folder isn\'t in a Git project. "Set the run command" works anywhere.'); };
app.command({ title: 'Run this project', group: 'Run', run: here(root => { const o = options(root).now; return o ? start(root, o) : other(root); }) });
app.command({ title: 'Run this project another way\u2026', group: 'Run', run: here(other) });
app.command({ title: 'Set the run command for this folder\u2026', group: 'Run', run: () => app.pane.path ? setCommand(rootOf(app.pane.path) || app.pane.path.replace(/\\$/, '')) : app.toast('Open a folder first') });
