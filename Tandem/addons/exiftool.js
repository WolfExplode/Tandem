// Shows everything ExifTool can read about a file, and makes copies of pictures without metadata. Needs exiftool.exe: https://exiftool.org
const PIC = /^\.(jpe?g|jfif|png|webp|heic|avif|jxl|gif)$/i, MOST = 1500;
const NAMES = { IFD0: 'Exif: main', ExifIFD: 'Exif: camera', SubIFD: 'Exif: image', IFD1: 'Exif: thumbnail', InteropIFD: 'Exif: interop', GPS: 'Location', Composite: 'Worked out from the rest', ExifTool: 'Notes' };
const split = (path) => { const at = path.lastIndexOf('\\') + 1, name = path.slice(at), dot = name.lastIndexOf('.'); return [path.slice(0, at), dot > 0 ? name.slice(0, dot) : name, dot > 0 ? name.slice(dot) : '']; };
const ending = (path) => { const [dir, name, x] = split(path); let end = ' (no metadata)'; for (let i = 2; app.exists(dir + name + end + x); i++) end = ' (no metadata) ' + i; return end; };
const find = () => [app.store.get('path', '')].concat((app.env('PATH') || '').split(';').filter(d => d.trim()).map(d => d.trim().replace(/^"|"$/g, '').replace(/\\?$/, '\\') + 'exiftool.exe')).filter(p => p && app.exists(p))[0] || '';
let exe = find();
// Arguments travel in a UTF-8 file, one per line, so odd names and long selections are safe.
const exif = (args) => app.run([exe, '-charset', 'filename=utf8', '-@', app.listFile(args)], { title: 'ExifTool', show: 'hidden' });

app.section({
  title: 'All metadata', search: true,
  when: (items) => !!exe && items.length === 1 && !items[0].isDir,
  rows: async ([file]) => {
    const r = await exif(['-t', '-a', '-G1', '--System:all', '--ExifToolVersion', file.path]);
    const groups = {}, order = [];
    let n = 0;
    r.output.split(/\r?\n/).forEach(line => {
      const [group, label, ...rest] = line.split('\t'), value = rest.join(' ').trim();
      if (!rest.length || !value || ++n > MOST) return;
      if (!groups[group]) { groups[group] = []; order.push(group); }
      groups[group].push([label, value.length > 400 ? value.slice(0, 400) + '\u2026' : value]);
    });
    if (!order.length) throw new Error(r.code ? r.output.trim().split(/\r?\n/)[0] || "ExifTool couldn't read this file" : 'Nothing found');
    const out = [];
    order.forEach(g => { out.push(NAMES[g] || g); groups[g].forEach(x => out.push(x)); });
    if (n > MOST) out.push('Only the first ' + MOST + ' of ' + n + ' are shown');
    return out;
  }
});

app.menu({ label: 'Copy without metadata', when: (s) => !!exe && s.length > 0 && s.every(i => !i.isDir && PIC.test(i.ext)), run: async (s) => {
  const args = [], made = [];
  s.forEach(f => {
    const [dir, name, x] = split(f.path), end = ending(f.path);
    made.push(dir + name + end + x);
    // The color profile and rotation stay, or the picture would look different. ExifTool reads % as a code in -o, so it builds the name itself.
    args.push('-all=', '--ICC_Profile:all', '-tagsFromFile', '@', '-Orientation', '-o', '%d%f' + end + '.%e', f.path, '-execute');
  });
  app.toast('Copying ' + s.length + (s.length === 1 ? ' picture' : ' pictures') + ' without metadata');
  const r = await exif(args), done = made.filter(p => app.exists(p));
  if (done.length) app.made('Copy without metadata', done);
  if (done.length < made.length) app.log(r.output);
  app.toast(done.length < made.length ? (made.length - done.length) + ' of ' + made.length + " couldn't be copied (see data/addon-log.txt)" : 'Made ' + (done.length === 1 ? split(done[0])[1] + split(done[0])[2] : done.length + ' copies'));
} });

app.command({ title: 'Where is ExifTool?', group: 'Details and labels', run: () => {
  const p = app.ask('Full path of exiftool.exe', exe);
  if (!p) return;
  const path = p.trim().replace(/^"|"$/g, '');
  if (!/\.exe$/i.test(path) || !app.exists(path)) return app.toast("Can't find that program");
  app.store.set('path', path); exe = path; app.pane.refresh(); app.toast('ExifTool is ready');
} });
