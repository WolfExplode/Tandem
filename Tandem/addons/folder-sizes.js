// Fills the Size column for folders. Only folders on screen are measured.
app.column({
  title: 'Size',
  value: async (item) => {
    if (!item.isDir || item.path.length <= 3 || item.path.startsWith('\\\\')) return '';
    const bytes = await app.folderSize(item.path);
    return bytes === null ? '' : { text: app.formatSize(bytes), sort: bytes };
  }
});
