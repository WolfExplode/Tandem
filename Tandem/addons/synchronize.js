// Makes one folder match another. Compare shows what would happen; replaced and removed files go to the Recycle Bin.
const MODES = ['Copy new and changed files', 'Both ways, newest wins', 'Mirror: also remove extras'];
async function plan(v) {
  const from = v.from.replace(/\\+$/, ''), to = v.to.replace(/\\+$/, ''), a = from.toLowerCase() + '\\', b = to.toLowerCase() + '\\';
  if (!from || !to || !app.exists(v.from) || !app.exists(v.to)) throw new Error('Choose two folders that exist');
  if (a.startsWith(b) || b.startsWith(a)) throw new Error('One folder is inside the other');
  const unread = {}, look = (dir) => app.find({ dirs: dir, kind: 'both', skip: v.skip, hidden: true, limit: 1e9, progress: (x) => { unread[dir] = x.unread; } });
  const [left, right] = await Promise.all([look(v.from), look(v.to)]), shut = (unread[v.from] || 0) + (unread[v.to] || 0);
  // What is in such a folder would look as if it had been removed.
  if (shut && v.mode !== MODES[0]) throw new Error(shut + (shut === 1 ? ' folder' : ' folders') + ' couldn\'t be read, so only "' + MODES[0] + '" is safe here');
  const map = (l) => new Map(l.map(f => [f.rel.toLowerCase(), f])), L = map(left), R = map(right);
  const job = { folders: [], copy: [], trash: [], lines: [], clash: 0, shut };
  const newer = (x, y) => x.modified - y.modified > 2000;
  const send = (f, dir, old) => {
    if (f.isDir) { job.folders.push(dir + '\\' + f.rel); return; }
    if (old) job.trash.push(old.path);
    job.copy.push([f.path, dir + '\\' + f.rel]);
    job.lines.push((dir === to ? '>  ' : '<  ') + (old ? 'replace  ' : 'copy     ') + f.rel);
  };
  for (const f of left) {
    const o = R.get(f.rel.toLowerCase());
    if (!o) send(f, to);
    else if (f.isDir !== o.isDir) job.clash++;
    else if (!f.isDir) {
      let differs = f.size !== o.size || (v.by === 'Size and date' && Math.abs(f.modified - o.modified) > 2000);
      if (!differs && v.by === 'Contents') differs = (await app.hash(f.path)) !== (await app.hash(o.path));
      if (!differs) continue;
      if (v.mode === MODES[1] && newer(o, f)) send(o, from, f); else send(f, to, o);
    }
  }
  if (v.mode !== MODES[0]) {
    const gone = new Set();
    for (const o of right.slice().sort((x, y) => x.rel.length - y.rel.length)) {
      const k = o.rel.toLowerCase();
      if (L.has(k)) continue;
      if (v.mode === MODES[1]) { send(o, from); continue; }
      const up = k.lastIndexOf('\\');
      if (!(up > 0 && gone.has(k.slice(0, up)))) { job.trash.push(o.path); job.lines.push('x  remove   ' + o.rel); }
      if (o.isDir) gone.add(k);
    }
  }
  job.folders.sort((x, y) => x.length - y.length);
  return job;
}
const tell = (j) => j.copy.length + ' to copy, ' + j.trash.length + ' to replace or remove, ' + j.folders.length + ' new folders' + (j.clash ? ', ' + j.clash + ' skipped (a file and a folder share a name)' : '') + (j.shut ? ', ' + j.shut + (j.shut === 1 ? ' folder' : ' folders') + ' couldn\'t be read' : '');
// One job at a time: a second press while working does nothing.
let busy = false;
const alone = (f) => async (v, p) => { if (busy) return; busy = true; try { await f(v, p); } finally { busy = false; } };
app.command({
  title: 'Synchronize folders', group: 'Files',
  run: () => app.panel({
    title: 'Synchronize folders',
    fields: [
      { key: 'from', label: 'From', type: 'folder', value: app.pane.path },
      { key: 'to', label: 'To', type: 'folder', value: app.other.path },
      { key: 'mode', label: 'Do', type: 'choice', options: MODES, value: MODES[0] },
      { key: 'by', label: 'Compare', type: 'choice', options: ['Size and date', 'Size', 'Contents'], value: 'Size and date' },
      { key: 'skip', label: 'Leave out', hint: '*.tmp;Thumbs.db' }
    ],
    buttons: [
      { label: 'Compare', run: alone(async (v, p) => {
        p.status('Comparing…');
        try { const j = await plan(v); p.preview(j.lines.length ? j.lines.slice(0, 5000) : ['The folders already match.']); p.status(tell(j)); } catch (e) { p.status(e.message); }
      }) },
      { label: 'Synchronize', run: alone(async (v, p) => {
        p.status('Comparing…');
        let j;
        try { j = await plan(v); } catch (e) { return p.status(e.message); }
        p.preview(j.lines.slice(0, 5000));
        if (!j.copy.length && !j.trash.length && !j.folders.length) return p.status('The folders already match');
        if (!app.confirm(tell(j) + '.\n\nReplaced and removed files go to the Recycle Bin. Go ahead?')) return p.status('Nothing changed');
        p.status('Working…');
        if (j.trash.length && !await app.trash(j.trash)) return p.status('Stopped before copying');
        j.folders.forEach(f => app.mkdir(f));
        p.status(await app.copyAs(j.copy) ? 'Done: ' + tell(j) : 'Stopped part way. Compare again to see what is left.');
      }) },
      { label: 'Stop', run: () => app.stop() }
    ]
  })
});
