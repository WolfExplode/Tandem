// Colors and status marks for files and folders. They follow files that are renamed or moved in Tandem.
const COLORS = { Red: '#E57373', Orange: '#F0A35E', Yellow: '#E6CF5C', Green: '#7CC576', Blue: '#6FA8EE', Purple: '#B08CE8' };
const MARKS = { 'Done': '\uE73E', 'Important': '\uE8C9', 'To do': '\uE823', 'Favorite': '\uE734' };
const all = app.store.get('labels', {});
const save = () => app.store.set('labels', all);
const put = (path, change) => {
  const k = path.toLowerCase(), v = Object.assign({ path }, all[k], change);
  if (!v.color && !v.icon) { delete all[k]; app.mark(path, null); } else { all[k] = v; app.mark(path, v); }
};
Object.keys(all).forEach(k => app.mark(all[k].path, all[k]));
const item = (label, change) => app.menu({ label, group: 'Label', when: (s) => s.length > 0, run: (s) => { s.forEach(i => put(i.path, change(i))); save(); } });
Object.keys(COLORS).forEach(c => item(c, () => ({ color: COLORS[c] })));
Object.keys(MARKS).forEach(m => item(m, () => ({ icon: MARKS[m] })));
item('Remove label', () => ({ color: '', icon: '' }));
app.on('moved', (pairs) => {
  let any = false;
  pairs.forEach(([from, to]) => {
    const f = from.toLowerCase();
    Object.keys(all).filter(k => k === f || k.startsWith(f + '\\')).forEach(k => { const v = all[k]; put(v.path, { color: '', icon: '' }); put(to + v.path.slice(from.length), { color: v.color, icon: v.icon }); any = true; });
  });
  if (any) save();
});
app.command({ title: 'Show labeled files', group: 'Find', run: () => app.pane.show('Labeled files', Object.keys(all).map(k => all[k].path).filter(p => app.exists(p) && !/\\\$recycle\.bin\\/i.test(p))) });
// Colors by name, such as "*.psd = Purple". A label on the file itself wins.
const RULES = app.store.get('rules', '');
const parse = (text) => text.split('\n').map(x => x.split('=')).filter(x => x.length === 2).map(([p, c]) => ({ pattern: p.trim(), color: COLORS[Object.keys(COLORS).filter(k => k.toLowerCase() === c.trim().toLowerCase())[0]] }));
parse(RULES).filter(r => r.color && r.pattern).forEach(r => app.markRule(r.pattern, { color: r.color }));
app.command({ title: 'Color files by name', group: 'Details and labels', run: () => app.panel({
  title: 'Color files by name',
  fields: [{ key: 'rules', label: 'One per line', type: 'area', value: RULES || '*.psd;*.kra = Purple\n*.tmp = Orange' }],
  change: (v, p) => { const r = parse(v.rules), bad = r.filter(x => !x.color).length; p.status(bad ? bad + ' use a color that isn\'t known' : r.length + ' rules'); p.preview(['Colors: ' + Object.keys(COLORS).join(', '), '* and ? are wildcards. Separate several patterns with ;']); },
  buttons: [{ label: 'Apply', run: (v, p) => { app.store.set('rules', v.rules); p.close(); app.act('reload'); } }]
}) });
