// Git: colored names for changed files, the branch in the status bar, and a Git tab for commits, branches, history and GitHub.
// In a folder that holds repositories the tab lists them all, with what needs doing in each.
// It runs the git program you have installed, and GitHub's gh for pull requests, publishing and cloning. Without gh those are left out.
const MOD = '#E0A458', NEW = '#7CC576', DEL = '#E57373', GRAY = '#8C939D';
const TINT = { M: MOD, A: NEW, D: DEL, R: MOD, U: DEL };
const ICON = { down: '\uE70D', more: '\uE712', stash: '\uE7B8', remote: '\uE753', pr: '\uE8F2', tick: '\uE73E' };
const TEMP = app.env('TEMP') + '\\tandem-git-' + Math.random().toString(36).slice(2, 8), EMPTY = '4b825dc642cb6eb9a060e54bf8d69288fbee4904';
const COMMON = { GIT_TERMINAL_PROMPT: '0', GIT_EDITOR: 'true', GIT_MERGE_AUTOEDIT: 'no', GIT_LITERAL_PATHSPECS: '1', SSH_ASKPASS_REQUIRE: 'never' };
const PAGE = 200, MOST_ROWS = 4000;
const plural = (n, one, many) => n + ' ' + (n === 1 ? one : many || one + 's'), win = (p) => p.replace(/\//g, '\\'), leaf = (p) => p.slice(Math.max(p.lastIndexOf('/'), p.lastIndexOf('\\')) + 1);
const first = (t) => (t.split(/\r?\n/).filter(x => x.trim() && !/^hint:/.test(x))[0] || '').replace(/^(fatal|error): /, '');
const text = (bytes) => { if (!/[\x80-\xff]/.test(bytes)) return bytes; try { return decodeURIComponent(escape(bytes)); } catch (e) { return bytes; } };
const when = (secs) => {
  const d = new Date(secs * 1000), n = new Date(), mins = (n - d) / 60000, two = (x) => ('0' + x).slice(-2), at = two(d.getHours()) + ':' + two(d.getMinutes());
  if (mins < 1) return 'now';
  if (mins < 60) return Math.floor(mins) + ' min ago';
  if (d.toDateString() === n.toDateString()) return at;
  return d.getFullYear() + '-' + two(d.getMonth() + 1) + '-' + two(d.getDate()) + (n - d < 6048e5 ? ' ' + at : '');
};
// A menu from [label, what it does, options] entries. '' is a line, and anything false is left out.
const menu = async (list, at) => {
  const l = list.filter(x => x || x === '').filter((x, i, a) => x !== '' || (i && a[i - 1] !== '' && i < a.length - 1));
  if (!l.length) return;
  const n = app.choose(l.map(x => x === '' ? '' : Object.assign({ label: x[0].replace(/&/g, '&&') }, x[2])), at ? { at } : undefined);
  if (n >= 0 && l[n]) await l[n][1]();
};

// ---------- repositories ----------
const repos = {}, roots = {};
let P = null, cur = null, mode = 'changes', shares = app.store.get('shares', {}), opts = app.store.get('options', { fetch: true });
const saveOpts = () => app.store.set('options', opts);
// The repository a folder is in, by looking for .git in it and above it. The answer is remembered until something changes.
const rootOf = (dir) => {
  if (!dir || !/^([a-z]:|\\\\)/i.test(dir)) return '';
  if (roots[dir] !== undefined) return roots[dir];
  let d = dir, r = '';
  while (d.length > 2) { if (app.exists(d + (d.slice(-1) === '\\' ? '' : '\\') + '.git')) { r = d; break; } const i = d.lastIndexOf('\\'); if (i < 2 || (i === 2 && d.length === 3)) break; d = i === 2 ? d.slice(0, 3) : d.slice(0, i); }
  return roots[dir] = r;
};
const repoOf = (dir) => { const root = rootOf(dir); return root ? repoAt(root) : null; };
const repoAt = (root) => {
  return repos[root.toLowerCase()] || (repos[root.toLowerCase()] = { root, files: [], off: {}, draft: { summary: '', desc: '', amend: false }, head: {}, sig: null, stashes: [], remotes: {}, log: [], query: '' });
};
const at = (r, p) => r.root + (r.root.slice(-1) === '\\' ? '' : '\\') + win(p);
const within = (r, full) => full.slice(r.root.length).replace(/^\\/, '').replace(/\\/g, '/');
const run = (r, args, o) => {
  o = o || {};
  return app.exec(['git', '-c', 'core.quotepath=off', '-c', 'color.ui=false'].concat(args), { cwd: r ? r.root : o.cwd, env: Object.assign({}, COMMON, o.env), input: o.input, bytes: o.bytes, saveTo: o.saveTo });
};
const look = (r, args, o) => run(r, args, Object.assign({}, o, { env: Object.assign({ GIT_OPTIONAL_LOCKS: '0' }, o && o.env) }));  // only reads, and doesn't touch .git
class Problem extends Error { constructor(title, out) { super(title); this.title = title; this.out = out; } }
const must = async (r, title, args, o) => { const x = await run(r, args, o); if (x.code) throw new Problem(title, (x.error + '\n' + (o && o.bytes ? '' : x.output)).trim()); return x.output; };

// One thing at a time in each repository. What went wrong is shown in full.
const work = async (r, saying, f) => {
  if (r.busy) { app.toast('Git is still busy: ' + r.busy); return false; }
  r.busy = saying; r.said = ''; if (shownKey === 'trouble') shownKey = ''; say();
  let ok = false;
  try { await f(); ok = true; r.failed = null; } catch (e) {
    r.busy = null;
    if (!(e instanceof Problem)) e = new Problem('Something went wrong', String(e && e.message || e));
    trouble(r, e);
  }
  try { await refresh(r, true); } finally { r.busy = null; }  // nothing else starts until the new state is known
  say();
  return ok;
};
const trouble = (r, e) => {
  r.lastTrouble = e.title + '\n' + e.out;
  app.toast(e.title + (e.out ? ': ' + first(e.out) : ''));
  if (/user\.email|tell me who you are|empty ident/i.test(e.out)) { settings(r); return; }
  if (!P || (cur !== r && (cur || !P.picked('repos').includes(r.root)))) return;
  shownKey = 'trouble';
  const more = /local changes.*overwritten|would be overwritten|commit your changes or stash/i.test(e.out) ? ['', 'Commit or stash your changes first, then try again.'] : /non-fast-forward|fetch first|\[rejected\]/i.test(e.out) ? ['', 'There are newer commits on the remote. Pull first, then push again.'] : /terminal prompts disabled|could not read Username|Permission denied \(publickey/i.test(e.out) ? ['', 'Git couldn\'t sign in. Choose "Run git in the console" in the \u2026 menu to sign in by hand.'] : [];
  P.view('diff', { top: true, pictures: [], rows: [{ id: 't', kind: 'title', text: e.title, color: DEL }].concat(e.out.split(/\r?\n/).concat(more).map((x, i) => ({ id: 'e' + i, kind: 'note', text: x }))) });
};

// ---------- reading the state ----------
const parseStatus = (out) => {
  const s = { files: [], branch: '', oid: '', upstream: '', ahead: 0, behind: 0, stash: 0 }, by = {}, z = out.split('\0');
  for (let i = 0; i < z.length; i++) {
    const l = z[i];
    if (l[0] === '#') {
      const w = l.split(' ');
      if (w[1] === 'branch.oid') s.oid = w[2] === '(initial)' ? '' : w[2];
      else if (w[1] === 'branch.head') s.branch = l.slice(14) === '(detached)' ? '' : l.slice(14);
      else if (w[1] === 'branch.upstream') s.upstream = l.slice(18);
      else if (w[1] === 'branch.ab') { s.ahead = +w[2].slice(1); s.behind = +w[3].slice(1); s.ab = true; }
      else if (w[1] === 'stash') s.stash = +w[2];
      continue;
    }
    let f = null;
    const cut = (n) => { let k = 0; while (n--) k = l.indexOf(' ', k) + 1; return l.slice(k); };
    if (l[0] === '1') { const x = l[2], y = l[3]; if (x === 'A' && y === 'D') continue; f = { path: cut(8), kind: y === 'D' || x === 'D' ? 'D' : x === 'A' ? 'A' : 'M', sub: l[5] === 'S' }; }
    else if (l[0] === '2') f = { path: cut(9), from: z[++i], kind: l[3] === 'D' ? 'D' : 'R' };
    else if (l[0] === 'u') f = { path: cut(10), kind: 'U', xy: l.slice(2, 4) };
    else if (l[0] === '?') f = { path: l.slice(2), kind: 'A', loose: true };
    if (!f) continue;
    if (f.path.slice(-1) === '/') continue;  // another repository inside this one
    if (by[f.path]) { by[f.path].kind = 'M'; continue; }  // deleted for git, yet there again
    by[f.path] = f; s.files.push(f);
  }
  s.gone = !!s.upstream && !s.ab;
  s.files.sort((a, b) => (b.kind === 'U') - (a.kind === 'U') || (a.path.toLowerCase() < b.path.toLowerCase() ? -1 : 1));
  return s;
};
const OPS = [['rebase-merge', 'rebase', 'Rebase'], ['rebase-apply', 'rebase', 'Rebase'], ['MERGE_HEAD', 'merge', 'Merge'], ['CHERRY_PICK_HEAD', 'cherry-pick', 'Cherry-pick'], ['REVERT_HEAD', 'revert', 'Revert']];
const refresh = async (r, now) => {
  if (r.reading) { r.again = true; if (now) r.all = true; return r.reading; }
  r.missed = false;
  return r.reading = (async () => {
    try {
      do {
        r.again = false;
        if (r.all) now = true;
        r.all = false;
        if (!r.git) {
          const x = await look(r, ['rev-parse', '--absolute-git-dir', '--git-common-dir']);
          if (x.code) { r.error = x.error.trim() || 'git could not read this repository'; r.files = []; break; }
          const l = x.output.trim().split(/\r?\n/).map(win);
          r.git = l[0]; r.common = /^([a-z]:|\\\\)/i.test(l[1]) ? l[1] : l[0]; r.error = '';
        }
        const x = await look(r, ['status', '--porcelain=v2', '-z', '--branch', '--untracked-files=all', '--show-stash']);
        if (x.code) { r.error = x.error.trim(); r.git = null; r.files = []; break; }
        r.error = '';
        const s = parseStatus(x.output), op = OPS.filter(o => app.exists(r.git + '\\' + o[0]))[0] || null;
        r.head = s; r.files = s.files; r.op = op;
        const sig = x.output + (op ? op[1] : '');
        if (r.stashes.length !== s.stash || now) r.stashes = s.stash ? (await look(r, ['stash', 'list', '--format=%H%x00%at%x00%gs'])).output.split('\n').filter(x => x).map(x => { const w = x.split('\0'), m = /Tandem: left on (.*)$/.exec(w[2]); return { id: w[0], at: +w[1], text: m ? 'Changes left on ' + m[1] : w[2].replace(/^(WIP on|On) /, ''), on: m ? m[1] : '' }; }) : [];
        if (now || !r.known) await config(r);
        r.changed = sig !== r.sig; r.sig = sig;
        if (listed(r) && r.lastOf !== s.oid) { r.last = s.oid ? (await readLog(r, ['HEAD'], 0, 1))[0] : null; r.lastOf = s.oid; }
        Object.keys(r.off).forEach(k => { if (!s.files.some(f => f.path === k)) delete r.off[k]; });
        if (r === cur) { if (r.changed || now) draw(r); else reload(r); }
        if (r.changed || now) { mark(); app.refreshStatus(); }
      } while (r.again);
    } finally { r.reading = null; if (listed(r)) drawSoon(); }
  })();
};
const config = async (r) => {
  r.known = true;
  const c = {}, x = await look(r, ['config', '--list', '-z']);
  x.output.split('\0').forEach(l => { const i = l.indexOf('\n'); if (i > 0) c[l.slice(0, i)] = l.slice(i + 1); });
  r.config = c; r.remotes = {};
  Object.keys(c).forEach(k => { const m = /^remote\.(.+)\.url$/.exec(k); if (m) r.remotes[m[1]] = c[k]; });
  const b = r.head.branch;
  r.remote = b && r.remotes[c['branch.' + b + '.remote']] ? c['branch.' + b + '.remote'] : r.remotes.origin ? 'origin' : Object.keys(r.remotes)[0] || '';
  const m = /^(?:https?:\/\/(?:[^@\/]*@)?|ssh:\/\/(?:[^@\/]*@)?|[^@\/]+@)([^\/:]+)(?::\d+)?[:\/](.+?)(?:\.git)?\/?$/.exec(r.remotes[r.remote] || '');
  r.web = m ? { host: m[1], name: m[2], url: 'https://' + m[1] + '/' + m[2] } : null;
  const h = r.remote ? await look(r, ['symbolic-ref', '--short', '-q', 'refs/remotes/' + r.remote + '/HEAD']) : { output: '' };
  r.main = h.output.trim().slice(r.remote.length + 1) || c['init.defaultbranch'] || 'main';
};
const onGitHub = (r) => hub && r.web && /github/i.test(r.web.host);
const canTick = (r) => !r.op;
const ticked = (r) => r.files.filter(f => r.off[f.path] !== true);
const branchName = (r) => r.head.branch || (r.head.oid ? r.head.oid.slice(0, 7) : 'no commits');

// ---------- the panes ----------
const here = () => P ? P.folder : app.pane.path;  // the folder the tab is about: the active one, or the last one used in its tab group
const seen = () => [app.pane.path].concat(app.other.shown ? [app.other.path] : [], here() === app.pane.path ? [] : [here()]);
const mark = () => {
  const m = {};
  let n = 0;
  seen().map(repoOf).filter((r, i, a) => r && a.indexOf(r) === i).forEach(r => r.files.forEach(f => {
    if (n++ > 20000) return;
    m[at(r, f.path)] = { color: TINT[f.kind] };
    for (let d = f.path, i; (i = d.lastIndexOf('/')) > 0;) { d = d.slice(0, i); const k = at(r, d); if (m[k]) break; m[k] = { icon: '\u2022' }; }
  }));
  if (scan && seen().includes(scan.dir)) scan.list.filter(r => r.files.length).forEach(r => { for (let d = r.root; d.length > scan.dir.length && !m[d]; d = d.slice(0, d.lastIndexOf('\\'))) m[d] = { icon: '\u2022' }; });
  app.marks(m);
};
app.status((dir) => {
  const r = repoOf(dir);
  if (!r && scan && scan.dir === dir && scan.list.length && !scan.looking) { const n = scan.list.filter(x => x.files.length).length; return { text: plural(scan.list.length, 'repository', 'repositories') + (n ? '  ' + n + ' with changes' : ''), tip: 'Open Git (Ctrl+Shift+G)' }; }
  if (!r || (!r.sig && !r.error)) return '';
  if (r.error) return { text: 'Git: can\'t read', tip: r.error };
  const h = r.head, n = r.files.length, bad = r.files.filter(f => f.kind === 'U').length;
  return { text: branchName(r) + (h.behind ? ' \u2193' + h.behind : '') + (h.ahead ? ' \u2191' + h.ahead : '') + (r.op ? '  ' + r.op[2].toLowerCase() : '') + (bad ? '  ' + plural(bad, 'conflict') : n ? '  ' + n + ' changed' : ''), tip: 'Open Git (Ctrl+Shift+G)' };
}, { click: () => open() });
let turn = 0;
const visit = async () => {
  const mine = ++turn;
  await app.sleep(60);
  if (mine !== turn) return;
  const list = seen().map(repoOf).filter((r, i, a) => r && a.indexOf(r) === i);
  if (P) follow();
  guard();
  if (scan) scan.list.filter(r => r.missed && !list.includes(r)).forEach(r => { if (listed(r)) refresh(r).catch(e => app.log(String(e))); });
  for (const r of list) await refresh(r);
  mark(); app.refreshStatus();
};
// Keeps an eye on the repositories in the panes, and on the listed ones while their list is in use.
const guard = () => {
  const l = seen().map(repoOf).filter(r => r), all = P && scan && scan.dir === here();
  if (all) scan.list.forEach(r => l.push(r)); else if (scan) scan.stale = true;
  app.watch(l.map(r => r.root).filter((x, i, a) => a.indexOf(x) === i), (path) => {
    const r = repos[path.toLowerCase()];
    if (!r) return;
    if (!app.showing) r.missed = true; else if (r.busy) r.again = true; else refresh(r).catch(e => app.log(String(e)));
  });
};
const forget = () => Object.keys(roots).forEach(k => delete roots[k]);
app.on('navigate', () => { visit(); });
app.on('active', () => { visit(); });
app.on('start', () => { visit(); });
app.on('focus', () => { forget(); visit(); });
app.on('moved', () => { forget(); });

// ---------- the Git tab ----------
const VIEWS = { changes: ['files', 'diff'], history: ['log', 'inside', 'diff'], branches: ['branches', 'log', 'diff'], repos: ['repos', 'diff'] };
const BOXES = ['summary', 'desc', 'amend', 'commit', 'undo'];
let shownKey = '', token = 0, whole = false, blind = false;
const setMode = (m) => {
  mode = m;
  if (!P) return;
  const on = VIEWS[cur ? m : 'repos'];
  P.show(['repos', 'files', 'log', 'inside', 'branches', 'diff'].filter(v => !on.includes(v)), false);
  P.show(on, true);
  P.show(BOXES.filter(b => b !== 'undo'), m === 'changes' && !!cur);
  P.show(['search'], m === 'history' && !!cur); P.show(['find'], m === 'branches' && !!cur); P.show(['seek'], !cur);
  ['changes', 'history', 'branches'].forEach(k => P.look(k === 'branches' ? 'branch' : k, { on: k === m }));
  if (cur) draw(cur);
};
const open = (m) => {
  if (P) { P.front(); follow(); if (m) setMode(m); return; }
  const share = (k, d) => shares[k] || d;
  P = app.panel({
    title: 'Git', height: 380, icon: '\uE943',
    fields: [
      { key: 'all', type: 'button', at: 'left', value: 'All repositories', plain: true, hidden: true },
      { key: 'branch', type: 'button', at: 'left', value: 'Branches', plain: true }, { key: 'changes', type: 'button', at: 'left', value: 'Changes', plain: true }, { key: 'history', type: 'button', at: 'left', value: 'History', plain: true },
      { key: 'start', type: 'button', at: 'left', value: 'Create a repository here', hidden: true }, { key: 'clone', type: 'button', at: 'left', value: 'Clone a repository', hidden: true },
      { key: 'abort', type: 'button', at: 'right', value: 'Abort', hidden: true }, { key: 'go', type: 'button', at: 'right', value: 'Continue', main: true, hidden: true },
      { key: 'pulls', type: 'button', at: 'right', value: 'Pull', main: true, hidden: true }, { key: 'sync', type: 'button', at: 'right', value: 'Fetch' }, { key: 'more', type: 'button', at: 'right', value: ICON.more },
      { key: 'seek', at: 'over:repos', hint: 'Find a repository', value: seek, hidden: true }, { key: 'find', at: 'over:branches', hint: 'Find a branch', hidden: true }, { key: 'search', at: 'over:log', hint: 'Search messages, or author:name, path:folder/file', hidden: true },
      { key: 'summary', at: 'under:files', hint: 'Summary' }, { key: 'desc', type: 'area', at: 'under:files', hint: 'Description' },
      { key: 'amend', type: 'check', label: 'Change the last commit instead', at: 'under:files' }, { key: 'commit', type: 'button', at: 'under:files', value: 'Commit' },
      { key: 'undo', type: 'button', at: 'under:files', value: 'Undo', hidden: true }
    ],
    views: [
      { key: 'repos', share: share('repos', 1.4), paths: true, hidden: true }, { key: 'files', share: share('files', 1), paths: true }, { key: 'branches', share: share('branches', 1), many: false, hidden: true }, { key: 'log', share: share('log', 1.3), hidden: true },
      { key: 'inside', share: share('inside', .7), paths: true, hidden: true }, { key: 'diff', share: share('diff', 1.8), code: true }
    ],
    change: (v) => typed(v), cell: (k) => pressed(k), view: (what, k, ids, more) => acted(what, k, ids, more),
    close: () => { if (cur) keep(cur); P = null; cur = null; shownKey = ''; stay = null; guard(); }
  });
  mode = m || 'changes'; cur = undefined;
  follow();
  setMode(mode);
  guard();
};
app.command({ title: 'Git', key: 'Ctrl+Shift+G', group: 'Git', run: () => open() });
// The tab is about the repository of the folder in use, or one opened from the list. Elsewhere it lists the repositories inside the folder.
const target = () => stay && stay.dir === here() ? stay.r : repoOf(here());
const follow = () => {
  if (!P) return;
  if (stay && stay.dir !== here()) stay = null;
  const r = target(), was = cur;
  P.show(['all'], !!r && !!stay && !rootOf(here()));
  if (!r) lookFor(here()).catch(e => app.log(String(e)));
  if (r === cur) { if (!r) drawRepos(); return; }
  if (cur) keep(cur);
  cur = r; shownKey = ''; token++; shown = null;
  P.show(['branch', 'changes', 'history'], !!r); P.show(['go', 'abort', 'undo', 'pulls'], false);
  if (!r) { setMode(mode); P.view('repos', { rows: [], pick: [] }); drawRepos(was && was.root); showRepo(); return; }
  P.show(['sync'], true); P.show(['start', 'clone'], false);
  P.set('summary', r.draft.summary); P.set('desc', r.draft.desc); P.set('amend', r.draft.amend); P.set('search', r.query || '');
  ['log', 'inside', 'branches', 'diff'].forEach(k => P.view(k, { rows: [], pictures: [], empty: '' }));
  r.log = []; r.logHead = '';
  setMode(mode);
  if (!r.sig) refresh(r);
};
const keep = (r) => { const v = P && P.values; if (v && v.summary !== undefined) r.draft = { summary: v.summary, desc: v.desc, amend: v.amend, was: r.draft.was }; };
const say = () => {
  if (!P) return;
  if (!cur) { drawRepos(); return; }
  const r = cur, bad = r.files.filter(f => f.kind === 'U' && hasMarkers(r, f)).length;
  const note = r.busy ? r.busy + '\u2026' : r.error ? first(r.error) : r.op ? r.op[2] + ' in progress' + (bad ? ': ' + plural(bad, 'file') + ' to resolve' : ', ready to go on') : r.head.gone ? 'The remote branch is gone' : r.said || '';
  P.status(stay ? leaf(r.root) + (note ? ':  ' + note : '') : note);
  P.show(['go', 'abort'], !!r.op); P.show(['sync'], !r.op);
  if (r.op) P.look('go', { label: r.op[1] === 'merge' ? 'Finish the merge' : 'Continue', main: !bad });
  const s = syncOf(r);
  P.look('sync', { label: s.label, main: s.main });
};
const draw = (r) => {
  if (!P || r !== cur) return;
  P.look('branch', { label: branchName(r) + ' ' + ICON.down });
  P.look('changes', { label: 'Changes' + (r.files.length ? ' ' + r.files.length : '') });
  say();
  if (mode === 'changes') { drawFiles(r); drawCommit(r); }
  else P.show(['undo'], false);
  if (mode === 'history') drawLog(r);
  if (mode === 'branches') drawBranches(r);
};
const drawFiles = (r) => {
  const rows = r.files.slice(0, 5000).map(f => {
    const o = r.off[f.path], solved = f.kind === 'U' && !hasMarkers(r, f);
    return { id: f.path, text: f.path, tick: canTick(r) ? (o === true ? 0 : o ? 2 : 1) : null, side: f.kind === 'U' ? (solved ? 'Resolved' : 'Conflict') : f.kind === 'M' ? 'M' : f.kind === 'A' ? 'A' : f.kind, sideColor: solved ? NEW : TINT[f.kind] };
  });
  r.stashes.filter(s => s.on && s.on === r.head.branch).forEach(s => rows.push({ id: 'stash:' + s.id, text: 'Stashed changes', icon: ICON.stash, side: when(s.at) }));
  const had = P.picked('files'), still = had.filter(id => rows.some(x => x.id === id));
  P.view('files', { rows, empty: r.error || (r.sig === null ? 'Reading\u2026' : 'No changes'), pick: still.length ? undefined : rows.length ? [rows[0].id] : [] });
  if (r.error && /dubious ownership/.test(r.error)) P.view('files', { rows: [{ id: 'trust', text: 'Another account owns this folder. Double-click to trust it' }] });
  if (shownKey !== 'trouble') showFile(r);
};
const hasMarkers = (r, f) => { try { return /^<{7} /m.test(app.readText(at(r, f.path))); } catch (e) { return !/^(DU|UD|DD)$/.test(f.xy) ? false : true; } };
const guess = (r) => { const t = ticked(r); return t.length === 1 && !r.draft.amend ? { M: 'Update ', A: 'Create ', D: 'Delete ', R: 'Rename ', U: 'Update ' }[t[0].kind] + leaf(t[0].path) : ''; };
const drawCommit = (r) => {
  const v = P.values, n = ticked(r).length, amend = v.amend && r.head.oid;
  P.show(['summary', 'desc'], !r.op || r.op[1] === 'merge'); P.show(['amend'], !r.op && !!r.head.oid); P.show(['commit'], !r.op);
  P.look('commit', { label: amend ? 'Change the last commit' + (n ? ' with ' + plural(n, 'file') : '') : 'Commit ' + (n ? plural(n, 'file') : '') + (r.head.branch ? ' to ' + r.head.branch : ''), main: !!((n && ((v.summary || '').trim() || guess(r))) || amend), off: !n && !amend });
  P.show(['undo'], mode === 'changes' && !!r.justDid && r.justDid.oid === r.head.oid && !r.op);
  if (r.justDid) P.look('undo', { label: 'Undo "' + r.justDid.subject.slice(0, 40) + '"' });
};
const typed = (v) => {
  const r = cur;
  if (v.seek !== undefined && v.seek !== seek) { seek = v.seek; drawRepos(); }
  if (!r) return;
  if (v.amend !== r.draft.amend && mode === 'changes') { amendTo(r, v.amend); return; }
  r.draft.summary = v.summary; r.draft.desc = v.desc;
  if (mode === 'changes') drawCommit(r);
  if (mode === 'branches' && v.find !== r.find) { r.find = v.find; branchRows(r); }
  if (mode === 'history' && v.search !== r.query) { r.query = v.search; r.log = []; r.logHead = ''; drawLog(r); }
};
const amendTo = async (r, on) => {
  if (on && r.head.oid) {
    const m = (await look(r, ['log', '-1', '--format=%B'])).output.replace(/\s+$/, ''), i = m.indexOf('\n');
    r.draft = { amend: true, was: [P.values.summary, P.values.desc], summary: i < 0 ? m : m.slice(0, i), desc: i < 0 ? '' : m.slice(i).trim() };
  } else { const w = r.draft.was || ['', '']; r.draft = { amend: false, summary: w[0], desc: w[1] }; }
  if (r !== cur) return;
  P.set('amend', r.draft.amend); P.set('summary', r.draft.summary); P.set('desc', r.draft.desc);
  drawCommit(r);
};
const clearDraft = (r) => { r.draft = { summary: '', desc: '', amend: false }; if (r === cur && P) { P.set('summary', ''); P.set('desc', ''); P.set('amend', false); } };

// ---------- diffs ----------
// Works on bytes, one per character, so that a patch made from some of the lines matches the file whatever its encoding.
const parseDiff = (raw) => {
  const files = [], lines = raw.split('\n');
  let f = null, h = null, a = 0, b = 0, seenKeys = {};
  if (lines[lines.length - 1] === '') lines.pop();
  lines.forEach(l => {
    if (/^diff --git /.test(l)) { f = { head: [l], hunks: [], path: '' }; files.push(f); h = null; seenKeys = {}; return; }
    if (!f) return;
    const m = !h || (h.left <= 0 && h.right <= 0) ? /^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@(.*)$/.exec(l) : null;
    if (m) { a = +m[1]; b = +m[3]; h = { a, b, left: m[2] === undefined ? 1 : +m[2], right: m[4] === undefined ? 1 : +m[4], title: m[5], lines: [] }; f.hunks.push(h); return; }
    if (!h) { f.head.push(l); if (/^\+\+\+ /.test(l) || /^--- /.test(l) && !f.path) { const p = l.slice(4).replace(/\t$/, ''); if (p !== '/dev/null') f.path = p.replace(/^"?[ab]\//, '').replace(/"$/, ''); } if (/^Binary files|^GIT binary/.test(l)) f.binary = true; return; }
    if (l[0] === '\\') { if (h.lines.length) h.lines[h.lines.length - 1].bare = true; return; }
    const t = l[0], x = { t, s: l.slice(1) };
    if (t === '+') { x.b = b++; h.right--; } else if (t === '-') { x.a = a++; h.left--; } else { x.a = a++; x.b = b++; h.left--; h.right--; }
    if (t === '+' || t === '-') { const k = t + x.s; seenKeys[k] = (seenKeys[k] || 0) + 1; x.key = k + '#' + seenKeys[k]; }
    h.lines.push(x);
  });
  return files;
};
const face = (s) => text(s).replace(/\r$/, '').replace(/\t/g, '    ').slice(0, 2000);
// off: true, false or null for no ticks, or the keys that are left out.
const diffRows = (files, off, named, all) => {
  const rows = [];
  let n = 0;
  files.forEach((f, fi) => {
    if (named) rows.push({ id: 'f' + fi, kind: 'title', text: text(f.path || f.head[0].replace(/^diff --git a\/.* b\//, '')) });
    f.head.forEach((l, i) => { if (/^(old mode|new mode|rename from|rename to|Binary files|Subproject)/.test(l)) rows.push({ id: 'h' + fi + '.' + i, kind: 'note', text: /^Binary/.test(l) ? 'A binary file' : text(l) }); });
    f.hunks.forEach((h, hi) => {
      if (!all && n > MOST_ROWS) return;
      const own = h.lines.filter(x => x.key), out = own.filter(x => off === true || (off && off[x.key])).length;
      rows.push({ id: 'h:' + fi + ':' + hi, kind: 'hunk', text: 'Line ' + (h.b || h.a) + (h.title ? '   ' + face(h.title.trim()) : ''), tick: off === null ? null : out === 0 ? 1 : out === own.length ? 0 : 2 });
      for (let i = 0; i < h.lines.length; i++) {  // which part of a changed line is different
        if (h.lines[i].t !== '-' || (i && h.lines[i - 1].t === '-')) continue;
        let d = i; while (d < h.lines.length && h.lines[d].t === '-') d++;
        let e = d; while (e < h.lines.length && h.lines[e].t === '+') e++;
        if (e - d !== d - i) continue;
        for (let k = 0; k < d - i; k++) {
          const x = h.lines[i + k], y = h.lines[d + k], p = face(x.s), q = face(y.s);
          let s = 0, z = 0;
          while (s < p.length && s < q.length && p[s] === q[s]) s++;
          while (z < p.length - s && z < q.length - s && p[p.length - 1 - z] === q[q.length - 1 - z]) z++;
          if (s + z > 0 && s + z >= Math.min(p.length, q.length) * .3) { x.mark = [s, p.length - z]; y.mark = [s, q.length - z]; }
        }
      }
      h.lines.forEach((x, i) => {
        if (!all && n++ > MOST_ROWS) return;
        const row = { id: 'l:' + fi + ':' + hi + ':' + i, text: face(x.s) };
        if (x.a) row.a = x.a; if (x.b) row.b = x.b;
        if (x.t === '+') row.kind = 'add'; else if (x.t === '-') row.kind = 'del';
        if (x.key && off !== null) row.tick = off === true || (off && off[x.key]) ? 0 : 1;
        if (x.mark) row.mark = x.mark;
        rows.push(row);
        if (x.bare) rows.push({ id: row.id + 'n', kind: 'note', text: '(no line break at the end)' });
      });
    });
  });
  if (!all && n > MOST_ROWS) rows.push({ id: 'all', kind: 'title', text: 'There is more. Double-click here to show everything' });
  return rows;
};
const DIFF = () => ['diff', '--no-ext-diff', '--no-color', '-M'].concat(whole ? ['-U99999'] : [], blind ? ['-w'] : []);
// A new file is added to an index of its own, so that its diff follows the same rules as a commit.
const rawDiff = async (r, f, exact) => {
  const args = exact ? ['diff', '--no-ext-diff', '--no-color', '--no-renames'] : DIFF();
  if (f.loose || !r.head.oid) {
    const env = { GIT_INDEX_FILE: TEMP + '-new' + (++token) };
    const x = await run(r, ['add', '-N', '-f', '--', f.path], { env });
    if (x.code) return '';
    const y = await run(r, args.concat(['--', f.path]), { env, bytes: true });
    app.exec(['cmd', '/c', 'del', '/q', env.GIT_INDEX_FILE], { cwd: r.root });
    return y.output;
  }
  return (await look(r, args.concat(['HEAD', '--', f.path], f.from ? [f.from] : []), { bytes: true })).output.replace(/^\* Unmerged path .*\n/gm, '');
};
const PICTURE = /\.(png|jpe?g|gif|bmp|webp|tiff?|ico|heic|avif|psd)$/i;
let shot = 0;
const pictures = async (r, from, to, name) => {  // from and to: [label, "commit:path"] or [label, a file]
  const out = [];
  for (const x of [from, to]) {
    if (!x) continue;
    if (x[1].indexOf(':') === 1) { if (app.exists(x[1])) out.push(x); continue; }
    const file = TEMP + '-' + (shot++ % 8) + '-' + leaf(name).replace(/[^\w.]/g, '_');
    const y = await look(r, ['cat-file', '--filters', x[1]], { saveTo: file });
    if (!y.code) out.push([x[0], file]);
  }
  return out;
};
let shown = null;  // the diff in view, for ticking and discarding lines
const showRows = (key, rows, extra) => { if (!P) return; const same = key === shownKey; shownKey = key; P.view('diff', Object.assign({ rows, top: !same, pictures: [], empty: '' }, extra)); };
const showFile = async (r, all) => {
  const ids = P.picked('files'), id = ids[ids.length - 1], f = r.files.filter(x => x.path === id)[0], mine = ++token;
  const now = () => P && cur === r && mode === 'changes' && P.picked('files').slice(-1)[0] === id;
  if (id && id.startsWith('stash:')) { await showStash(r, id.slice(6)); return; }
  if (!f) { shown = null; showRows('', []); return; }
  if (PICTURE.test(f.path)) {
    const p = await pictures(r, f.kind === 'A' ? null : ['Before', 'HEAD:' + (f.from || f.path)], f.kind === 'D' ? null : ['Now', at(r, f.path)], f.path);
    if (now()) { shown = null; showRows('p:' + f.path, [], { pictures: p }); }
    return;
  }
  const raw = await rawDiff(r, f);
  if (!now()) return;
  if (raw.length > 8e6 && !all) { shown = null; showRows('c:' + f.path, [{ id: 'n', kind: 'note', text: 'This change is too big to show (' + app.formatSize(raw.length) + ')' }]); return; }
  const files = parseDiff(raw), ticks = canTick(r) && !blind && f.kind !== 'U' && !(files[0] && files[0].binary) && !f.sub;
  if (shown && shown.f && shown.f.path === f.path && shown.raw === raw && shown.r === r && !all && shownKey === 'c:' + f.path && shown.ticks === ticks) return;
  shown = { r, f, raw, files, ticks };
  const rows = diffRows(files, ticks ? r.off[f.path] || false : null, false, all);
  showRows('c:' + f.path, rows.length ? rows : [{ id: 'n', kind: 'note', text: f.kind === 'A' ? 'An empty file' : 'Only the line endings or the file\'s settings changed' }]);
};
const reload = (r) => { if (P && P.seen && mode === 'changes' && shownKey !== 'trouble') showFile(r); };
// Puts each changed line right after the one it replaces, so that taking only some of them keeps the order.
const paired = (ls) => {
  const out = [];
  for (let i = 0; i < ls.length;) {
    if (ls[i].t !== '-') { out.push(ls[i++]); continue; }
    let d = i; while (d < ls.length && ls[d].t === '-') d++;
    let e = d; while (e < ls.length && ls[e].t === '+') e++;
    if (e - d === d - i) for (let k = i; k < d; k++) out.push(ls[k], ls[k + d - i]); else for (let k = i; k < e; k++) out.push(ls[k]);
    i = e;
  }
  return out;
};
// Builds a patch from some of the lines. Forwards it starts from the old file, and backwards from the new one.
const patchOf = (file, takes, back) => {
  const partly = file.hunks.some(h => h.lines.some(x => x.key && !takes(x)));
  let head = file.head.filter(l => !/^index /.test(l));
  if (partly) {
    const p = file.path;
    if (!back && head.some(l => /^deleted file/.test(l))) head = head.filter(l => !/^deleted file/.test(l)).map(l => l === '+++ /dev/null' ? '+++ b/' + p : l);
    if (back && head.some(l => /^new file/.test(l))) head = head.filter(l => !/^new file/.test(l)).map(l => l === '--- /dev/null' ? '--- a/' + p : l);
  }
  const out = head.slice();
  let shift = 0, any = false;
  file.hunks.forEach(h => {
    const ls = [];
    let o = 0, n = 0, own = 0;
    paired(h.lines).forEach(x => {
      let t = x.t;
      if (x.key && !takes(x)) { if (t === (back ? '-' : '+')) return; t = ' '; }
      if (t !== '+') o++; if (t !== '-') n++; if (t === '+' || t === '-') own++;
      ls.push(t + x.s); if (x.bare) ls.push('\\ No newline at end of file');
    });
    if (!own) return;
    any = true;
    const a = back ? (o ? Math.max(1, h.b - shift) : h.b - shift) : h.a, b = back ? h.b : (n ? Math.max(1, h.a + shift) : h.a + shift);
    out.push('@@ -' + a + ',' + o + ' +' + b + ',' + n + ' @@'); ls.forEach(l => out.push(l));
    shift += n - o;
  });
  return any ? out.join('\n') + '\n' : '';
};
const tickLines = (ids, on) => {
  if (!shown || !shown.ticks) return;
  const r = shown.r, f = shown.f, files = shown.files, all = [], off = {}, was = r.off[f.path];
  files.forEach(x => x.hunks.forEach(h => h.lines.forEach(l => { if (l.key) { all.push(l.key); if (was === true || (was && was[l.key])) off[l.key] = true; } })));
  ids.forEach(id => {
    const w = id.split(':'), h = files[+w[1]].hunks[+w[2]];
    (w[0] === 'h' ? h.lines : [h.lines[+w[3]]]).forEach(l => { if (l.key) { if (on) delete off[l.key]; else off[l.key] = true; } });
  });
  const n = Object.keys(off).length;
  if (!n) delete r.off[f.path]; else r.off[f.path] = n >= all.length ? true : off;
  P.view('diff', { rows: diffRows(files, r.off[f.path] || false, false, true) });
  tickRows(r);
};
const tickRows = (r) => { const k = shownKey; shownKey = 'trouble'; drawFiles(r); shownKey = k; drawCommit(r); };  // the diff is already right

// ---------- committing ----------
const literally = (files) => files.map(f => f.path + '\0' + (f.from ? f.from + '\0' : '')).join('');
const commit = async (r) => {
  keep(r);
  const d = r.draft, amend = d.amend && !!r.head.oid;
  let summary = d.summary.trim() || (r.op ? '' : guess(r));
  if (r.op) return goOn(r);
  if (!ticked(r).length && !amend) { app.toast('Tick the files to commit first'); return; }
  const torn = ticked(r).filter(f => f.kind === 'U' && hasMarkers(r, f));
  if (torn.length && !app.confirm(leaf(torn[0].path) + ' still has conflict marks in it. Commit it anyway?')) return;
  if (!summary) { app.toast('Write a summary first'); P.focus('summary'); return; }
  const message = summary + (d.desc.trim() ? '\n\n' + d.desc.trim() : '') + '\n', before = r.head.oid;
  const pushed = amend && await isPushed(r, before);
  if (pushed && !app.confirm('The last commit is already on the remote. Changing it means you will have to force push, which can disturb others who use this branch. Change it anyway?')) return;
  const ok = await work(r, amend ? 'Changing the last commit' : 'Committing', async () => {
    // The commit is put together in a copy of the index. If something fails, or a hook refuses, nothing here has changed.
    const index = TEMP + '-index', env = { GIT_INDEX_FILE: index };
    await app.exec(['cmd', '/c', 'del', '/q', index], { cwd: r.root });
    if (app.exists(r.git + '\\index')) await app.exec(['cmd', '/c', 'copy', '/y', r.git + '\\index', index], { cwd: r.root });
    await must(r, 'Couldn\'t prepare the commit', r.head.oid ? ['read-tree', '--reset', 'HEAD'] : ['read-tree', '--empty'], { env });
    const list = ticked(r), some = list.filter(f => r.off[f.path]), full = list.filter(f => !r.off[f.path]);
    if (full.length) await must(r, 'Couldn\'t add the files', ['add', '-A', '-f', '--pathspec-from-file=-', '--pathspec-file-nul'], { env, input: literally(full) });
    for (const f of some) {
      const off = r.off[f.path], file = parseDiff(await rawDiff(r, f, true))[0];
      const patch = file && patchOf(file, x => !off[x.key]);
      if (patch) await must(r, 'Couldn\'t take only some lines of ' + f.path, ['apply', '--cached', '--whitespace=nowarn', '-'], { env, input: patch, bytes: true });
    }
    await must(r, 'The commit failed', ['commit', '-F', '-', '--cleanup=whitespace'].concat(amend ? ['--amend'] : []), { env, input: message });
    await must(r, 'The commit was made, but the index couldn\'t be updated', ['read-tree', '--reset', 'HEAD']);
    if (r.head.oid) await run(r, ['update-index', '-q', '--refresh']);
    if (pushed) r.rewrote = r.head.branch;
    r.off = {}; r.justDid = null;
    clearDraft(r);  // now, so that what is typed while the lists are read again is kept
  });
  if (!ok) return;
  r.justDid = amend ? null : { oid: r.head.oid, subject: summary };
  r.said = (amend ? 'Changed ' : 'Committed ') + r.head.oid.slice(0, 7);
  draw(r);
};
const isPushed = async (r, oid) => !!(await look(r, ['branch', '-r', '--contains', oid, '--format=%(refname)'])).output.trim();
const undoCommit = async (r) => {
  const oid = r.head.oid, m = (await look(r, ['log', '-1', '--format=%P%x00%B'])).output.split('\0'), i = m[1].trim().indexOf('\n'), msg = m[1].trim();
  if (m[0].indexOf(' ') > 0 && !app.confirm('The last commit is a merge. Undo it? The merged work stays on its own branch.')) return;
  if (await isPushed(r, oid) && !app.confirm('The last commit is already on the remote. Undo it here anyway? The changes in it are kept.')) return;
  if (m[0].indexOf(' ') > 0) { await work(r, 'Undoing the merge', () => must(r, 'Couldn\'t undo the merge', ['reset', '--merge', 'HEAD^'])); return; }
  const ok = await work(r, 'Undoing the commit', () => must(r, 'Couldn\'t undo the commit', m[0] ? ['reset', '-q', '--soft', 'HEAD^'] : ['update-ref', '-d', 'HEAD']));
  if (!ok) return;
  r.justDid = null; r.said = 'The commit was undone. Its changes are back here';
  r.draft = { amend: false, summary: i < 0 ? msg : msg.slice(0, i), desc: i < 0 ? '' : msg.slice(i).trim() };
  if (r === cur && P) { P.set('amend', false); P.set('summary', r.draft.summary); P.set('desc', r.draft.desc); setMode('changes'); }
};
// What is thrown away goes to the Recycle Bin first.
const discard = async (r, files) => {
  const n = files.length;
  if (!n || !app.confirm('Discard the changes in ' + (n === 1 ? leaf(files[0].path) : plural(n, 'file')) + '? The files as they are now go to the Recycle Bin.')) return;
  await work(r, 'Discarding', async () => {
    const there = files.filter(f => !f.sub).map(f => at(r, f.path)).filter(p => app.exists(p));
    if (there.length) await app.trash(there);
    if (there.some(p => app.exists(p))) throw new Problem('Nothing was discarded', 'Some of the files could not be moved to the Recycle Bin. They may be open in another program.');
    const names = [];
    files.forEach(f => { if (!f.loose) names.push(f.path); if (f.from) names.push(f.from); });
    if (!names.length) return;
    if (!r.head.oid) { await must(r, 'Couldn\'t discard', ['rm', '-q', '--cached', '-f', '--ignore-unmatch', '--pathspec-from-file=-', '--pathspec-file-nul'], { input: names.join('\0') }); return; }
    await run(r, ['reset', '-q', '--pathspec-from-file=-', '--pathspec-file-nul'], { input: names.join('\0') });
    const known = (await look(r, ['ls-tree', '-r', '-z', '--name-only', 'HEAD', '--'].concat(names.length < 200 ? names : []))).output.split('\0'), set = {};
    known.forEach(k => { set[k] = true; });
    const back = names.filter(k => set[k]);
    if (back.length) await must(r, 'Couldn\'t bring the files back. They are in the Recycle Bin', ['checkout', 'HEAD', '--pathspec-from-file=-', '--pathspec-file-nul'], { input: back.join('\0') });
  });
};
const discardLines = async (ids) => {
  if (!shown || !shown.f) return;
  const { r, f } = shown, keys = {};
  ids.forEach(id => { const w = id.split(':'); if (w.length < 3) return; const h = shown.files[+w[1]].hunks[+w[2]]; (w[0] === 'h' ? h.lines : [h.lines[+w[3]]]).forEach(l => { if (l && l.key) keys[l.key] = true; }); });
  const n = Object.keys(keys).length;
  if (!n || !app.confirm('Discard ' + plural(n, 'changed line') + ' in ' + leaf(f.path) + '? The file as it is now goes to the Recycle Bin.')) return;
  await work(r, 'Discarding', async () => {
    const file = parseDiff(await rawDiff(r, f, true))[0], patch = file && patchOf(file, x => keys[x.key], true), here = at(r, f.path), copy = here + '.tandem-keep';
    if (!patch) return;
    await must(r, 'These lines can\'t be discarded on their own', ['apply', '-R', '--check', '--whitespace=nowarn', '-'], { input: patch, bytes: true });
    if (app.exists(here)) { await app.copyAs([[here, copy]]); await app.trash([here]); await app.moveAs([[copy, here]]); }
    await must(r, 'Couldn\'t discard the lines', ['apply', '-R', '--whitespace=nowarn', '-'], { input: patch, bytes: true });
  });
};
const ignore = (r, lines) => {
  const p = r.root + '\\.gitignore', was = app.exists(p) ? app.readText(p) : '', nl = /\r\n/.test(was) ? '\r\n' : '\n';
  app.writeText(p, was + (was && !/\n$/.test(was) ? nl : '') + lines.join(nl) + nl);
  refresh(r, true);
};
const escaped = (p) => '/' + p.replace(/([\\*?\[\]!#])/g, '\\$1').replace(/ $/, '\\ ');

// ---------- the repositories inside a folder ----------
// Submodules and other repositories inside a repository are left out: they are part of it, and there can be hundreds.
const QUIET = { GCM_INTERACTIVE: 'never', GIT_ASKPASS: 'true' };  // never asks to sign in
let scan = null, stay = null, seek = '', due = false;
const listed = (r) => !!scan && scan.list.includes(r);
const drawSoon = () => { if (due) return; due = true; app.sleep(120).then(() => { due = false; drawRepos(); }); };
const pool = (list, f) => { const l = list.slice(), one = async () => { while (l.length) await f(l.shift()); }; return Promise.all([1, 2, 3, 4, 5, 6].map(one)); };
const inner = (dir) => dir + (dir.slice(-1) === '\\' ? '' : '\\');
const lookFor = async (dir) => {
  if (!/^([a-z]:|\\\\)/i.test(dir || '')) return;
  const old = scan && scan.dir === dir ? scan : null;
  if (old && old.looking) return;
  if (old && Date.now() - old.at < Math.max(60000, old.took * 20)) { if (old.stale) { old.stale = false; await readAll(old); } return; }
  if (scan && scan.looking) app.stop();
  const s = scan = { dir, list: old ? old.list : [], looking: true, stale: false, at: Date.now(), took: 0, said: '', bulk: '' };
  const use = (roots) => {
    const l = [];
    roots.sort((a, b) => a.length - b.length).forEach(p => { if (!l.some(q => p.toLowerCase().startsWith(q.toLowerCase() + '\\'))) l.push(p); });
    s.list = l.map(repoAt); guard(); drawRepos();
    return readAll(s);
  };
  // The folders right here are known at once. The rest can take a while on a big disk.
  if (!old) { let near = []; try { near = app.list(dir).filter(i => i.isDir && app.exists(i.path + '\\.git')).map(i => i.path); } catch (e) { } use(near).catch(e => app.log(String(e))); }
  let hits = null;
  try { hits = await app.find({ dirs: dir, names: '.git', kind: 'both', hidden: true, skip: '.git\\*;node_modules;$Recycle.Bin' }); } catch (e) { }
  if (scan !== s) return;
  s.looking = false; s.took = Date.now() - s.at;
  if (hits) await use(hits.map(i => i.path.slice(0, -5))); else s.at = 0;  // stopped half way, so it looks again next time
  drawRepos(); app.refreshStatus();
};
const readAll = (s) => pool(s.list, async (r) => { if (scan === s && !r.busy) await refresh(r); }).then(() => { if (scan === s) { mark(); app.refreshStatus(); drawRepos(); } });
const nameIn = (r) => r.root.slice(inner(scan.dir).length).replace(/\\/g, '/');
const canPull = (r) => !!r.head.ab && r.head.behind > 0 && !r.head.ahead && !r.op && !r.busy;
const arrows = (h) => [h.behind && '\u2193' + h.behind, h.ahead && '\u2191' + h.ahead].filter(x => x).join(' ');
const drawRepos = (pick) => {
  if (!P || cur !== null) return;
  const s = scan && scan.dir === here() ? scan : null, list = s ? s.list : [], q = seek.trim().toLowerCase(), rows = [], n = list.filter(r => r.files.length).length, pulls = list.filter(canPull).length;
  const row = (r) => {
    const h = r.head, bad = r.files.filter(f => f.kind === 'U').length;
    const what = r.busy ? r.busy + '\u2026' : r.error ? ['Can\'t read', DEL] : bad ? [plural(bad, 'conflict'), DEL] : r.op ? [r.op[2] + ' in progress', MOD] : r.files.length ? [r.files.length + ' changed', MOD] : '';
    const sync = r.failed ? [r.failed.title, DEL] : r.error || r.sig === null ? '' : arrows(h) ? [arrows(h), NEW] : !r.remote ? 'No remote' : h.gone ? 'Remote branch gone' : h.branch && !h.upstream ? 'Not published' : '';
    return { id: r.root, text: nameIn(r), copy: r.root, cells: [r.sig === null ? '' : branchName(r), what, sync, r.last ? when(r.last.at).replace(/^(\d+-\d+-\d+) .*/, '$1') : ''] };
  };
  const put = (title, f) => {
    const l = list.filter(r => kindOf(r) === f && (!q || (nameIn(r) + ' ' + branchName(r)).toLowerCase().includes(q))).sort((a, b) => ((b.last || {}).at || 0) - ((a.last || {}).at || 0) || (nameIn(a).toLowerCase() < nameIn(b).toLowerCase() ? -1 : 1));
    if (l.length) { rows.push({ id: 'head:' + f, head: true, text: title + ' (' + l.length + ')' }); l.forEach(r => rows.push(row(r))); }
  };
  const kindOf = (r) => r.error ? 'error' : r.sig === null ? 'new' : r.files.length || r.op ? 'changes' : arrows(r.head) ? 'sync' : 'rest';
  put('Can\'t be read', 'error'); put('With changes', 'changes'); put('To push or pull', 'sync'); put('Nothing to do', 'rest'); put('Reading\u2026', 'new');
  P.view('repos', { rows, pick: pick && rows.some(x => x.id === pick) ? [pick] : undefined, empty: !s ? 'Open a folder to see the repositories in it' : q && list.length ? 'No repository matches' : s.looking ? 'Looking for repositories\u2026' : 'There are no Git repositories in this folder' });
  P.show(['start'], !!s && !s.looking && !list.length); P.show(['clone'], !list.length); P.show(['sync'], list.some(r => r.remote)); P.show(['pulls'], pulls > 0 && !s.bulk);
  P.look('sync', { label: s && s.bulk || 'Fetch all', main: false, off: !!(s && s.bulk) }); P.look('pulls', { label: 'Pull ' + plural(pulls, 'repository', 'repositories'), main: true });
  P.status(!s ? '' : (s.looking ? list.length + ' so far, still looking\u2026' : !list.length ? '' : plural(list.length, 'repository', 'repositories') + (n ? ', ' + n + ' with changes' : '')) + (s.said ? '.  ' + s.said : ''));
  if (shownKey !== 'trouble') showRepo();
};
// The picked repository at a glance.
const showRepo = async () => {
  const ids = P.picked('repos'), id = ids[ids.length - 1], r = scan && scan.list.filter(x => x.root === id)[0], h = r && r.head;
  if (!r) { if (shownKey !== 'none') showRows('none', [], { empty: scan && scan.list.length ? 'Pick a repository to see its changes and latest commits.\nDouble-click it to work on it here.' : '' }); return; }
  const state = [r.root, r.sig, r.error, r.failed && r.failed.out, h.oid, r.remote].join('|');
  if (shownKey === 'r:' + r.root && r.glance === state) return;
  const l = h.oid ? await readLog(r, ['HEAD'], 0, 12) : [];
  if (!P || cur !== null || P.picked('repos').slice(-1)[0] !== id) return;
  r.glance = state;
  const rows = [], add = (kind, t, color) => rows.push({ id: 'g' + rows.length, kind, text: t, color });
  add('title', leaf(r.root)); add('note', r.root);
  if (r.error) r.error.split(/\r?\n/).forEach(t => add('note', t, DEL));
  else add('note', (h.branch ? 'On ' + h.branch : 'Not on a branch') + (h.behind ? ', ' + plural(h.behind, 'commit') + ' to pull' : '') + (h.ahead ? ', ' + plural(h.ahead, 'commit') + ' to push' : '') + (r.web ? '   ' + r.web.host + '/' + r.web.name : r.remote ? '' : '   No remote'));
  if (r.failed) { add('note', ''); add('title', r.failed.title, DEL); r.failed.out.split(/\r?\n/).filter(t => t).forEach(t => add('note', t)); }
  if (r.files.length) { add('note', ''); add('title', plural(r.files.length, 'changed file')); r.files.slice(0, 100).forEach(f => add('note', f.path, TINT[f.kind])); if (r.files.length > 100) add('note', 'and ' + (r.files.length - 100) + ' more'); }
  if (l.length) { add('note', ''); add('title', 'Latest commits'); l.forEach(c => add('note', (c.text || '(no message)') + '     ' + c.who + ', ' + when(c.at))); }
  showRows('r:' + r.root, rows);
};
const openRepo = (r) => { stay = { dir: here(), r }; mode = 'changes'; open('changes'); };
// Fetches or pulls many at once. One that fails says so in its row, and the others carry on.
const each = async (list, saying, title, args, done) => {
  const s = scan, l = list.filter(r => r.remote && !r.busy && !r.op);
  if (!s || s.bulk || !l.length) return;
  let bad = 0;
  s.bulk = saying + '\u2026'; s.said = ''; if (shownKey === 'trouble') shownKey = ''; l.forEach(r => { r.busy = 'Waiting'; }); drawRepos();
  try {
    await pool(l, async (r) => {
      r.busy = saying; drawSoon();
      try {
        const x = await run(r, args(r), { env: QUIET });
        r.failed = x.code ? { title, out: (x.error + '\n' + x.output).trim() } : null; r.fetched = Date.now();
        if (x.code) bad++;
        await refresh(r, true);
      } finally { r.busy = null; drawSoon(); }
    });
  } finally { l.forEach(r => { r.busy = null; }); s.bulk = ''; s.said = done + ' ' + (l.length - bad) + (bad ? ', ' + bad + ' failed' : ''); drawRepos(); }
};
const fetchAll = (list) => each(list, 'Fetching', 'Couldn\'t fetch', r => ['fetch', '--prune', '--tags', r.remote], 'Fetched');
const pullAll = (list) => each(list.filter(canPull), 'Pulling', 'Couldn\'t pull', () => ['pull', '--ff-only', '--prune'], 'Pulled');
const lookAgain = () => { if (scan && !scan.looking) { scan.at = 0; scan.said = ''; lookFor(scan.dir); } };
const repoMenu = (ids) => {
  const l = scan ? scan.list.filter(r => ids.includes(r.root)) : [], r = l[0], n = l.filter(canPull).length;
  if (!r) return;
  if (l.length > 1) return menu([['Fetch ' + l.length + ' repositories', () => fetchAll(l), { off: !!scan.bulk }], ['Pull ' + plural(n, 'repository', 'repositories'), () => pullAll(l), { off: !n || !!scan.bulk }], '', ['Copy the paths', () => { app.clipboard = l.map(x => x.root).join('\r\n'); }]]);
  return menu([
    ['Open', () => openRepo(r)], ['Go to the folder', () => app.pane.go(r.root)], ['Go to the folder in a new tab', () => app.pane.go(r.root, { newTab: true })], '',
    r.remote && ['Fetch', () => fetch(r)], r.remote && r.head.behind > 0 && ['Pull', () => pull(r)], r.remote && r.head.ab && r.head.ahead > 0 && ['Push', () => push(r)], '',
    r.web && ['Show on ' + r.web.host, () => app.open(r.web.url)], ['Run git in the console', () => app.run(['cmd', '/k', 'git status'], { title: 'git', cwd: r.root })], ['Copy the path', () => { app.clipboard = r.root; }]
  ]);
};

// ---------- syncing ----------
const syncOf = (r) => {
  const h = r.head;
  if (r.busy) return { label: r.busy, main: false, run: () => {} };
  if (!r.remote) return { label: 'Publish', main: !!h.oid, run: () => publish(r) };
  if (!h.oid || !h.branch) return { label: 'Fetch', run: () => fetch(r) };
  if (!h.upstream) return { label: 'Publish ' + h.branch, main: true, run: () => push(r) };
  if (!h.ab) return { label: 'Publish ' + h.branch, main: true, run: () => push(r) };
  if (r.rewrote === h.branch && h.ahead && h.behind) return { label: 'Force push \u2191' + h.ahead, main: true, run: () => push(r, true) };
  if (h.behind) return { label: 'Pull \u2193' + h.behind, main: true, run: () => pull(r) };
  if (h.ahead) return { label: 'Push \u2191' + h.ahead, main: true, run: () => push(r) };
  return { label: 'Fetch', run: () => fetch(r) };
};
const fetch = (r) => work(r, 'Fetching', async () => { await must(r, 'Couldn\'t fetch', ['fetch', '--prune', '--tags', r.remote]); r.fetched = Date.now(); r.said = 'Up to date with ' + r.remote + ' as of ' + when(Date.now() / 1000 - 61).replace(/1 min ago/, 'now'); });
const pull = (r, rebase) => work(r, 'Pulling', async () => {
  const c = r.config || {}, own = c['pull.rebase'] !== undefined || c['pull.ff'] !== undefined || c['branch.' + r.head.branch.toLowerCase() + '.rebase'] !== undefined;
  if (await step(r, 'Couldn\'t pull', ['pull', '--prune'].concat(rebase ? ['--rebase', '--autostash'] : own ? [] : ['--no-rebase']))) r.said = 'Pulled';
  r.fetched = Date.now();
});
const push = (r, force) => {
  const h = r.head, to = h.upstream && h.upstream.startsWith(r.remote + '/') ? h.upstream.slice(r.remote.length + 1) : h.branch;
  if (force && !app.confirm('Force push ' + h.branch + '? This replaces the commits on ' + r.remote + ' with yours. It stops if someone else has pushed since you last fetched.')) return Promise.resolve(false);
  return work(r, 'Pushing', async () => {
    await must(r, 'Couldn\'t push', ['push', '--follow-tags'].concat(force ? ['--force-with-lease', '--force-if-includes'] : [], h.ab ? [] : ['--set-upstream'], [r.remote, 'refs/heads/' + h.branch + ':refs/heads/' + to]));
    r.rewrote = ''; r.justDid = null; r.said = 'Pushed to ' + r.remote;
  });
};
// Looks for new commits now and then while the tab is in view. It never asks to sign in.
const quietFetch = async () => {
  for (;;) {
    await app.sleep(60000);
    const r = cur;
    if (!opts.fetch || !r || !P || !P.seen || !app.showing || !r.remote || r.busy || r.op || Date.now() - (r.fetched || 0) < 15 * 60000) continue;
    r.fetched = Date.now();
    const x = await run(r, ['fetch', '--prune', r.remote], { env: QUIET });
    if (!x.code && !r.busy) await refresh(r);
  }
};

// ---------- merges and other things that can stop half way ----------
const goOn = async (r) => {
  if (!r.op) return;
  const bad = r.files.filter(f => f.kind === 'U' && hasMarkers(r, f));
  if (bad.length && !app.confirm(plural(bad.length, 'file') + ' still ' + (bad.length === 1 ? 'has' : 'have') + ' conflict marks in ' + (bad.length === 1 ? 'it' : 'them') + '. Go on anyway?')) return;
  const op = r.op, d = r.draft;
  const ok = await work(r, op[1] === 'merge' ? 'Finishing the merge' : 'Continuing', async () => {
    const own = r.files.filter(f => f.kind === 'U');
    if (own.length) await must(r, 'Couldn\'t mark the files as resolved', ['add', '-A', '--pathspec-from-file=-', '--pathspec-file-nul'], { input: literally(own) });
    await must(r, 'Couldn\'t add the changes', ['add', '-u']);
    if (op[1] === 'merge') await must(r, 'Couldn\'t finish the merge', d.summary.trim() ? ['commit', '-F', '-', '--cleanup=whitespace'] : ['commit', '--no-edit'], d.summary.trim() ? { input: d.summary.trim() + (d.desc.trim() ? '\n\n' + d.desc.trim() : '') + '\n' } : {});
    else await step(r, 'Couldn\'t go on', [op[1], '--continue']);
  });
  if (ok && !r.op) { clearDraft(r); r.said = op[2] + ' finished'; }
  if (r === cur) draw(r);
};
const abort = async (r) => { const op = r.op; if (op && app.confirm('Abort the ' + op[1] + '? Everything goes back to how it was before it started.')) { r.rewrote = r.rewroteWas || ''; await work(r, 'Aborting', () => must(r, 'Couldn\'t abort', [op[1], '--abort'])); } };
// Something that may stop for conflicts, which isn't a failure.
const step = async (r, title, args, o) => {
  const x = await run(r, args, o);
  if (!x.code) return true;
  if ((await look(r, ['ls-files', '-u'])).output) { app.toast('There are conflicts to resolve'); if (r === cur) setMode('changes'); return false; }
  if (args[0] === 'cherry-pick' && /is now empty|nothing to commit/i.test(x.output + x.error)) { r.said = 'Those changes are already here'; return !(await run(r, ['cherry-pick', '--skip'])).code; }
  throw new Problem(title, (x.error + '\n' + x.output).trim());
};
const sides = (r) => r.op && r.op[1] === 'rebase' ? ['the new base', 'your commit'] : r.op && r.op[1] === 'merge' ? [branchName(r), mergedName(r)] : ['the current branch', 'the other commit'];
const mergedName = (r) => { try { const m = /Merge (?:remote-tracking )?(?:branch|commit) '([^']+)'/.exec(app.readText(r.git + '\\MERGE_MSG')); return m ? m[1] : 'the other branch'; } catch (e) { return 'the other branch'; } };
const take = (r, files, mine) => work(r, 'Resolving', async () => {
  for (const f of files) {
    const gone = mine ? f.xy[0] === 'D' : f.xy[1] === 'D';
    if (gone) await must(r, 'Couldn\'t resolve ' + f.path, ['rm', '-q', '-f', '--', f.path]);
    else { await must(r, 'Couldn\'t resolve ' + f.path, ['checkout', mine ? '--ours' : '--theirs', '--', f.path]); await must(r, 'Couldn\'t resolve ' + f.path, ['add', '--', f.path]); }
  }
});

// ---------- branches ----------
const drawBranches = async (r) => {
  const x = await look(r, ['for-each-ref', '--sort=-committerdate', '--format=%(refname)%00%(upstream:short)%00%(upstream:track,nobracket)%00%(committerdate:unix)%00%(objectname)%00%(symref)', 'refs/heads', 'refs/remotes']);
  r.branches = x.output.split('\n').filter(l => l).map(l => l.split('\0')).filter(w => !w[5]).map(w => ({ ref: w[0], local: w[0].startsWith('refs/heads/'), name: w[0].replace(/^refs\/(heads|remotes)\//, ''), upstream: w[1], track: w[2], at: +w[3], oid: w[4] }));
  if (r !== cur || mode !== 'branches') return;
  branchRows(r);
  compare(r);
  if (onGitHub(r) && Date.now() - (r.prsAt || 0) > 60000) { r.prsAt = Date.now(); loadPrs(r); }
};
const branchRows = (r) => {
  if (!P || !r.branches) return;
  const q = (r.find || '').trim().toLowerCase(), hit = (s) => !q || s.toLowerCase().includes(q), rows = [];
  const put = (title, list) => { if (list.length) { rows.push({ id: 'head:' + title, head: true, text: title }); list.forEach(x => rows.push(x)); } };
  const mine = r.branches.filter(b => b.local), have = {};
  mine.forEach(b => { have[b.upstream || r.remote + '/' + b.name] = true; });
  const row = (b) => ({ id: b.ref, text: b.name, bold: b.local && b.name === r.head.branch, tick: null, icon: b.local ? (b.name === r.head.branch ? ICON.tick : ' ') : ICON.remote, color: b.local && b.name === r.head.branch ? NEW : GRAY, side: (b.track ? b.track.replace('ahead ', '\u2191').replace('behind ', '\u2193').replace(',', '') + '   ' : '') + when(b.at) });
  put('On this PC', mine.filter(b => hit(b.name)).sort((a, b) => (b.name === r.head.branch) - (a.name === r.head.branch) || (b.name === r.main) - (a.name === r.main) || b.at - a.at).map(row));
  put('Pull requests', (r.prs || []).filter(p => hit(p.title + ' ' + p.headRefName + ' #' + p.number)).map(p => ({ id: 'pr:' + p.number, text: '#' + p.number + ' ' + p.title, icon: ICON.pr, color: p.isDraft ? GRAY : NEW, side: checksOf(p).word, sideColor: checksOf(p).color })));
  put('Only on the remote', r.branches.filter(b => !b.local && !have[b.name] && hit(b.name)).map(row));
  put('Stashes', r.stashes.filter(s => hit(s.text)).map(s => ({ id: 'stash:' + s.id, text: s.text, icon: ICON.stash, color: GRAY, side: when(s.at) })));
  const had = P.picked('branches').filter(id => rows.some(x => x.id === id));
  P.view('branches', { rows, empty: q ? 'No branch matches' : 'No branches yet', pick: had.length ? undefined : ['refs/heads/' + r.head.branch] });
};
const findBranch = (r, id) => (r.branches || []).filter(b => b.ref === id)[0];
const findPr = (r, id) => (r.prs || []).filter(p => 'pr:' + p.number === id)[0];
// What the picked branch has that this one doesn't, and the other way around.
const compare = async (r) => {
  const id = P.picked('branches')[0], b = id && findBranch(r, id), mine = ++token;
  const now = () => P && cur === r && mode === 'branches' && P.picked('branches')[0] === id;
  if (id && id.startsWith('stash:')) { P.view('log', { rows: [], empty: 'Double-click a stash to restore it' }); await showStash(r, id.slice(6)); return; }
  if (id && id.startsWith('pr:')) { P.view('log', { rows: [], empty: 'Double-click a pull request to check it out' }); showPr(r, findPr(r, id)); return; }
  if (!b) { P.view('log', { rows: [], empty: '' }); return; }
  if (b.local && b.name === r.head.branch) { const l = await readLog(r, [b.ref], 0, 100); if (now()) { P.view('log', { rows: l.map(c => logRow(r, c)), more: false }); if (P.picked('log').length) showCommit(r); else showRows('', []); } return; }
  const [ahead, behind] = [await readLog(r, ['HEAD..' + b.ref], 0, 200), await readLog(r, [b.ref + '..HEAD'], 0, 200)];
  if (!now()) return;
  const rows = [];
  if (ahead.length) { rows.push({ id: 'head:a', head: true, text: 'Only on ' + b.name + ' (' + ahead.length + (ahead.length === 200 ? '+' : '') + ')' }); ahead.forEach(c => rows.push(logRow(r, c))); }
  if (behind.length) { rows.push({ id: 'head:b', head: true, text: 'Only on ' + branchName(r) + ' (' + behind.length + (behind.length === 200 ? '+' : '') + ')' }); behind.forEach(c => rows.push(logRow(r, c))); }
  P.view('log', { rows, empty: 'Both branches have the same commits', more: false, top: true });
  const all = parseDiff((await look(r, DIFF().concat(['HEAD...' + b.ref]), { bytes: true })).output);
  if (now() && !P.picked('log').length) { shown = null; showRows('b:' + b.ref, all.length ? [{ id: 't0', kind: 'title', text: 'What ' + b.name + ' would bring to ' + branchName(r) }, { id: 't1', kind: 'note', text: plural(all.length, 'file') }].concat(diffRows(all, null, true)) : [{ id: 'n', kind: 'note', text: 'Merging ' + b.name + ' would change nothing' }]); }
};
const clean = (n) => n.trim().replace(/[\s~^:?*\[\\]+/g, '-').replace(/\.{2,}/g, '.').replace(/^[-.\/]+|[\/.]+$/g, '');
const askBranch = async (r, title, def) => {
  const n = app.ask(title, def || '');
  if (!n || !clean(n)) return '';
  if ((await look(r, ['check-ref-format', '--branch', clean(n)])).code) { app.toast('"' + n + '" can\'t be a branch name'); return ''; }
  return clean(n);
};
const newBranch = async (r, from) => {
  const n = await askBranch(r, from ? 'New branch from ' + (from.length === 40 ? from.slice(0, 7) : from) : 'New branch from ' + branchName(r));
  if (!n) return;
  await work(r, 'Creating ' + n, () => must(r, 'Couldn\'t create the branch', ['switch', '--no-track', '-c', n].concat(from ? [from] : [])));
};
// Changes that aren't committed can come along, or stay behind in a stash that is offered again on the branch.
const switchTo = async (r, name, args) => {
  if (r.op) { app.toast('Finish or abort the ' + r.op[1] + ' first'); return; }
  const go = async () => { if (await work(r, 'Switching to ' + name, () => must(r, 'Couldn\'t switch to ' + name, args || ['switch', name]))) { r.said = 'Now on ' + branchName(r); say(); } };
  if (!r.files.length) return go();
  await menu([
    ['Bring my changes to ' + name, go],
    ['Leave my changes on ' + branchName(r), async () => { if (await stash(r, true)) await go(); }]
  ]);
};
const stash = (r, quiet) => work(r, 'Stashing', async () => { await must(r, 'Couldn\'t stash the changes', ['stash', 'push', '-u', '-m', 'Tandem: left on ' + branchName(r)]); if (!quiet) r.said = 'Stashed'; });
const stashAt = async (r, id) => { const l = (await look(r, ['stash', 'list', '--format=%H'])).output.split('\n'), i = l.indexOf(id); if (i < 0) throw new Problem('That stash is gone', ''); return 'stash@{' + i + '}'; };
const unstash = (r, id) => work(r, 'Restoring the changes', async () => { await must(r, 'Couldn\'t restore the stash. It is still there', ['stash', 'pop', await stashAt(r, id)]); r.said = 'Restored'; });
const dropStash = async (r, id) => { if (app.confirm('Delete this stash? Its changes can\'t be brought back.')) await work(r, 'Deleting the stash', async () => must(r, 'Couldn\'t delete the stash', ['stash', 'drop', await stashAt(r, id)])); };
const showStash = async (r, id) => {
  const x = await look(r, ['stash', 'show', '-p', '--include-untracked', '--no-color', id], { bytes: true }), s = r.stashes.filter(k => k.id === id)[0];
  if (!P || cur !== r) return;
  shown = null;
  showRows('s:' + id, [{ id: 't', kind: 'title', text: s ? s.text : 'Stash' }].concat(diffRows(parseDiff(x.output), null, true)));
};
const merge = (r, name, how) => {
  if (r.op) { app.toast('Finish or abort the ' + r.op[1] + ' first'); return; }
  r.rewroteWas = r.rewrote;
  return work(r, how === 'rebase' ? 'Rebasing' : 'Merging', async () => {
    if (how === 'rebase') { const p = r.head.upstream && r.head.ab; if (await step(r, 'Couldn\'t rebase', ['rebase', '--autostash', name])) r.said = 'Rebased onto ' + name; if (p) r.rewrote = r.head.branch; return; }
    if (how === 'squash') { if (await step(r, 'Couldn\'t merge', ['merge', '--squash', name])) { r.draft = { summary: 'Merge the changes of ' + name, desc: '', amend: false }; if (r === cur && P) { P.set('summary', r.draft.summary); setMode('changes'); } r.said = 'The changes are ready to commit'; } return; }
    if (await step(r, 'Couldn\'t merge', ['merge', '--no-edit', name])) r.said = 'Merged ' + name;
  });
};
const deleteBranch = async (r, b, both) => {
  const lost = b.local && (await look(r, ['rev-list', '--count', b.ref, '--not', '--remotes', 'HEAD'])).output.trim();
  if (!app.confirm('Delete the branch ' + b.name + (both ? ' here and on ' + r.remote : b.local ? '' : ' on the remote, for everyone') + '?' + (+lost ? ' ' + plural(+lost, 'commit') + ' in it ' + (+lost === 1 ? 'is' : 'are') + ' nowhere else and will be lost.' : ''))) return;
  await work(r, 'Deleting ' + b.name, async () => {
    if (b.local) await must(r, 'Couldn\'t delete the branch', ['branch', '-D', b.name]);
    const up = b.local ? b.upstream : b.name, i = up.indexOf('/');
    if (both || !b.local) await must(r, 'Couldn\'t delete it on the remote', ['push', up.slice(0, i), '--delete', 'refs/heads/' + up.slice(i + 1)]);
  });
};
const branchMenu = (r, id) => {
  if (id && id.startsWith('stash:')) return menu([['Restore these changes', () => unstash(r, id.slice(6))], ['Delete this stash', () => dropStash(r, id.slice(6))]]);
  if (id && id.startsWith('pr:')) return prMenu(r, findPr(r, id));
  const b = id && findBranch(r, id), here = b && b.local && b.name === r.head.branch, me = branchName(r);
  const pr = b && (r.prs || []).filter(p => p.headRefName === b.name.replace(r.remote + '/', ''))[0];
  return menu([
    b && !here && ['Switch to ' + b.name, () => openBranch(r, id)],
    ['New branch' + (b && !here ? ' from ' + b.name : '') + '\u2026', () => newBranch(r, b && !here ? b.name : '')], '',
    b && !here && ['Merge into ' + me, () => merge(r, b.name)],
    b && !here && ['Merge into ' + me + ' as one commit', () => merge(r, b.name, 'squash')],
    b && !here && ['Rebase ' + me + ' onto this', () => merge(r, b.name, 'rebase')],
    here && b.name !== r.main && (r.branches || []).some(x => x.name === r.main) && ['Update from ' + r.main, () => merge(r, r.main)], '',
    b && b.local && ['Rename\u2026', async () => { const n = await askBranch(r, 'Rename ' + b.name, b.name); if (n && n !== b.name) await work(r, 'Renaming', () => must(r, 'Couldn\'t rename the branch', ['branch', '-m', b.name, n])); }],
    b && !here && ['Delete' + (b.local ? '' : ' on the remote') + '\u2026', () => deleteBranch(r, b)],
    b && b.local && !here && b.upstream && b.track !== 'gone' && ['Delete here and on ' + r.remote + '\u2026', () => deleteBranch(r, b, true)], '',
    pr && ['Open pull request #' + pr.number, () => app.open(pr.url)],
    b && onGitHub(r) && !pr && b.name !== r.main && ['Create a pull request', () => createPr(r, b)],
    b && r.web && (!b.local || b.upstream) && ['Show on ' + r.web.host, () => app.open(r.web.url + '/tree/' + encodeURI(b.local ? b.upstream.slice(r.remote.length + 1) : b.name.slice(b.name.indexOf('/') + 1)))],
    b && ['Copy the name', () => { app.clipboard = b.name; }]
  ]);
};
const openBranch = (r, id) => {
  if (id.startsWith('stash:')) return unstash(r, id.slice(6));
  if (id.startsWith('pr:')) return checkoutPr(r, findPr(r, id));
  const b = findBranch(r, id);
  if (!b || (b.local && b.name === r.head.branch)) return;
  if (b.local) return switchTo(r, b.name);
  const n = b.name.slice(b.name.indexOf('/') + 1);
  return switchTo(r, n, (r.branches || []).some(x => x.local && x.name === n) ? ['switch', n] : ['switch', '-c', n, '--track', b.name]);
};

// ---------- history ----------
const readLog = async (r, args, skip, n) => {
  const x = await look(r, ['log', '--format=%H%x00%P%x00%an%x00%ae%x00%at%x00%D%x00%s', '-n', String(n), '--skip=' + skip].concat(args), { env: { GIT_LITERAL_PATHSPECS: '0' } });
  return x.code ? [] : x.output.split('\n').filter(l => l).map(l => { const w = l.split('\0'); return { id: w[0], up: w[1] ? w[1].split(' ') : [], who: w[2], mail: w[3], at: +w[4], refs: w[5] ? w[5].split(', ') : [], text: w[6] }; });
};
const logRow = (r, c) => ({ id: c.id, text: c.text || '(no message)', tags: c.refs.map(x => x.replace(/^HEAD -> /, '').replace(/^tag: /, '')).filter(x => x !== 'HEAD' && !/\/HEAD$/.test(x)), side: (r.fresh && r.fresh[c.id] ? '\u2191  ' : '') + c.who + '   ' + when(c.at) });
const queryArgs = (q) => {
  const a = [], paths = [], words = [];
  words.push((q || '').replace(/(author|path):("[^"]*"?|\S+)/gi, (_, k, v) => { v = v.replace(/"/g, ''); if (/^a/i.test(k)) a.push('--author=' + v); else paths.push(v.replace(/\\/g, '/')); return ''; }).replace(/\s+/g, ' ').trim());
  if (words[0]) a.push('--grep=' + words.join(' '));
  if (a.length) a.push('-i', '-F');
  if (paths.length === 1) a.push('--follow');
  return a.concat(['HEAD', '--'], paths);
};
const drawLog = async (r) => {
  const key = r.head.oid + '|' + r.head.branch + '|' + r.head.upstream + '|' + r.head.ahead + '|' + r.query;
  if (r.logHead === key && r.log.length) return;
  r.logHead = key;
  if (!r.head.oid) { P.view('log', { rows: [], empty: 'No commits yet' }); P.view('inside', { rows: [], empty: '' }); showRows('', []); return; }
  const fresh = {};
  if (r.remote) (await look(r, ['rev-list', '-n', '2000', 'HEAD', '--not', '--remotes=' + r.remote])).output.split('\n').forEach(x => { if (x) fresh[x] = true; });
  const l = await readLog(r, queryArgs(r.query), 0, PAGE);
  if (r !== cur || r.logHead !== key || !P) return;
  r.fresh = fresh; r.log = l;
  const had = P.picked('log').filter(id => l.some(c => c.id === id));
  P.view('log', { rows: l.map(c => logRow(r, c)), empty: r.query ? 'No commit matches' : 'No commits yet', more: l.length === PAGE, top: !had.length, pick: had.length ? undefined : l.length ? [l[0].id] : [] });
  if (mode === 'history') showCommit(r);
};
const moreLog = async (r) => {
  if (mode !== 'history' || r.adding) return;
  r.adding = true;
  const key = r.logHead, l = await readLog(r, queryArgs(r.query), r.log.length, PAGE);
  r.adding = false;
  if (r !== cur || key !== r.logHead || !P || !l.length) return;
  r.log = r.log.concat(l);
  P.view('log', { rows: r.log.map(c => logRow(r, c)), more: l.length === PAGE });
};
// The picked commits in the order of the list. Several are shown as one change.
const span = (r) => { const ids = P.picked('log'); return { ids, to: ids[0], from: ids.length > 1 ? ids[ids.length - 1] : '' }; };
const showCommit = async (r) => {
  const s = span(r), mine = s.ids.join(), wide = mode === 'history';
  if (!s.to) { P.view('inside', { rows: [], empty: '' }); shown = null; showRows('', []); return; }
  const info = (await look(r, ['show', '-s', '--format=%an%x00%ae%x00%at%x00%P%x00%cn%x00%B', s.to])).output.split('\0'), up = (info[3] || '').split(' ')[0];
  const last = s.from ? (await look(r, ['show', '-s', '--format=%P', s.from])).output.trim().split(' ')[0] : up;
  r.view = { a: last || EMPTY, b: s.to, info, many: s.ids.length };
  const names = (await look(r, ['diff', '--name-status', '-z', '-M', r.view.a, r.view.b])).output.split('\0'), rows = [];
  if (!P || cur !== r || span(r).ids.join() !== mine) return;
  for (let i = 0; i + 1 < names.length; i++) { const k = names[i][0]; if (k === 'R' || k === 'C') { rows.push({ from: names[i + 1], path: names[i + 2], kind: 'R' }); i += 2; } else { rows.push({ path: names[i + 1], kind: k === 'T' ? 'M' : k }); i++; } }
  r.view.files = rows;
  if (wide) P.view('inside', { rows: rows.map(f => ({ id: f.path, text: f.path, side: f.kind, sideColor: TINT[f.kind] })), top: true, pick: [], empty: 'No files changed' });
  await showInside(r);
};
const showInside = async (r, all) => {
  const v = r.view, ids = mode === 'history' ? P.picked('inside') : [], f = v.files.filter(x => x.path === ids[0])[0], key = 'v:' + v.a + v.b + (f ? f.path : '');
  const now = () => P && cur === r && r.view === v && (mode !== 'history' || (P.picked('inside')[0] || '') === (ids[0] || ''));
  shown = null;
  if (f && PICTURE.test(f.path)) { const p = await pictures(r, f.kind === 'A' ? null : ['Before', v.a + ':' + (f.from || f.path)], f.kind === 'D' ? null : ['After', v.b + ':' + f.path], f.path); if (now()) showRows(key, [], { pictures: p }); return; }
  const x = await look(r, DIFF().concat([v.a, v.b, '--'], f ? [f.path].concat(f.from ? [f.from] : []) : []), { bytes: true });
  if (!now()) return;
  const i = v.info, top = v.many > 1 ? [{ id: 't', kind: 'title', text: plural(v.many, 'commit') + ' together' }] : [{ id: 't', kind: 'title', text: i[5].trim().split('\n')[0] }].concat(i[5].trim().split('\n').slice(1).map((l, n) => ({ id: 'm' + n, kind: 'note', text: l })), [{ id: 'w', kind: 'note', text: v.b.slice(0, 10) + '   ' + i[0] + ' <' + i[1] + '>   ' + when(+i[2]) + (i[4] !== i[0] ? '   committed by ' + i[4] : ''), copy: v.b }]);
  if (x.output.length > 8e6 && !all) top.push({ id: 'n', kind: 'note', text: 'Too big to show at once. Pick a file' });
  showRows(key, (f ? [] : top.concat([{ id: 'gap', kind: 'note', text: '' }])).concat(x.output.length > 8e6 && !all ? [] : diffRows(parseDiff(x.output), null, !f, all)));
};
// Rewrites the commits from the oldest one that changes. "plan" gets the commits, oldest first, and returns lines for git's to-do list.
const rewrite = async (r, saying, oldest, plan, files) => {
  if (r.op) { app.toast('Finish or abort the ' + r.op[1] + ' first'); return; }
  const c = (await look(r, ['rev-list', '--reverse', '--parents', oldest + '..HEAD'])).output.split('\n').filter(x => x), base = (await look(r, ['show', '-s', '--format=%P', oldest])).output.trim();
  if (base.indexOf(' ') > 0 || c.some(l => l.split(' ').length > 2)) { app.toast('There is a merge among these commits, so they can\'t be rearranged'); return; }
  const ids = [oldest].concat(c.map(l => l.split(' ')[0]));
  const pushed = await isPushed(r, oldest);
  if (pushed && !app.confirm('Some of these commits are already on the remote. Changing them means you will have to force push, which can disturb others who use this branch. Go on?')) return;
  r.rewroteWas = r.rewrote;
  const todo = TEMP + '-todo';
  app.writeText(todo, plan(ids).join('\n') + '\n');
  Object.keys(files || {}).forEach(k => app.writeText(k, files[k]));
  await work(r, saying, async () => {
    if (pushed) r.rewrote = r.head.branch;
    const slash = todo.replace(/\\/g, '/');
    if (await step(r, 'Couldn\'t do that', ['-c', 'rebase.missingCommitsCheck=ignore', 'rebase', '-i', '--autostash', '--no-autosquash'].concat(base ? [base] : ['--root']), { env: { GIT_SEQUENCE_EDITOR: 'cp "' + slash + '"' } })) r.said = 'Done';
    r.logHead = '';
  });
};
const messageStep = (file) => 'exec git commit --amend --no-verify --allow-empty -q --cleanup=whitespace -F "' + file.replace(/\\/g, '/') + '"';
const messageOf = async (r, id) => (await look(r, ['show', '-s', '--format=%B', id])).output.trim();
// A small tab to write a commit message in, for rewording and squashing.
const askMessage = (title, message, then) => {
  const i = message.indexOf('\n');
  app.panel({
    title, fields: [{ key: 's', label: 'Summary', value: i < 0 ? message : message.slice(0, i) }, { key: 'd', label: 'Description', type: 'area', value: i < 0 ? '' : message.slice(i).trim() }],
    buttons: [{ label: 'OK', run: async (v, p) => { if (!v.s.trim()) { p.status('Write a summary first'); return; } p.close(); if (P) P.front(); await then(v.s.trim() + (v.d.trim() ? '\n\n' + v.d.trim() : '') + '\n'); } }]
  });
};
const reword = async (r, id) => askMessage('Edit the message', await messageOf(r, id), (m) => { const f = TEMP + '-message'; return rewrite(r, 'Rewording', id, ids => { const l = ids.map(x => 'pick ' + x); l.splice(1, 0, messageStep(f)); return l; }, { [f]: m }); });
const squash = async (r, ids) => {  // newest first, into the oldest of them
  const old = ids[ids.length - 1], parts = [];
  for (const id of ids.slice().reverse()) parts.push(await messageOf(r, id));
  askMessage('Squash ' + ids.length + ' commits', parts[0] + '\n\n' + parts.slice(1).join('\n\n'), (m) => {
    const f = TEMP + '-message', rest = ids.slice(0, -1).reverse();
    return rewrite(r, 'Squashing', old, all => ['pick ' + old].concat(rest.map(x => 'fixup ' + x), [messageStep(f)], all.filter(x => x !== old && !rest.includes(x)).map(x => 'pick ' + x)), { [f]: m });
  });
};
const shift = async (r, id, up) => {
  const l = r.log.map(c => c.id), i = l.indexOf(id), low = up ? id : l[i + 1];
  if (!low || (up && i === 0)) return;
  await rewrite(r, 'Reordering', low, ids => { const k = ids.slice(); k.splice(0, 2, ids[1], ids[0]); return k.map(x => 'pick ' + x); });
};
const reset = (r, id, how, note) => { if (!note || app.confirm(note)) return work(r, 'Resetting', async () => { await must(r, 'Couldn\'t reset', ['reset', '-q', how, id]); if (r.head.upstream) r.rewrote = r.head.branch; }); };
const newTag = async (r, id) => {
  const n = app.ask('Tag ' + id.slice(0, 7) + ' as', '');
  if (!n || !clean(n)) return;
  await work(r, 'Tagging', () => must(r, 'Couldn\'t make the tag', ['tag', '-a', clean(n), '-m', clean(n), id])); r.logHead = ''; draw(r);
};
const pickTo = async (r, ids) => {  // copies commits to another branch and goes there
  const l = (await look(r, ['for-each-ref', '--sort=-committerdate', '--format=%(refname:short)', 'refs/heads'])).output.split('\n').filter(b => b && b !== r.head.branch).slice(0, 25);
  const go = async (args, name) => {
    if (r.files.length) { app.toast('Commit or stash your changes first'); return; }
    await work(r, 'Cherry-picking', async () => { await must(r, 'Couldn\'t switch to ' + name, args); if (await step(r, 'Couldn\'t cherry-pick', ['cherry-pick'].concat(ids.slice().reverse()))) r.said = 'Copied ' + plural(ids.length, 'commit') + ' to ' + name; });
  };
  await menu(l.map(b => [b, () => go(['switch', b], b)]).concat(['', ['New branch\u2026', async () => { const n = await askBranch(r, 'New branch from ' + r.main); if (n) await go(['switch', '--no-track', '-c', n, r.main], n); }]]));
};
const logMenu = (r) => {
  const ids = P.picked('log').filter(x => /^[0-9a-f]{40,}$/.test(x)), id = ids[0], c = r.log.filter(x => x.id === id)[0];
  if (!id) return;
  const top = id === r.head.oid, list = mode === 'history' && !r.query, i = r.log.indexOf(c), tags = c ? c.refs.filter(x => /^tag: /.test(x)).map(x => x.slice(5)) : [], own = list && ids.every(x => r.log.some(k => k.id === x));
  if (ids.length > 1) return menu([
    own && ['Squash ' + ids.length + ' commits\u2026', () => squash(r, ids)], ['Cherry-pick to another branch\u2026', () => pickTo(r, ids)],
    own && ['Revert these', () => work(r, 'Reverting', () => step(r, 'Couldn\'t revert', ['revert', '--no-edit'].concat(ids)))], '', ['Copy the hashes', () => { app.clipboard = ids.join('\n'); }]
  ]);
  return menu([
    own && top && ['Undo this commit', () => undoCommit(r)],
    own && ['Edit the message\u2026', () => reword(r, id)],
    own && !!r.log[i + 1] && ['Squash into the one below\u2026', () => squash(r, [id, r.log[i + 1].id])],
    own && i > 0 && ['Move up', () => shift(r, id, true)], own && !!r.log[i + 1] && ['Move down', () => shift(r, id, false)], '',
    own && ['Revert this commit', () => work(r, 'Reverting', () => step(r, 'Couldn\'t revert', ['revert', '--no-edit'].concat(c.up.length > 1 ? ['-m', '1'] : [], [id])))],
    ['Cherry-pick to another branch\u2026', () => pickTo(r, ids)],
    !own && ['Cherry-pick to ' + branchName(r), () => work(r, 'Cherry-picking', () => step(r, 'Couldn\'t cherry-pick', ['cherry-pick', id]))], '',
    own && !top && ['Go back to here, keep the changes', () => reset(r, id, '--mixed')],
    own && !top && ['Go back to here, drop the changes\u2026', () => reset(r, id, '--hard', 'Drop every commit after this one, and any changes that aren\'t committed? Git keeps dropped commits for some weeks, but uncommitted changes are lost.')],
    ['Check out this commit', () => switchTo(r, id.slice(0, 7), ['switch', '--detach', id])], '',
    ['New branch from here\u2026', () => newBranch(r, id)], ['Tag this commit\u2026', () => newTag(r, id)]
  ].concat(tags.map(t => ['Delete the tag ' + t, async () => { if (app.confirm('Delete the tag ' + t + ' on this PC?')) { await work(r, 'Deleting the tag', () => must(r, 'Couldn\'t delete the tag', ['tag', '-d', t])); r.logHead = ''; draw(r); } }]),
    r.remote ? tags.map(t => ['Push the tag ' + t, () => work(r, 'Pushing the tag', () => must(r, 'Couldn\'t push the tag', ['push', r.remote, 'refs/tags/' + t]))]) : [], [
      '', ['Copy the hash', () => { app.clipboard = id; }], r.web && !(r.fresh && r.fresh[id]) && ['Show on ' + r.web.host, () => app.open(r.web.url + '/commit/' + id)]
    ]));
};

// ---------- GitHub ----------
let hub = false;
const gh = (args, o) => app.exec(['gh'].concat(args), Object.assign({}, o, { env: { GH_PROMPT_DISABLED: '1', NO_COLOR: '1', GH_NO_UPDATE_NOTIFIER: '1' } }));
const ghMust = async (r, title, args, o) => { const x = await gh(args, Object.assign({ cwd: r ? r.root : undefined }, o)); if (x.code) throw new Problem(title, /auth login|not logged/i.test(x.error) ? 'You aren\'t signed in to GitHub. Tools > Git > Sign in to GitHub does that.' : (x.error + '\n' + x.output).trim()); return x.output; };
const checksOf = (p) => {
  const c = p.statusCheckRollup || [], state = (x) => x.conclusion || x.state || x.status || '';
  const bad = c.filter(x => /FAIL|ERROR|TIMED|CANCEL|ACTION/i.test(state(x))).length, on = c.filter(x => !/SUCCESS|NEUTRAL|SKIP|FAIL|ERROR|TIMED|CANCEL|ACTION/i.test(state(x))).length;
  return !c.length ? { word: p.isDraft ? 'Draft' : '', color: GRAY } : bad ? { word: bad + ' failed', color: DEL } : on ? { word: on + ' running', color: MOD } : { word: 'Passed', color: NEW };
};
const loadPrs = async (r) => {
  const x = await gh(['pr', 'list', '--limit', '60', '--json', 'number,title,body,headRefName,baseRefName,author,isDraft,url,statusCheckRollup,reviewDecision,createdAt'], { cwd: r.root });
  if (x.code) { r.prs = []; return; }
  try { r.prs = JSON.parse(x.output); } catch (e) { r.prs = []; }
  if (r === cur && mode === 'branches') { branchRows(r); if ((P.picked('branches')[0] || '').startsWith('pr:')) showPr(r, findPr(r, P.picked('branches')[0])); }
};
const showPr = (r, p) => {
  if (!p) return;
  const note = (id, t, color) => ({ id, kind: 'note', text: t, color }), done = { APPROVED: 'Approved', CHANGES_REQUESTED: 'Changes requested', REVIEW_REQUIRED: 'Waiting for a review' }[p.reviewDecision];
  shown = null;
  showRows('pr:' + p.number, [{ id: 't', kind: 'title', text: '#' + p.number + ' ' + p.title }, note('w', p.author.login + ' wants to merge ' + p.headRefName + ' into ' + p.baseRefName + (p.isDraft ? '   Draft' : '') + (done ? '   ' + done : '')), note('g', '')]
    .concat((p.statusCheckRollup || []).map((c, i) => { const s = c.conclusion || c.state || c.status || ''; return note('c' + i, (c.name || c.context || 'Check') + ':  ' + s.toLowerCase().replace(/_/g, ' '), /FAIL|ERROR|TIMED|CANCEL|ACTION/.test(s) ? DEL : /SUCCESS/.test(s) ? NEW : /NEUTRAL|SKIP/.test(s) ? undefined : MOD); }), [note('g2', '')], ((p.body || '').replace(/<!--[\s\S]*?-->/g, '').trim() || 'No description').split(/\r?\n/).map((l, i) => note('b' + i, l))));
};
const checkoutPr = async (r, p) => { if (p) await switchToPr(r, p); };
const switchToPr = async (r, p) => {
  const go = () => work(r, 'Checking out #' + p.number, async () => { await ghMust(r, 'Couldn\'t check out the pull request', ['pr', 'checkout', String(p.number)]); r.said = 'Now on #' + p.number; });
  if (!r.files.length) return go();
  await menu([['Bring my changes', go], ['Leave my changes on ' + branchName(r), async () => { if (await stash(r, true)) await go(); }]]);
};
const prMenu = (r, p) => {
  if (!p) return;
  const runs = {};
  (p.statusCheckRollup || []).forEach(c => { const m = /\/actions\/runs\/(\d+)/.exec(c.detailsUrl || ''); if (m && /FAIL|TIMED|CANCEL/.test(c.conclusion || '')) runs[m[1]] = true; });
  return menu([['Check out #' + p.number, () => checkoutPr(r, p)], ['Open on GitHub', () => app.open(p.url)], Object.keys(runs).length && ['Run the failed checks again', () => work(r, 'Starting the checks', async () => { for (const k of Object.keys(runs)) await ghMust(r, 'Couldn\'t start the checks', ['run', 'rerun', k, '--failed']); r.prsAt = 0; })], ['Refresh', () => { r.prsAt = Date.now(); return loadPrs(r); }], ['Copy the link', () => { app.clipboard = p.url; }]]);
};
const createPr = async (r, b) => {
  const name = b ? (b.local ? b.name : b.name.slice(b.name.indexOf('/') + 1)) : r.head.branch;
  if (name === r.head.branch && (!r.head.ab || r.head.ahead)) { if (!await push(r)) return; }
  else if (b && b.local && !b.upstream) { if (!await work(r, 'Publishing ' + name, () => must(r, 'Couldn\'t publish the branch', ['push', '--set-upstream', r.remote, name]))) return; }
  app.open(r.web.url + '/compare/' + encodeURIComponent(r.main) + '...' + encodeURIComponent(name) + '?expand=1');
};
const publish = async (r) => {
  if (!hub) { addRemote(r); return; }
  if (!r.head.oid) { app.toast('Make a first commit before publishing'); return; }
  const x = await gh(['api', 'user', '-q', '.login']);
  if (x.code) { signIn(); return; }
  const o = await gh(['api', 'user/orgs', '-q', '.[].login']), me = x.output.trim();
  app.panel({
    title: 'Publish to GitHub',
    fields: [{ key: 'name', label: 'Name', value: leaf(r.root).replace(/[^\w.-]+/g, '-') }, { key: 'about', label: 'Description' }, { key: 'owner', label: 'Account', type: 'choice', options: [me].concat(o.code ? [] : o.output.split('\n').filter(k => k)), value: me }, { key: 'hide', label: 'Private', type: 'check', value: true }],
    buttons: [{ label: 'Publish', run: async (v, p) => {
      p.status('Publishing\u2026');
      const ok = await work(r, 'Publishing', async () => { await ghMust(r, 'Couldn\'t publish', ['repo', 'create', v.owner + '/' + v.name.trim(), v.hide ? '--private' : '--public', '--source', r.root, '--remote', 'origin', '--push'].concat(v.about.trim() ? ['--description', v.about.trim()] : [])); r.said = 'Published'; });
      if (ok) p.close(); else p.status(first(r.lastTrouble.split('\n').slice(1).join('\n')) || 'It didn\'t work');
    } }]
  });
};
const signIn = () => app.run(['gh', 'auth', 'login', '--web', '--git-protocol', 'https'], { title: 'Sign in to GitHub' });
const addRemote = (r) => { const u = app.ask('Address of the remote repository', ''); if (u && u.trim()) work(r, 'Adding the remote', () => must(r, 'Couldn\'t add the remote', ['remote', 'add', 'origin', u.trim()])); };
const HOME = () => app.store.get('folder', '') || (app.pane.path && !rootOf(app.pane.path) ? app.pane.path : app.env('USERPROFILE'));
const clone = () => {
  let all = [];
  const list = (p, q) => { q = q.trim().toLowerCase(); const l = /[:\\]/.test(q) ? [] : all.filter(x => x.name.toLowerCase().includes(q)); p.view('repos', { rows: l.map(x => ({ id: x.name, text: x.name, icon: x.hide ? '\uE72E' : ICON.remote, color: GRAY, side: x.about.slice(0, 80) })), empty: hub ? (all.length ? 'Paste an address, or type part of a name' : 'Reading your repositories\u2026') : 'Paste the address of a repository above' }); };
  const go = async (v, p) => {
    const pick = p.picked('repos')[0], typed = v.url.trim(), x = all.filter(k => k.name === (pick || typed))[0];
    const url = x ? x.url : /^[\w.-]+\/[\w.-]+$/.test(typed) ? 'https://github.com/' + typed + '.git' : typed, to = v.to.trim().replace(/\\+$/, '');
    if (!url || /^-/.test(url)) { p.status('Pick a repository or paste its address'); return; }
    if (!to) { p.status('Choose a folder to put it in'); return; }
    const dest = to + '\\' + leaf(url.replace(/[\/\\]+$/, '').replace(/:/g, '/')).replace(/\.git$/, '');
    if (app.exists(dest)) { p.status(dest + ' already exists'); return; }
    app.store.set('folder', to); app.mkdir(to); p.close();
    const z = await app.run(['git', 'clone', '--progress', '--recurse-submodules', '--', url, dest], { title: 'Clone', cwd: to });
    if (z.code) { app.toast('The clone failed. The console says why'); return; }
    forget(); app.pane.go(dest); open();
  };
  const p = app.panel({
    title: 'Clone a repository', height: 320,
    fields: [{ key: 'url', at: 'over:repos', hint: 'Address, owner/name, or part of a name' }, { key: 'to', at: 'under:repos', value: HOME(), hint: 'Folder to put it in' }, { key: 'go', type: 'button', at: 'right', value: 'Clone', main: true }, { key: 'pick', type: 'button', at: 'right', value: 'Put it in this folder', plain: true }],
    views: [{ key: 'repos', many: false }], change: (v, p) => { if (v.url !== p.last) { p.last = v.url; list(p, v.url); } },
    cell: (k, v, p) => { if (k === 'pick') p.set('to', app.pane.path); else return go(p.values, p); }, view: (what, k, ids, more, p) => { if (what === 'open') return go(p.values, p); }
  });
  list(p, '');
  if (hub) gh(['api', 'user/repos?per_page=100&sort=pushed', '--paginate', '-q', '.[] | [.full_name, .clone_url, (.private|tostring), (.description // "")] | @tsv']).then(x => { all = x.code ? [] : x.output.split('\n').filter(l => l).map(l => l.split('\t')).map(w => ({ name: w[0], url: w[1], hide: w[2] === 'true', about: w[3] || '' })); if (x.code) p.status('Couldn\'t list your repositories. Pasting an address still works'); list(p, p.values.url || ''); });
};
const create = (here) => {
  const RULES = ['None', 'Node', 'Python', 'VisualStudio', 'C++', 'Java', 'Rust', 'Go', 'Unity', 'UnrealEngine'], TERMS = { None: '', MIT: 'mit', 'Apache 2.0': 'apache-2.0', 'GPL 3.0': 'gpl-3.0', 'Unlicense': 'unlicense' };
  const dir = app.pane.path;
  app.panel({
    title: 'Create a repository',
    fields: [{ key: 'to', label: 'In', type: 'folder', value: here ? dir.slice(0, dir.lastIndexOf('\\')) || dir : HOME() }, { key: 'name', label: 'Name', value: here ? leaf(dir) : '' }, { key: 'about', label: 'Description' }, { key: 'readme', label: 'Add a README', type: 'check', value: !here }]
      .concat(hub ? [{ key: 'rules', label: 'Ignore rules for', type: 'choice', options: RULES, value: 'None' }, { key: 'terms', label: 'License', type: 'choice', options: Object.keys(TERMS), value: 'None' }] : []),
    change: (v, p) => { const d = v.to.replace(/\\+$/, '') + '\\' + v.name.trim(); p.status(!v.name.trim() ? '' : app.exists(d + '\\.git') ? 'There is already a repository in ' + d : app.exists(d) ? 'Uses the folder that is there, and leaves its files alone' : 'Makes ' + d); },
    buttons: [{ label: 'Create', run: async (v, p) => {
      const name = v.name.trim(), d = v.to.trim().replace(/\\+$/, '') + '\\' + name, made = [];
      if (!name || /[\/:*?"<>|]/.test(name)) { p.status('Give it a name that Windows allows'); return; }
      if (app.exists(d + '\\.git')) { p.status('There is already a repository there'); return; }
      app.mkdir(d);
      const git = (args) => app.exec(['git'].concat(args), { cwd: d, env: COMMON }), put = (f, t) => { if (!app.exists(d + '\\' + f)) { app.writeText(d + '\\' + f, t); made.push(f); } };
      const x = await git(['init', '-b', ((await git(['config', 'init.defaultBranch'])).output || 'main').trim() || 'main']);
      if (x.code) { p.status(first(x.error)); return; }
      if (v.readme) put('README.md', '# ' + name + '\n' + (v.about.trim() ? '\n' + v.about.trim() + '\n' : ''));
      if (v.rules && v.rules !== 'None') { const t = await gh(['api', 'gitignore/templates/' + encodeURIComponent(v.rules), '-q', '.source']); if (!t.code) put('.gitignore', t.output); }
      if (v.terms && TERMS[v.terms]) { const t = await gh(['api', 'licenses/' + TERMS[v.terms], '-q', '.body']), who = (await git(['config', 'user.name'])).output.trim(); if (!t.code) put('LICENSE', t.output.replace(/\[year\]/g, new Date().getFullYear()).replace(/\[fullname\]/g, who)); }
      if (made.length) { await git(['add', '--'].concat(made)); const c = await git(['commit', '-m', 'Initial commit', '--'].concat(made)); if (c.code) app.toast('The first commit wasn\'t made: ' + first(c.error)); }
      p.close(); forget(); app.pane.go(d); await app.sleep(100); await visit(); open('changes');
    } }]
  });
};
const settings = (r) => {
  const c = r.config || {}, p = r.root + '\\.gitignore';
  app.panel({
    title: 'Git settings', height: 240,
    fields: [
      { key: 'name', label: 'Your name', value: c['user.name'] || '' }, { key: 'email', label: 'Your email', value: c['user.email'] || '' }, { key: 'here', label: 'Only for this repository', type: 'check', value: false },
      { key: 'url', label: 'Remote', value: r.remotes[r.remote] || '', hint: 'https://github.com/owner/name.git' }, { key: 'fetch', label: 'Look for new commits by itself', type: 'check', value: opts.fetch },
      { key: 'ignore', label: 'Ignored files', type: 'area', value: app.exists(p) ? app.readText(p) : '' }
    ],
    buttons: [{ label: 'Save', run: async (v, t) => {
      opts.fetch = v.fetch; saveOpts();
      const ok = await work(r, 'Saving', async () => {
        const where = v.here ? '--local' : '--global';
        if (v.name.trim() && (v.name.trim() !== c['user.name'] || v.here)) await must(r, 'Couldn\'t save the name', ['config', where, 'user.name', v.name.trim()]);
        if (v.email.trim() && (v.email.trim() !== c['user.email'] || v.here)) await must(r, 'Couldn\'t save the email', ['config', where, 'user.email', v.email.trim()]);
        const url = v.url.trim();
        if (url && url !== (r.remotes[r.remote] || '')) await must(r, 'Couldn\'t save the remote', r.remote ? ['remote', 'set-url', r.remote, url] : ['remote', 'add', 'origin', url]);
        const was = app.exists(p) ? app.readText(p).replace(/\r/g, '') : '';
        if (v.ignore !== was) app.writeText(p, /\r\n/.test(app.exists(p) ? app.readText(p) : '') ? v.ignore.replace(/\n/g, '\r\n') : v.ignore);
      });
      if (ok) { t.close(); if (P) P.front(); }
    } }]
  });
};
const coAuthor = async (r) => {
  const l = (await look(r, ['shortlog', '-sne', '-n', '1000', 'HEAD'])).output.split('\n').map(x => x.replace(/^\s*\d+\s+/, '').trim()).filter(x => x && !x.includes((r.config || {})['user.email'] || '\u0001')).slice(0, 30);
  const add = (who) => { const d = P.values.desc.replace(/\s+$/, ''); P.set('desc', d + (d ? (/\nCo-authored-by: .*$/.test('\n' + d) ? '\n' : '\n\n') : '') + 'Co-authored-by: ' + who); keep(r); };
  await menu(l.map(x => [x, () => add(x)]).concat(['', ['Someone else\u2026', () => { const n = app.ask('Name <email>', ''); if (n && /<.+@.+>/.test(n)) add(n.trim()); else if (n) app.toast('Write it as Name <email>'); }]]));
};
const moreMenu = (r) => {
  if (!r) return menu([scan && scan.list.length > 0 && ['Fetch all', () => fetchAll(scan.list), { off: !!scan.bulk }], scan && scan.list.some(canPull) && ['Pull all that are behind', () => pullAll(scan.list), { off: !!scan.bulk }], scan && ['Look for repositories again', lookAgain], '', ['Clone a repository\u2026', clone], ['Create a repository\u2026', () => create(false)], hub && ['Sign in to GitHub', signIn]], 'button');
  const h = r.head, pr = (r.prs || []).filter(p => p.headRefName === h.branch)[0];
  return menu([
    r.remote && ['Fetch', () => fetch(r)], r.remote && h.ab && ['Pull', () => pull(r)], r.remote && h.ab && ['Pull and put my commits on top', () => pull(r, true)], r.remote && h.branch && h.oid && ['Push', () => push(r)], r.remote && h.ab && h.ahead > 0 && ['Force push\u2026', () => push(r, true)], '',
    r.op && r.op[1] !== 'merge' && ['Skip this commit', () => work(r, 'Skipping', () => step(r, 'Couldn\'t skip', [r.op[1], '--skip']))],
    r.files.length > 0 && !r.op && h.oid && ['Stash all changes', () => stash(r)], r.files.length > 0 && !r.op && ['Discard all changes\u2026', () => discard(r, r.files)], h.oid && !r.op && ['Undo the last commit', () => undoCommit(r)], ['Add a co-author\u2026', () => coAuthor(r), { off: mode !== 'changes' || !h.oid }], '',
    ['New branch\u2026', () => newBranch(r)], onGitHub(r) && h.branch && (pr ? ['Open pull request #' + pr.number, () => app.open(pr.url)] : h.branch !== r.main && ['Create a pull request', () => createPr(r)]), r.web && ['Show on ' + r.web.host, () => app.open(r.web.url)], '',
    ['Hide changes in spacing', () => { blind = !blind; again(r); }, { on: blind }], ['Show whole files', () => { whole = !whole; again(r); }, { on: whole }], '',
    ['Go to the top folder', () => app.pane.go(r.root)], ['Run git in the console', () => app.run(['cmd', '/k', 'git status'], { title: 'git', cwd: r.root })], ['Clone a repository\u2026', clone], ['Create a repository\u2026', () => create(false)], ['Settings for Git\u2026', () => settings(r)], ['Refresh', () => { r.prsAt = 0; r.logHead = ''; r.git = null; shownKey = ''; return refresh(r, true); }]
  ], 'button');
};
const again = (r) => { shown = null; if (mode === 'changes') showFile(r); else if (r.view) showInside(r); };

// ---------- what the user does ----------
const pressed = async (k) => {
  const r = cur;
  if (k === 'start') return create(true);
  if (k === 'clone') return clone();
  if (k === 'more') return moreMenu(r);
  if (k === 'all') { stay = null; return follow(); }
  if (k === 'sync' && !r) return fetchAll(scan ? scan.list : []);
  if (k === 'pulls') return pullAll(scan ? scan.list : []);
  if (!r) return;
  if (k === 'changes' || k === 'history') { if (shownKey === 'trouble') shownKey = ''; setMode(k); }
  if (k === 'branch') setMode(mode === 'branches' ? 'changes' : 'branches');
  if (k === 'sync') return syncOf(r).run();
  if (k === 'commit' || k === 'enter') { if (mode === 'changes') return commit(r); }
  if (k === 'undo') return undoCommit(r);
  if (k === 'go') return goOn(r);
  if (k === 'abort') return abort(r);
};
const fileMenu = (r, ids) => {
  if (ids[0] && ids[0].startsWith('stash:')) return menu([['Restore these changes', () => unstash(r, ids[0].slice(6))], ['Delete this stash', () => dropStash(r, ids[0].slice(6))]]);
  const l = r.files.filter(f => ids.includes(f.path)), f = l[0], bad = l.filter(x => x.kind === 'U'), s = sides(r), ext = f && /\.[^.\/]+$/.exec(leaf(f.path)), dir = f && f.path.lastIndexOf('/') > 0 ? f.path.slice(0, f.path.lastIndexOf('/')) : '';
  if (!f) return menu([r.files.length > 0 && canTick(r) && ['Tick all', () => { r.off = {}; tickRows(r); shown = null; showFile(r); }], r.files.length > 0 && canTick(r) && ['Untick all', () => { r.files.forEach(x => { r.off[x.path] = true; }); tickRows(r); shown = null; showFile(r); }]]);
  return menu([
    bad.length > 0 && ['Use the version from ' + s[0], () => take(r, bad, true)], bad.length > 0 && ['Use the version from ' + s[1], () => take(r, bad, false)],
    bad.length > 0 && ['Mark as resolved', () => work(r, 'Resolving', () => must(r, 'Couldn\'t mark it as resolved', ['add', '-A', '--'].concat(bad.map(x => x.path))))], '',
    l.length === 1 && f.kind !== 'D' && ['Open', () => app.open(at(r, f.path))], l.length === 1 && ['Show in its folder', () => { app.pane.go(dir ? at(r, dir) : r.root); app.sleep(300).then(() => app.pane.select([leaf(f.path)])); }],
    l.length === 1 && !f.loose && ['History of this file', () => fileHistory(r, f.path)], '',
    !bad.length && ['Discard changes\u2026', () => discard(r, l)],
    ['Ignore ' + (l.length === 1 ? 'this file' : 'these files'), () => ignore(r, l.map(x => escaped(x.path))), { off: !l.every(x => x.loose) }], ext && ['Ignore all ' + ext[0] + ' files', () => ignore(r, ['*' + ext[0]])], dir && ['Ignore the folder ' + dir, () => ignore(r, [escaped(dir) + '/'])], '',
    canTick(r) && ['Tick all', () => { r.off = {}; tickRows(r); shown = null; showFile(r); }], canTick(r) && ['Untick all', () => { r.files.forEach(x => { r.off[x.path] = true; }); tickRows(r); shown = null; showFile(r); }],
    ['Copy the path', () => { app.clipboard = l.map(x => at(r, x.path)).join('\r\n'); }]
  ]);
};
const fileHistory = (r, path) => { open('history'); r.query = 'path:' + (/\s/.test(path) ? '"' + path + '"' : path); r.log = []; r.logHead = ''; P.set('search', r.query); drawLog(r); };
const acted = async (what, k, ids, more) => {
  const r = cur;
  if (what === 'size') { Object.assign(shares, more); app.store.set('shares', shares); return; }
  if (k === 'repos' && !r) {
    if (what === 'pick') { if (shownKey === 'trouble') shownKey = ''; return showRepo(); }
    if (what === 'open') { const x = scan && scan.list.filter(y => y.root === more)[0]; if (x) openRepo(x); return; }
    if (what === 'menu') return repoMenu(ids);
    return;
  }
  if (!r) return;
  if (k === 'files') {
    if (what === 'pick') { shownKey = shownKey === 'trouble' ? '' : shownKey; return showFile(r); }
    if (what === 'tick') { ids.forEach(id => { if (more) delete r.off[id]; else r.off[id] = true; }); drawCommit(r); shown = null; return showFile(r); }
    if (what === 'menu') return fileMenu(r, ids);
    if (what === 'delete') { const l = r.files.filter(f => ids.includes(f.path)); if (l.length && !r.op) return discard(r, l); if (ids[0].startsWith('stash:')) return dropStash(r, ids[0].slice(6)); }
    if (what === 'open') {
      if (more === 'trust') { if (app.confirm('Trust ' + r.root + '? Git will then run what its settings and hooks say, so only do this for repositories you know.')) { await app.exec(['git', 'config', '--global', '--add', 'safe.directory', r.root.replace(/\\/g, '/')], { cwd: r.root }); await refresh(r, true); } return; }
      if (String(more).startsWith('stash:')) return unstash(r, more.slice(6));
      const f = r.files.filter(x => x.path === more)[0]; if (f && f.kind !== 'D') app.open(at(r, f.path));
    }
  }
  if (k === 'diff') {
    if (what === 'tick') return tickLines(ids, more);
    if (what === 'open' && more === 'all') return mode === 'changes' ? showFile(r, true) : showInside(r, true);
    if (what === 'menu') { const own = shown && shown.f && shown.f.kind !== 'U' && !r.op && !blind && !(shown.files[0] || {}).binary, some = own && ids.some(id => /^[hl]:/.test(id)); return menu([some && ['Discard ' + (ids.length === 1 && ids[0][0] === 'h' ? 'this part' : 'these lines') + '\u2026', () => discardLines(ids)], some && more && ['Discard this whole part\u2026', () => discardLines(['h:' + String(more).split(':').slice(1, 3).join(':')])], '', shownKey === 'trouble' && ['Copy the message', () => { app.clipboard = r.lastTrouble; }], ['Hide changes in spacing', () => { blind = !blind; again(r); }, { on: blind }], ['Show whole files', () => { whole = !whole; again(r); }, { on: whole }]]); }
  }
  if (k === 'log') {
    if (what === 'pick') return showCommit(r);
    if (what === 'more') return moreLog(r);
    if (what === 'menu') return logMenu(r);
  }
  if (k === 'inside') {
    if (what === 'pick') return showInside(r);
    const f = r.view && r.view.files.filter(x => x.path === ids[0])[0];
    if (what === 'open' && f && app.exists(at(r, f.path))) app.open(at(r, f.path));
    if (what === 'menu' && f) return menu([app.exists(at(r, f.path)) && ['Open the current file', () => app.open(at(r, f.path))], ['History of this file', () => fileHistory(r, f.path)], f.kind !== 'D' && ['Save this version as\u2026', async () => { const n = app.ask('Save as', at(r, f.path).replace(/(\.[^.\\]*)?$/, ' ' + r.view.b.slice(0, 7) + '$1')); if (n && (!app.exists(n) || app.confirm(leaf(n) + ' exists. Replace it?'))) { const x = await look(r, ['cat-file', '--filters', r.view.b + ':' + f.path], { saveTo: n }); app.toast(x.code ? first(x.error) : 'Saved ' + leaf(n)); } }], r.web && ['Show on ' + r.web.host, () => app.open(r.web.url + '/blob/' + r.view.b + '/' + encodeURI(f.path))], ['Copy the path', () => { app.clipboard = at(r, f.path); }]]);
  }
  if (k === 'branches') {
    if (what === 'pick') { P.view('log', { rows: [], pick: [] }); return compare(r); }
    if (what === 'open') return openBranch(r, more);
    if (what === 'menu') return branchMenu(r, ids[0]);
    if (what === 'delete') { const b = findBranch(r, ids[0]); if (b && b.name !== r.head.branch) return deleteBranch(r, b); if (ids[0].startsWith('stash:')) return dropStash(r, ids[0].slice(6)); }
  }
};

// ---------- the file list's right-click menu ----------
const chosen = (items) => { const r = items.length && repoOf(items[0].path.slice(0, items[0].path.lastIndexOf('\\'))); if (!r || !r.sig) return null; const l = items.map(i => within(r, i.path)); return { r, l, files: r.files.filter(f => l.some(p => f.path === p || f.path.startsWith(p + '/'))) }; };
const entry = (label, fit, go) => app.menu({ label, group: 'Git', when: (items) => { const c = chosen(items); return !!c && !!fit(c, items); }, run: (items) => { const c = chosen(items); if (c) return go(c, items); } });
entry('Show the changes', c => c.files.length, c => { open('changes'); P.view('files', { pick: c.files.map(f => f.path) }); return showFile(c.r); });
entry('Commit only this', c => c.files.length && !c.r.op, c => { c.r.off = {}; c.r.files.forEach(f => { if (!c.files.includes(f)) c.r.off[f.path] = true; }); open('changes'); draw(c.r); P.focus('summary'); });
entry('History', (c, items) => items.length === 1 && c.r.head.oid && !c.files.some(f => f.loose && f.path === c.l[0]), c => fileHistory(c.r, c.l[0]));
entry('Discard changes\u2026', c => c.files.length && !c.r.op, c => discard(c.r, c.files));
entry('Ignore', c => c.files.length && c.files.every(f => f.loose), (c, items) => ignore(c.r, c.l.map((p, i) => escaped(p) + (items[i].isDir ? '/' : ''))));
entry('Show on the web', (c, items) => items.length === 1 && c.r.web && c.r.head.upstream && !c.files.some(f => f.loose && f.path === c.l[0]), (c, items) => app.open(c.r.web.url + (items[0].isDir ? '/tree/' : '/blob/') + encodeURI(c.r.head.upstream.slice(c.r.remote.length + 1) + '/' + c.l[0])));
app.menu({ label: 'Open this repository', group: 'Git', when: (items) => items.length === 1 && items[0].isDir && app.exists(items[0].path + '\\.git'), run: ([i]) => openRepo(repoAt(i.path)) });
const command = (title, f, key) => app.command({ title, key, group: 'Git', run: f }), inRepo = (f) => async () => { const r = target(); if (!r) { app.toast('This folder isn\'t in a Git repository'); return; } open(); if (!r.sig) await refresh(r); return f(r); };
command('Git history', inRepo(() => setMode('history')));
command('Git branches', inRepo(() => setMode('branches')));
command('Git fetch', inRepo(fetch)); command('Git pull', inRepo(r => pull(r))); command('Git push', inRepo(r => push(r)));
command('New Git branch', inRepo(r => newBranch(r))); command('Stash all changes', inRepo(r => stash(r)));
command('Clone a repository', clone); command('Create a repository', () => create(false));
app.exec(['gh', '--version']).then(x => { hub = !x.code; if (hub) command('Sign in to GitHub', signIn); }, () => {});
const old = app.store.get('temp', '');  // index copies and pictures from the last time
if (/\\tandem-git-\w+$/.test(old)) app.exec(['cmd', '/c', 'del', '/q', old + '-*']);
app.store.set('temp', TEMP);
quietFetch();
