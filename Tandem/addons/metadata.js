// Edits the title, tags, rating and comment that Windows stores inside pictures, music, video and Office files.
const F = [['title', 'Title', 'System.Title'], ['subject', 'Subject', 'System.Subject'], ['tags', 'Tags', 'System.Keywords'], ['authors', 'Authors', 'System.Author'], ['comment', 'Comment', 'System.Comment']];
const STARS = ['Leave as is', 'None', '1 star', '2 stars', '3 stars', '4 stars', '5 stars'], RATE = ['', '', '1', '25', '50', '75', '99'];
app.command({ title: 'Edit title, tags and rating', group: 'Details and labels', run: async () => {
  const sel = app.pane.selected.filter(i => !i.isDir);
  if (!sel.length) return app.toast('Select some files first');
  const was = {};
  for (const [k, , prop] of F) was[k] = sel.length === 1 ? await app.property(sel[0].path, prop) : '';
  app.panel({
    title: sel.length === 1 ? sel[0].name : sel.length + ' files',
    fields: F.map(([key, label]) => ({ key, label, value: was[key], hint: sel.length > 1 ? 'leave as is' : key === 'tags' ? 'holiday; beach' : '' })).concat([{ key: 'rating', label: 'Rating', type: 'choice', options: STARS, value: STARS[0] }]),
    buttons: [{ label: 'Save', run: (v, p) => {
      const change = F.filter(([k]) => v[k] !== was[k]).map(([k, , prop]) => [prop, v[k]]), r = STARS.indexOf(v.rating), bad = [];
      if (r > 0) change.push(['System.Rating', RATE[r]]);
      if (!change.length) return p.status('Nothing to change');
      sel.forEach(f => { try { change.forEach(([prop, val]) => app.setProperty(f.path, prop, val)); } catch (e) { bad.push(f.name + ': ' + e.message); } });
      F.forEach(([k]) => { was[k] = v[k]; });
      p.preview(bad); p.status(bad.length ? bad.length + ' of ' + sel.length + ' couldn\'t be changed' : 'Saved');
      app.pane.refresh();
    } }]
  });
} });
