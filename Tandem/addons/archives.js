// Makes zip files and unpacks zip, 7z, rar and tar with tools that come with Windows.
const ARC = /\.(zip|7z|rar|tar|tgz|gz|xz|bz2|cab|iso)$/i;
const free = (p, x) => { let to = p + x; for (let i = 2; app.exists(to); i++) to = p + ' ' + i + x; return to; };
// Paths travel in a text file, so odd names can't be mistaken for commands.
const ps = (script, paths, title) => app.run(['powershell', '-NoProfile', '-Command', "$ErrorActionPreference='Stop';$ProgressPreference='SilentlyContinue';$l=@(Get-Content -LiteralPath '" + app.listFile(paths).replace(/'/g, "''") + "' -Encoding UTF8);" + script], { title, show: 'hidden' });
app.menu({ label: 'Compress to zip', group: 'Archive', when: (s) => s.length > 0, run: async (s) => {
  const first = s[0], to = free(first.path.slice(0, first.path.lastIndexOf('\\') + 1) + (s.length === 1 ? (first.isDir ? first.name : first.name.slice(0, first.name.length - first.ext.length)) : app.pane.path.split('\\').pop() || 'files'), '.zip');
  app.toast('Compressing ' + s.length + (s.length === 1 ? ' item' : ' items'));
  const r = await ps('Compress-Archive -LiteralPath @($l | Select-Object -Skip 1) -DestinationPath $l[0]', [to].concat(s.map(i => i.path)), 'Compress');
  if (r.code || !app.exists(to)) { app.log(r.output); return app.toast('Couldn\'t compress (see data/addon-log.txt)'); }
  app.made('Compress to ' + to.split('\\').pop(), to);
  app.toast('Made ' + to.split('\\').pop());
} });
app.menu({ label: 'Extract to a new folder', group: 'Archive', when: (s) => s.length > 0 && s.every(i => !i.isDir && ARC.test(i.name)), run: async (s) => {
  for (const f of s) {
    const to = free(f.path.replace(ARC, '').replace(/\.tar$/i, ''), '');
    app.toast('Extracting ' + f.name);
    app.mkdir(to);
    const r = /\.zip$/i.test(f.name) ? await ps('Add-Type -AssemblyName System.IO.Compression.FileSystem;[IO.Compression.ZipFile]::ExtractToDirectory($l[0], $l[1])', [f.path, to], 'Extract') : await app.run([app.env('SystemRoot') + '\\System32\\tar.exe', '-xf', f.path, '-C', to], { title: 'Extract', show: 'hidden' });
    if (r.code) { app.log(f.name + ': ' + r.output); app.toast('Problem extracting ' + f.name + ' (see data/addon-log.txt)'); } else app.toast('Extracted ' + f.name);
  }
} });
