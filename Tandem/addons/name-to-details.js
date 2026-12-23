// Fills in details from file names, such as "{track} {artist} - {title}".
const KEYS = ['title', 'artist', 'album', 'albumartist', 'track', 'disc', 'year', 'genre', 'comment', 'skip'];
const COMMON = ['{artist} - {title}', '{track} {title}', '{track} {artist} - {title}', '{artist} - {album} - {track} {title}'];
function reader(pattern) {
  const keys = [];
  const rx = pattern.replace(/[.*+?^$()|[\]\\]/g, '\\$&').replace(/[ _]+/g, '[ _]+').replace(/\{(\w+)\}/g, (m, k) => { if (KEYS.indexOf(k) < 0) throw new Error('There is no {' + k + '}'); keys.push(k); return k === 'track' || k === 'disc' ? '0*(\\d+)[.)_-]?' : k === 'year' ? '(\\d{4})' : '(.+?)'; });
  if (!keys.length) throw new Error('Use at least one field, such as {title}');
  const all = new RegExp('^\\s*' + rx + '\\s*$', 'i');
  return (name) => { const m = all.exec(name); if (!m) return null; const r = {}; keys.forEach((k, i) => { if (k !== 'skip') r[k] = m[i + 1].replace(/_/g, ' ').trim(); }); return r; };
}
const work = (v) => { const f = reader(v.pattern); return app.pane.selected.filter(i => !i.isDir).map(i => ({ i, d: f(i.name.slice(0, i.name.length - i.ext.length)) })); };
let panel = null;
function show(v, p) {
  let r; try { r = work(v); } catch (e) { p.preview(''); return p.status(e.message); }
  p.preview(r.slice(0, 1000).map(x => x.i.name + '   →   ' + (x.d ? Object.keys(x.d).map(k => k + ': ' + x.d[k]).join('   ') : '(doesn\'t fit)')));
  p.status(r.length ? r.filter(x => x.d).length + ' of ' + r.length + ' fit' : 'Select the files');
}
app.command({ title: 'Fill details from file names', group: 'Details and labels', run: () => {
  panel = app.panel({
    title: 'Fill details from file names',
    fields: [{ key: 'pattern', label: 'Names look like', value: app.store.get('pattern', COMMON[0]), hint: COMMON[0] }],
    change: show, close: () => { panel = null; },
    buttons: [{ label: 'Save details', run: async (v, p) => {
      const r = work(v).filter(x => x.d);
      if (!r.length) return p.status('None of the names fit');
      app.store.set('pattern', v.pattern); p.status('Saving…');
      const bad = await app.setMeta(r.map(x => Object.assign({ path: x.i.path }, x.d)), 'Fill details of ' + r.length + ' files');
      p.status(bad.length ? bad.length + ' couldn\'t be saved' : 'Saved. Ctrl+Z undoes it.'); if (bad.length) p.preview(bad);
    } }, { label: 'Common patterns', run: (v, p) => { const i = app.choose(COMMON); if (i >= 0) { p.set('pattern', COMMON[i]); show(p.values, p); } } }]
  });
} });
app.on('select', () => { if (panel) show(panel.values, panel); });
