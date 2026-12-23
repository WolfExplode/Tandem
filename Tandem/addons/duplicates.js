// Finds files that exist more than once and groups the copies together.
app.command({
  title: 'Find duplicates', group: 'Find',
  run: () => {
    let sets = [];
    const pick = (order, what) => (v, p) => {
      if (!sets.length) return p.status('Search first');
      const left = sets.map(s => s.filter(f => app.exists(f.path))).filter(s => s.length > 1);
      app.pane.select([].concat(...left.map(s => s.slice().sort(order).slice(1))).map(f => f.path));
      p.status('Selected every copy except the ' + what + ' one. Delete moves them to the Recycle Bin.');
    };
    app.panel({
      title: 'Find duplicates',
      fields: [
        { key: 'dir', label: 'Look in', type: 'folder', value: app.pane.path },
        { key: 'by', label: 'Same', type: 'choice', options: ['Contents', 'Name and size', 'Name'], value: 'Contents' },
        { key: 'names', label: 'Only these', hint: '*.jpg;*.png' },
        { key: 'skip', label: 'Leave out', hint: 'node_modules;*.tmp' },
        { key: 'min', label: 'At least (KB)', type: 'number', value: 1 },
        { key: 'deep', label: 'Include subfolders', type: 'check', value: true }
      ],
      buttons: [
        { label: 'Find', run: async (v, p) => {
          p.status('Reading folders…');
          sets = [];
          try {
            const files = await app.find({ dirs: v.dir, names: v.names, skip: v.skip, deep: v.deep, minSize: (v.min || 0) * 1024, limit: 1e9 });
            const group = (list, key) => { const m = new Map(); list.forEach(f => { const k = key(f); m.has(k) ? m.get(k).push(f) : m.set(k, [f]); }); return [...m.values()].filter(g => g.length > 1); };
            const name = f => f.name.toLowerCase();
            if (v.by === 'Name') sets = group(files, name);
            else if (v.by === 'Name and size') sets = group(files, f => name(f) + '|' + f.size);
            else {
              const maybe = group(files, f => f.size), all = [].concat(...maybe);
              let done = 0, next = 0;
              const work = async () => { while (next < all.length) { const f = all[next++]; try { f.hash = await app.hash(f.path); } catch (e) { if (/Stopped/.test(e.message)) throw e; f.hash = f.path; } if (++done % 20 === 0) p.status('Comparing ' + done + ' of ' + all.length); } };
              await Promise.all([work(), work(), work()]);
              sets = [].concat(...maybe.map(g => group(g, f => f.hash)));
            }
          } catch (e) { return p.status(e.message); }
          sets.sort((a, b) => b[0].size * (b.length - 1) - a[0].size * (a.length - 1));
          const extra = sets.reduce((n, s) => n + s[0].size * (s.length - 1), 0), count = sets.reduce((n, s) => n + s.length - 1, 0);
          app.pane.show('Duplicates', [].concat(...sets).map(f => f.path), [].concat(...sets.map((s, i) => s.map(() => (i + 1) + '. ' + s[0].name))));
          p.status(sets.length ? count + ' extra copies using ' + app.formatSize(extra) : 'No duplicates');
        } },
        { label: 'Stop', run: () => app.stop() },
        { label: 'Select all but newest', run: pick((a, b) => b.modified - a.modified, 'newest') },
        { label: 'Select all but oldest', run: pick((a, b) => a.modified - b.modified, 'oldest') }
      ]
    });
  }
});
