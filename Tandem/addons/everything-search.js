// Toolbar search box. Its arrow picks what does the searching and how names are matched. With Everything, start with * to search every drive.
const ENGINES = [
  { id: 'everything', label: 'Everything: this folder', hint: 'Everything in {folder}' },
  { id: 'everywhere', label: 'Everything: all drives', hint: 'Everything on all drives' },
  { id: 'windows', label: 'Windows Search: names and contents', hint: 'Windows Search in {folder}' },
  { id: 'tandem', label: 'Tandem: look through this folder', hint: 'Files in {folder}' }
];
const OPTIONS = [['matchCase', 'Match case'], ['wholeWords', 'Whole words only'], ['regex', 'Regular expression'], ['ignoreAccents', 'Ignore accents'], ['matchPath', 'Search the whole path']];
const MAX = 5000, WALK = 100000;
let engine = ENGINES.filter(e => e.id === app.store.get('engine', ''))[0] || ENGINES[0], turn = 0;
const opt = Object.assign({ ignoreAccents: true }, app.store.get('options', {}));
const inside = (dir) => dir.replace(/\\?$/, '\\');
const plain = (s) => s.normalize('NFD').replace(/[\u0300-\u036f]/g, '');

async function everything(text, dir) {
  // Regular expressions are quoted so that | and spaces reach them. File names can't contain quotes.
  const words = opt.regex ? 'regex:"' + text.replace(/"/g, '') + '"' : '<' + text + '>';
  const found = await app.everything((dir ? 'nocase:noww:"' + inside(dir) + '" ' : '') + words, { max: MAX, matchCase: opt.matchCase, wholeWords: opt.wholeWords && !opt.regex, matchPath: opt.matchPath, matchAccents: !opt.ignoreAccents });
  return { paths: found, more: found.length === MAX };
}

// Asks the Windows index. The text travels in a file, so it can't be mistaken for a command.
async function windows(text, dir) {
  const q = (s) => s.replace(/'/g, "''");
  const words = text.replace(/"/g, ' ').split(/\s+/).filter(x => /[^*?]/.test(x)).map(w => {
    const bare = w.replace(/[*?]/g, '');
    const like = q(w).replace(/[\[%_]/g, '[$&]').replace(/\*/g, '%').replace(/\?/g, '_');
    return "(System.FileName LIKE '" + (/[*?]/.test(w) ? like : '%' + like + '%') + "'" + (/[*?]/.test(w) ? '' : " OR CONTAINS(*, '\"" + q(bare) + "*\"')") + ')';
  });
  if (!words.length) return { paths: [] };
  const sql = 'SELECT TOP ' + MAX + " System.ItemUrl FROM SystemIndex WHERE SCOPE='file:" + q(dir.replace(/\\/g, '/')) + "' AND " + words.join(' AND ');
  const r = await app.run(['powershell', '-NoProfile', '-Command', "$ErrorActionPreference='Stop';[Console]::OutputEncoding=[Text.Encoding]::UTF8;$q=@(Get-Content -LiteralPath '" + q(app.listFile([sql])) + "' -Encoding UTF8)[0];$c=New-Object -ComObject ADODB.Connection;$c.Open(\"Provider=Search.CollatorDSO;Extended Properties='Application=Windows'\");$r=$c.Execute($q);while(-not $r.EOF){$r.Fields.Item(0).Value;$r.MoveNext()}"], { title: 'Windows Search', show: 'hidden' });
  if (r.code) { app.log(r.output); throw new Error("Windows Search couldn't answer (see data/addon-log.txt)"); }
  const paths = r.output.split(/\r?\n/).filter(x => /^file:/i.test(x)).map(x => x.slice(5).replace(/\//g, '\\'));
  return { paths, more: paths.length === MAX, note: paths.length ? '' : ' (only folders Windows indexes are covered)' };
}

// Builds a test for names. Words can be in any order, "quotes" keep them together, and * and ? are wildcards.
function matcher(text) {
  const flat = (s) => opt.ignoreAccents ? plain(s) : s, flags = opt.matchCase ? '' : 'i';
  if (opt.regex) { const x = new RegExp(text, flags); return (s) => x.test(flat(s)); }
  const all = (text.match(/"[^"]*"|\S+/g) || []).map(w => flat(w.replace(/"/g, ''))).filter(w => w).map(w => {
    const wild = /[*?]/.test(w), body = w.replace(/[.+^${}()|[\]\\]/g, '\\$&').replace(/\*/g, '.*').replace(/\?/g, '.'), edge = '[^0-9A-Za-z_\\u00c0-\\uffff]';
    return new RegExp(wild ? '^' + body + '$' : opt.wholeWords ? '(^|' + edge + ')' + body + '($|' + edge + ')' : body, flags);
  });
  return (s) => { s = flat(s); return all.every(x => x.test(s)); };
}
async function tandem(text, dir) {
  const test = matcher(text);
  // One word narrows the walk. Letters that can carry an accent are left open.
  const w = opt.regex || opt.matchPath ? '' : (text.match(/"[^"]*"|\S+/g) || []).map(x => x.replace(/["]/g, '')).sort((a, b) => b.length - a.length)[0] || '';
  const names = w && !/;/.test(w) ? (/[*?]/.test(w) ? w : '*' + w + '*').replace(opt.ignoreAccents ? /[aceinosuyz]|[^\x00-\x7f]/gi : /$^/, '?') : '';
  const found = await app.find({ dirs: dir, names, kind: 'both', limit: WALK });
  const paths = found.filter(f => test(opt.matchPath ? f.path : f.name)).map(f => f.path);
  return { paths, note: found.length >= WALK ? ' (stopped early: the folder is very big)' : '' };
}

async function run(text) {
  const all = text.charAt(0) === '*' && /^every/.test(engine.id) && !opt.regex, mine = ++turn, pane = app.pane, dir = pane.path;
  const id = all ? 'everywhere' : engine.id;
  if (all) text = text.slice(1);
  if (!dir && (id === 'windows' || id === 'tandem')) return app.toast('Open a folder first');
  if (id === 'windows' || id === 'tandem') app.toast('Searching\u2026');
  let r;
  try { r = await (id === 'windows' ? windows(text, dir) : id === 'tandem' ? tandem(text, dir) : everything(text, id === 'everywhere' ? '' : dir)); }
  catch (e) { return app.toast(e instanceof SyntaxError ? "That regular expression isn't finished" : e.message); }
  if (mine !== turn || app.pane.path !== dir) return;  // a newer search, or you moved on
  app.pane.show('Search: ' + text, r.paths);
  app.toast(r.paths.length + (r.more ? '+' : '') + ' found' + (r.note || ''));
}

const box = app.search({ hint: engine.hint, run, menu: (text, live) => {
  const fixed = engine.id === 'windows';  // the index has its own rules
  const i = app.choose(ENGINES.map(e => ({ label: e.label, dot: e === engine })).concat([''], OPTIONS.map(([k, label]) => ({ label, on: !!opt[k], off: fixed }))), { at: 'search' });
  if (i < 0) return;
  if (i < ENGINES.length) { engine = ENGINES[i]; app.store.set('engine', engine.id); box.hint = engine.hint; }
  else { const k = OPTIONS[i - ENGINES.length - 1][0]; opt[k] = !opt[k]; app.store.set('options', opt); }
  if (live && text.trim()) return run(text);
  app.act('search');
} });
