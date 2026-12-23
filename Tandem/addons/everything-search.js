// Toolbar search box, answered by Everything (voidtools). Start with * to search every drive.
app.search({
  hint: 'Search',
  run: async (text) => {
    const everywhere = text.startsWith('*') || !app.pane.path;
    const words = everywhere ? text.replace(/^\*/, '') : text;
    const query = everywhere ? words : '"' + app.pane.path.replace(/\\?$/, '\\') + '" <' + words + '>';
    const found = await app.everything(query, { max: 5000 });
    app.pane.show('Search: ' + text, found);
    app.toast(found.length + (found.length === 5000 ? '+' : '') + ' found');
  }
});
