// Example, off by default: Tools > Addons turns it on. Runs programs on the selected files.
app.button({
  label: 'To MP3', icon: '\uE8D6', tip: 'Convert the selected files to MP3 with ffmpeg',
  run: async () => {
    for (const f of app.pane.selected.filter(i => !i.isDir)) {
      const out = f.path.slice(0, f.path.length - f.ext.length) + '.mp3';
      if (app.exists(out)) { app.toast('Skipped, already exists: ' + out); continue; }
      const r = await app.run(['ffmpeg', '-n', '-i', f.path, out], { title: 'To MP3' });
      if (r.stopped) break;
    }
  }
});
