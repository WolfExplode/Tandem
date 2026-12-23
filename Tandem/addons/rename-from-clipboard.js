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
