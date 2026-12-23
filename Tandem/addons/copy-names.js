// Right-click items for copying paths and names.
const some = (items) => items.length > 0;
app.menu({ label: 'Copy full path', when: some, run: (items) => { app.clipboard = items.map(i => i.path).join('\r\n'); } });
app.menu({ label: 'Copy name', when: some, run: (items) => { app.clipboard = items.map(i => i.name).join('\r\n'); } });
