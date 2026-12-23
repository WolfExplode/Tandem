// Batch rename, and renaming from the clipboard.

// Renames many files at once, with a live preview. Leave a field empty to skip it.
const pad = (n, w) => { let s = String(n); while (s.length < w) s = '0' + s; return s; };
const CASES = {
  'Keep': s => s, 'lower case': s => s.toLowerCase(), 'UPPER CASE': s => s.toUpperCase(),
  'Title Case': s => s.toLowerCase().replace(/(^|[\s_\-(\[.])(\S)/g, (m, a, b) => a + b.toUpperCase()), 'Sentence case': s => s.charAt(0).toUpperCase() + s.slice(1).toLowerCase()
};
let panel = null;
const FIELDS = 'title|artist|album|albumartist|year|genre|track|track:\\d|disc|taken|tags', details = {};  // {title} and the like come from inside the files
const safe = (s) => String(s).replace(/[\\/:*?"<>|]/g, '_');
let reading = 0;
async function read(p) {
  const mine = ++reading, want = app.pane.selected.filter(i => !i.isDir && !details[i.path + i.key]);
  for (const i of want) { try { details[i.path + i.key] = await app.meta(i.path); } catch (e) { details[i.path + i.key] = {}; } if (mine !== reading || !panel) return; }
  if (want.length && panel) show(panel.values, panel);
}
const inside = (it, k) => {
  const m = details[it.path + it.key] || {}, [n, w] = k.split(':');
  const v = n === 'track' || n === 'disc' ? pad(parseInt(m[n], 10) || 0, +(w || 1)) : n === 'taken' ? (m.taken || '').slice(0, 10) : n === 'tags' ? (m.tags || []).join(' ') : m[n] || '';
  return safe(v);
};
function work(v) {
  const items = app.pane.selected, from = v.start === null ? 1 : v.start;
  let rx = null;
  if (v.find) rx = new RegExp(v.regex ? v.find : v.find.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), v.matchCase ? 'g' : 'gi');
  return items.map((it, i) => {
    const d = new Date(it.modified), up = it.path.split('\\');
    let s = it.ext ? it.name.slice(0, -it.ext.length) : it.name, x = it.name.slice(s.length);
    if (rx) s = v.regex ? s.replace(rx, v.to) : s.replace(rx, () => v.to);
    s = CASES[v.casing](s);
    s = (v.name || '{name}').replace(new RegExp('\\{(' + FIELDS + ')\\}', 'g'), (m, k) => inside(it, k)).replace(/\{(name|n|n:\d|date|time|folder)\}/g, (m, k) =>
      k === 'name' ? s : k === 'date' ? d.getFullYear() + '-' + pad(d.getMonth() + 1, 2) + '-' + pad(d.getDate(), 2) : k === 'time' ? pad(d.getHours(), 2) + '.' + pad(d.getMinutes(), 2) : k === 'folder' ? up[up.length - 2] : pad(from + i, k.length > 1 ? +k[2] : 1));
    if (v.ext && !it.isDir) x = '.' + v.ext.replace(/^\./, '');
    return { from: it.path, dir: up.slice(0, -1).join('\\'), old: it.name, name: (s + x).trim() };
  });
}
function show(v, p) {
  let jobs;
  if (new RegExp('\\{(' + FIELDS + ')\\}').test(v.name)) read(p);
  try { jobs = work(v); } catch (e) { p.preview(''); return p.status('That pattern isn\'t finished: ' + e.message); }
  const n = jobs.filter(j => j.name !== j.old).length, wide = Math.min(48, jobs.reduce((m, j) => Math.max(m, j.old.length), 0));
  p.preview(jobs.slice(0, 3000).map(j => { let a = j.old; while (a.length < wide) a += ' '; return a + (j.name === j.old ? '   (same)' : '   →   ' + j.name); }));
  p.status(jobs.length ? n + ' of ' + jobs.length + ' will change' : 'Select the files to rename');
}
app.command({
  title: 'Batch rename', key: 'Ctrl+R', group: 'Rename',
  run: () => {
    const v = app.store.get('last', {});
    panel = app.panel({
      title: 'Batch rename',
      fields: [
        { key: 'find', label: 'Find', value: v.find || '' },
        { key: 'to', label: 'Replace with', value: v.to || '' },
        { key: 'name', label: 'New name', value: v.name || '{name}', hint: '{name} {n:3} {date} {artist} {title} {track:2}' },
        { key: 'casing', label: 'Letters', type: 'choice', options: Object.keys(CASES), value: v.casing || 'Keep' },
        { key: 'start', label: 'Number from', type: 'number', value: 1 },
        { key: 'ext', label: 'New extension', value: '', hint: 'jpg' },
        { key: 'regex', label: 'Find is a regular expression', type: 'check', value: !!v.regex },
        { key: 'matchCase', label: 'Match case', type: 'check', value: !!v.matchCase }
      ],
      change: show, close: () => { panel = null; },
      buttons: [{ label: 'Rename', run: (v, p) => {
        const jobs = work(v).filter(j => j.name !== j.old);
        if (!jobs.length) return p.status('No names would change');
        app.store.set('last', v);
        const r = app.renameAll(jobs.map(j => [j.from, j.dir + '\\' + j.name]));
        p.status('Renamed ' + r.done + (r.done === 1 ? ' item' : ' items') + (r.problem ? '. ' + r.problem : '. Ctrl+Z undoes it.'));
      } }, { label: 'Presets', run: (v, p) => {
        const all = app.store.get('presets', {}), names = Object.keys(all), i = app.choose(names.concat(names.length ? [''] : [], ['Save these settings…'], names.length ? ['Forget one…'] : []));
        if (i >= 0 && i < names.length) { Object.keys(all[names[i]]).forEach(k => p.set(k, all[names[i]][k])); return show(p.values, p); }
        if (i === names.length + (names.length ? 1 : 0)) { const n = app.ask('Name for these settings', ''); if (n) { all[n] = v; app.store.set('presets', all); p.status('Saved ' + n); } }
        else if (i > names.length) { const j = app.choose(names); if (j >= 0) { delete all[names[j]]; app.store.set('presets', all); } }
      } }]
    });
  }
});
app.on('select', () => { if (panel) show(panel.values, panel); });

// F1 renames the selected item to the clipboard text. The extension is kept, and
// characters Windows doesn't allow in names become "_".
app.command({
  title: 'Rename from clipboard', key: 'F1', group: 'Rename',
  run: () => {
    const item = app.pane.selected[0];
    if (!item) return app.toast('Select a file first');
    const clean = app.clipboard.trim().replace(/[\\/:*?"<>|\r\n\t]+/g, '_');
    const name = app.ask('Rename "' + item.name + '" to', clean);
    if (name) app.rename(item.path, name + item.ext);
  }
});
