// Find and replace across the selected names. Wrap the search in /slashes/ to use a regular expression.
app.command({
  title: 'Batch rename', key: 'Ctrl+R',
  run: () => {
    const items = app.pane.selected;
    if (!items.length) return app.toast('Select some files first');
    const find = app.ask('Find in ' + items.length + ' name(s)', '');
    if (!find) return;
    const to = app.ask('Replace "' + find + '" with', '');
    if (to === null) return;
    const rx = /^\/(.+)\/(i?)$/.exec(find);
    const jobs = items.map(i => {
      const stem = i.ext ? i.name.slice(0, -i.ext.length) : i.name;
      const next = rx ? stem.replace(new RegExp(rx[1], 'g' + rx[2]), to) : stem.split(find).join(to);
      return { from: i.path, old: i.name, name: next + i.name.slice(stem.length) };
    }).filter(j => j.name !== j.old);
    if (!jobs.length) return app.toast('No names would change');
    const seen = jobs.slice(0, 12).map(j => j.old + '\n    -> ' + j.name).join('\n');
    if (!app.confirm('Rename ' + jobs.length + ' item(s)?\n\n' + seen + (jobs.length > 12 ? '\n...' : ''))) return;
    let done = 0;
    for (const j of jobs) { try { app.rename(j.from, j.name); done++; } catch (e) { app.log(j.old + ': ' + e.message); } }
    app.toast('Renamed ' + done + ' of ' + jobs.length + (done < jobs.length ? ' (see data/addon-log.txt)' : ''));
  }
});
