// Changes read-only, hidden and similar flags, and file dates.
const when = (s) => { if (!s) return null; const m = /^(\d{4})-(\d\d?)-(\d\d?)(?:[ T](\d\d?):(\d\d))?$/.exec(s.trim()); if (!m) throw new Error('Write dates as 2026-12-31 or 2026-12-31 18:30'); return new Date(+m[1], m[2] - 1, +m[3], +(m[4] || 0), +(m[5] || 0)).getTime(); };
const flag = (key, label) => ({ key, label, type: 'choice', options: ['Leave as is', 'On', 'Off'], value: 'Leave as is' });
const open = () => app.panel({
  title: 'Attributes and dates',
  fields: [flag('readonly', 'Read-only'), flag('hidden', 'Hidden'), flag('system', 'System'), flag('archive', 'Archive'),
    { key: 'modified', label: 'Modified', hint: '2026-12-31 18:30' }, { key: 'created', label: 'Created', hint: '2026-12-31 18:30' }, { key: 'deep', label: 'Also everything inside folders', type: 'check' }],
  change: (v, p) => p.status(app.pane.selected.length + ' selected'),
  buttons: [{ label: 'Apply', run: async (v, p) => {
    const o = {};
    try { ['readonly', 'hidden', 'system', 'archive'].forEach(k => { if (v[k] !== 'Leave as is') o[k] = v[k] === 'On'; }); ['modified', 'created'].forEach(k => { const t = when(v[k]); if (t !== null) o[k] = t; }); } catch (e) { return p.status(e.message); }
    if (!Object.keys(o).length) return p.status('Nothing to change');
    const sel = app.pane.selected;
    let list = sel.map(i => i.path), done = 0;
    if (v.deep) for (const d of sel.filter(i => i.isDir)) list = list.concat((await app.find({ dirs: d.path, kind: 'both', hidden: true, limit: 1e9 })).map(f => f.path));
    if (list.length > 100 && !app.confirm('Change ' + list.length + ' items? This can\'t be undone.')) return;
    const bad = [];
    list.forEach(f => { try { app.attributes(f, o); done++; } catch (e) { bad.push(f + ': ' + e.message); } });
    p.preview(bad); p.status('Changed ' + done + (bad.length ? ', ' + bad.length + ' failed' : ''));
    app.pane.refresh();
  } }]
});
app.command({ title: 'Attributes and dates', group: 'Details and labels', run: open });
