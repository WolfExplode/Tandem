// Right-click a script and run it in the console, even if double-clicking opens it in an editor.
const RUN = {
  '.py': ['python'], '.pyw': ['python'], '.js': ['node'], '.mjs': ['node'], '.rb': ['ruby'], '.pl': ['perl'], '.sh': ['bash'],
  '.ps1': ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File'], '.bat': [], '.cmd': [], '.exe': []
};
const one = (items) => items.length === 1 && !items[0].isDir && !!RUN[items[0].ext];
const run = (item, args) => app.run([...RUN[item.ext], item.path, ...args], { title: item.name, cwd: item.path.replace(/\\[^\\]*$/, '\\') });
app.menu({ label: 'Run in console', group: 'Run', when: one, run: ([item]) => run(item, []) });
// The arguments are split at spaces; "quotes" keep words together.
app.menu({ label: 'Run with arguments\u2026', group: 'Run', when: one, run: ([item]) => {
  const text = app.ask('Arguments for ' + item.name, app.store.get(item.path, ''));
  if (text === null) return;
  app.store.set(item.path, text);
  return run(item, (text.match(/"[^"]*"|[^\s"]+/g) || []).map(x => x.replace(/^"|"$/g, '')));
} });
