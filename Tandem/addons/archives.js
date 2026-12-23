// Makes zip and 7z files and unpacks zip, 7z, rar, tar and more. Needs 7-Zip: https://www.7-zip.org
const ARC = /\.(zip|7z|rar|tar|tgz|gz|xz|bz2|cab|iso)$/i;
const free = (p, x) => { let to = p + x; for (let i = 2; app.exists(to); i++) to = p + ' ' + i + x; return to; };
const find = () => ['ProgramW6432', 'ProgramFiles', 'ProgramFiles(x86)'].map(n => app.env(n)).filter(d => d).map(d => d + '\\7-Zip\\7z.exe')
  .concat((app.env('PATH') || '').split(';').map(d => d.trim().replace(/^"|"$/g, '')).filter(d => d).map(d => d.replace(/\\?$/, '\\') + '7z.exe')).filter(p => app.exists(p))[0];
// Null, after saying so, if 7-Zip isn't there. -spd takes names as they are, without wildcards.
const zip = async (args, title) => {
  const exe = find();
  if (!exe) { app.toast('Install 7-Zip to zip and unzip: 7-zip.org'); return null; }
  return app.run([exe, args[0], '-y', '-spd', '-bsp0', '-sccUTF-8'].concat(args.slice(1)), { title, show: 'hidden' });
};
// 7-Zip's own windows, which ask for the rest: a password, the level, where to put it.
const window7 = (name, args) => {
  const exe = (find() || '').replace(/7z\.exe$/i, name);
  if (!exe || !app.exists(exe)) return app.toast('Install 7-Zip to use its windows: 7-zip.org');
  return app.run([exe].concat(args), { title: '7-Zip', show: 'app' });
};
const isArc = (i) => !i.isDir && ARC.test(i.name), folder = (s) => s[0].path.slice(0, s[0].path.lastIndexOf('\\') + 1);
// The new archive's path, without its ending.
const base = (s) => folder(s) + (s.length > 1 ? app.pane.path.split('\\').pop() || 'files' : s[0].isDir ? s[0].name : s[0].name.slice(0, s[0].name.length - s[0].ext.length));
// What 7-Zip's own window was last set to for 7z files, as arguments. 7z.exe doesn't look there by itself. Passwords are never saved.
const lastUsed = async () => {
  const key = (app.env('SEVENZIP_KEY') || 'HKCU\\Software\\7-Zip') + '\\Compression\\Options\\7z', v = {}, r = [];
  const q = await app.exec([app.env('SystemRoot') + '\\System32\\reg.exe', 'query', key]);
  if (q.code) return r;  // never used
  for (const l of q.output.split(/\r?\n/)) { const m = /^\s+(\S+)\s+REG_(\w+)\s+(.*?)\s*$/.exec(l); if (m) v[m[1]] = m[2] === 'DWORD' ? parseInt(m[3], 16) : m[3]; }
  const num = (n) => typeof v[n] === 'number' && v[n] < 0x80000000, method = String(v.Method || 'LZMA2').toUpperCase(), lz = /^LZMA2?$/.test(method), ppmd = method === 'PPMD';
  if (num('Level')) r.push('-mx=' + v.Level);
  if (/^\w+$/.test(v.Method || '')) r.push('-m0=' + v.Method);
  if (num('Dictionary') && (lz || ppmd || method === 'BZIP2')) r.push('-m0' + (ppmd ? 'mem=' : 'd=') + v.Dictionary + 'b');
  if (num('Order') && (lz || ppmd)) r.push('-m0' + (ppmd ? 'o=' : 'fb=') + v.Order);
  if (num('BlockSize')) r.push('-ms=' + (!v.BlockSize ? 'off' : v.BlockSize >= 64 ? 'on' : Math.pow(2, v.BlockSize) + 'b'));
  if (num('NumThreads')) r.push('-mmt=' + v.NumThreads);
  if (/^\d+%$/.test(v.MemUse64 || '')) r.push('-mmemuse=p' + parseInt(v.MemUse64, 10)); else if (/^\d+[bkmgt]$/i.test(v.MemUse64 || '')) r.push('-mmemuse=' + v.MemUse64);
  return r.concat(String(v.Options || '').split(/\s+/).filter(x => /^\w+(=[\w.:+%-]+)?$/.test(x)).map(x => '-m' + x));  // the Parameters box
};
const compress = (type, more) => app.menu({ label: 'Compress to ' + type, group: 'Archive', when: (s) => s.length > 0, run: async (s) => {
  const to = free(base(s), '.' + type);
  app.toast('Compressing ' + s.length + (s.length === 1 ? ' item' : ' items'));
  const r = await zip(['a', '-t' + type].concat(await more(), ['-scsUTF-8', '-i@' + app.listFile(s.map(i => i.path)), '--', to]), 'Compress');
  if (!r) return;
  if (r.code) app.log(r.output);
  if (r.code > 1 || r.stopped || !app.exists(to)) return app.toast('Couldn\'t compress (see data/addon-log.txt)');
  app.made('Compress to ' + to.split('\\').pop(), to);
  app.toast('Made ' + to.split('\\').pop() + (r.code ? ', but some files were left out (see data/addon-log.txt)' : ''));  // 1: a file was in use
} });
compress('zip', () => ['-mcu=on']);
compress('7z', lastUsed);
app.menu({ label: 'Compress with options\u2026', group: 'Archive', when: (s) => s.length > 0, run: (s) => window7('7zG.exe', ['a', '-ad', '-saa', '-spd', '-scsUTF-8', '-i@' + app.listFile(s.map(i => i.path)), '--', base(s)]) });
// -p gives an empty password, so 7-Zip fails instead of waiting for one to be typed.
const unpack = (file, to) => zip(['x', '-p', '-o' + to, '--', file], 'Extract');
app.menu({ label: 'Extract to a new folder', group: 'Archive', when: (s) => s.length > 0 && s.every(isArc), run: async (s) => {
  if (!find()) return zip([]);
  for (const f of s) {
    const to = free(f.path.replace(ARC, '').replace(/\.tar$/i, ''), '');
    app.toast('Extracting ' + f.name);
    app.mkdir(to);
    let r = await unpack(f.path, to);
    // 7-Zip takes a .tar.gz apart in two steps: the .tar comes out first.
    const tar = !r.code && /\.(tgz|tar\.\w+)$/i.test(f.name) && app.list(to).filter(i => /\.tar$/i.test(i.name))[0];
    if (tar) {
      r = await unpack(tar.path, to);
      if (!r.code) await app.exec(['powershell', '-NoProfile', '-Command', 'Remove-Item -LiteralPath $env:TANDEM_TAR'], { env: { TANDEM_TAR: tar.path } });
    }
    if (r.code) { app.log(f.name + ': ' + r.output); app.toast(/password/i.test(r.output) ? f.name + ' needs a password: use Extract with options' : 'Problem extracting ' + f.name + ' (see data/addon-log.txt)'); } else app.toast('Extracted ' + f.name);
  }
} });
app.menu({ label: 'Extract with options\u2026', group: 'Archive', when: (s) => s.length > 0 && s.every(isArc), run: (s) => window7('7zG.exe', ['x', '-ad', '-spd', '-scsUTF-8', '-an', '-ai@' + app.listFile(s.map(i => i.path)), '-o' + folder(s) + '*']) });
app.menu({ label: 'Open in 7-Zip', group: 'Archive', when: (s) => s.length === 1 && isArc(s[0]), run: (s) => window7('7zFM.exe', [s[0].path]) });
