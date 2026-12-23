// Ctrl+double-click (or Ctrl+Enter) on a file opens the web address in its comment, such as where a video came from.
app.on('open', (item, how) => {
  if (item.isDir || !how.ctrl) return false;
  (async () => {
    let url = null;
    try { url = /https?:\/\/[^\s"<>;]+/.exec((await app.meta(item.path)).comment || ''); } catch (e) {}
    app.open(url ? url[0] : item.path);
  })();
  return true;
});
