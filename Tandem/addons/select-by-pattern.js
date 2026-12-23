// Selects names matching a pattern such as *.mp4 or shot_??.png
app.command({
  title: 'Select by pattern', key: 'Ctrl+Shift+A',
  run: () => {
    const p = app.ask('Select names matching', '*.mp4');
    if (!p) return;
    const rx = new RegExp('^' + p.replace(/[.+^${}()|[\]\\]/g, '\\$&').replace(/\*/g, '.*').replace(/\?/g, '.') + '$', 'i');
    app.pane.select(app.pane.items.filter(i => rx.test(i.name)).map(i => i.name));
  }
});
