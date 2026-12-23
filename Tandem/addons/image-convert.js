// Converts, resizes and rotates pictures with the codecs built into Windows. Originals are kept.
const PIC = /^\.(png|jpe?g|jfif|bmp|gif|tiff?|webp|heic|avif|ico)$/i;
const pics = (items) => items.filter(i => !i.isDir && PIC.test(i.ext));
const open = () => app.panel({
  title: 'Convert, resize or rotate',
  fields: [
    { key: 'type', label: 'Save as', type: 'choice', options: ['Same type', 'jpg', 'png', 'bmp', 'gif', 'tif'], value: 'jpg' },
    { key: 'width', label: 'Fit width (px)', type: 'number', hint: 'keep' },
    { key: 'height', label: 'Fit height (px)', type: 'number', hint: 'keep' },
    { key: 'rotate', label: 'Rotate', type: 'choice', options: ['0', '90', '180', '270'], value: '0' },
    { key: 'quality', label: 'JPG quality', type: 'number', value: 90 },
    { key: 'suffix', label: 'Add to name', hint: ' small' },
    { key: 'dir', label: 'Save in', type: 'folder', hint: 'same folder' }
  ],
  change: (v, p) => p.status(pics(app.pane.selected).length + ' pictures selected'),
  buttons: [{ label: 'Convert', run: async (v, p) => {
    const list = pics(app.pane.selected), made = [], bad = [];
    if (!list.length) return p.status('Select some pictures first');
    for (const f of list) {
      let ext = v.type === 'Same type' ? f.ext.toLowerCase() : '.' + v.type;
      if (!/^\.(png|jpe?g|bmp|gif|tiff?)$/.test(ext)) ext = '.png';
      const dir = v.dir || f.path.slice(0, f.path.lastIndexOf('\\')), stem = dir + '\\' + f.name.slice(0, -f.ext.length) + v.suffix;
      let to = stem + ext;
      for (let i = 2; app.exists(to); i++) to = stem + ' ' + i + ext;
      try { await app.convertImage(f.path, to, { width: v.width || 0, height: v.height || 0, rotate: +v.rotate, quality: v.quality || 90 }); made.push(to); } catch (e) { bad.push(e.message); if (/Stopped/.test(e.message)) break; }
      p.status(made.length + ' of ' + list.length + ' done');
    }
    if (made.length) app.made('Convert ' + made.length + ' pictures', made);
    p.preview(bad); p.status(made.length + ' saved' + (bad.length ? ', ' + bad.length + ' failed' : ''));
    app.pane.refresh();
  } }]
});
app.command({ title: 'Convert, resize or rotate', group: 'Pictures and media', run: open });
app.menu({ label: 'Convert, resize or rotate', when: (s) => pics(s).length > 0, run: open });
