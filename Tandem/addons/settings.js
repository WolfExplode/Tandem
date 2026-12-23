// The look of the app. Changes show straight away.
const S = app.settings, ACCENTS = { 'Teal': '#4DB8A8', 'Blue': '#5B9DF0', 'Purple': '#A98BE8', 'Pink': '#E07FB0', 'Orange': '#E8995A', 'Green': '#7DBB6A', 'Gray': '#9AA4B2' };
const THEMES = { 'Dark': 'dark', 'Black': 'black', 'Light': 'light' }, name = (o, v) => Object.keys(o).filter(k => o[k] === v)[0];
app.command({ title: 'Settings', key: 'Ctrl+,', run: () => app.panel({
  title: 'Settings',
  fields: [
    { key: 'theme', label: 'Theme', type: 'choice', options: Object.keys(THEMES), value: name(THEMES, S.get('theme', 'dark')) },
    { key: 'accent', label: 'Accent color', type: 'choice', options: Object.keys(ACCENTS).concat(['Custom']), value: name(ACCENTS, S.get('accent', '#4DB8A8')) || 'Custom' },
    { key: 'custom', label: 'Custom color', value: S.get('accent', '#4DB8A8'), hint: '#4DB8A8' },
    { key: 'checkboxes', label: 'Checkboxes beside files', type: 'check', value: S.get('checkboxes', false) },
    { key: 'gridLines', label: 'Grid lines in details', type: 'check', value: S.get('gridLines', false) },
    { key: 'friendlyDates', label: 'Say Today and Yesterday', type: 'check', value: S.get('friendlyDates', true) }
  ],
  change: (v) => {
    const c = v.accent === 'Custom' ? v.custom.trim() : ACCENTS[v.accent];
    const want = { theme: THEMES[v.theme], checkboxes: v.checkboxes, gridLines: v.gridLines, friendlyDates: v.friendlyDates };
    if (/^#[0-9a-f]{6}$/i.test(c)) want.accent = c;
    Object.keys(want).forEach(k => { if (S.get(k, null) !== want[k]) S.set(k, want[k]); });
  }
}) });
