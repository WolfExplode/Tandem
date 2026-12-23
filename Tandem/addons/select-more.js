// More ways to select: by pattern, by kind, or by comparing with the other pane.
const add = (title, run, key) => app.command({ title, key, group: 'Select', run });
const pick = (f) => { const s = app.pane.items.filter(f); app.pane.select(s.map(i => i.path)); app.toast(s.length + ' selected'); };
add('Select by pattern…', () => {
  const p = app.ask('Select names matching', '*.mp4');
  if (!p) return;
  const rx = new RegExp('^(' + p.split(';').map(x => x.trim().replace(/[.+^${}()|[\]\\]/g, '\\$&').replace(/\*/g, '.*').replace(/\?/g, '.')).join('|') + ')$', 'i');
  pick(i => rx.test(i.name));
}, 'Ctrl+Shift+A');
add('Same type as selected', () => { const x = new Set(app.pane.selected.map(i => i.isDir + i.ext)); pick(i => x.has(i.isDir + i.ext)); });
add('Files only', () => pick(i => !i.isDir));
add('Folders only', () => pick(i => i.isDir));
const others = () => new Map(app.other.items.map(i => [i.name.toLowerCase(), i]));
add('Also in the other pane', () => { const o = others(); pick(i => o.has(i.name.toLowerCase())); });
add('Missing from the other pane', () => { const o = others(); pick(i => !o.has(i.name.toLowerCase())); });
add('Newer than in the other pane', () => { const o = others(); pick(i => { const x = o.get(i.name.toLowerCase()); return x && !i.isDir && i.modified - x.modified > 2000; }); });
