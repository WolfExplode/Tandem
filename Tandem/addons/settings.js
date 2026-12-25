// The look of the app. Changes show straight away.
const S = app.settings, ACCENTS = { 'Teal': '#4DB8A8', 'Blue': '#5B9DF0', 'Purple': '#A98BE8', 'Pink': '#E07FB0', 'Orange': '#E8995A', 'Green': '#7DBB6A', 'Gray': '#9AA4B2' };
const THEMES = { 'Dark': 'dark', 'Black': 'black', 'Light': 'light' }, name = (o, v) => Object.keys(o).filter(k => o[k] === v)[0];
app.command({ title: 'Settings', key: 'Ctrl+,', run: () => { let startup = app.startup(), folders = app.opensFolders(); app.panel({
  title: 'Settings', height: 280,
  fields: [
    { key: 'theme', label: 'Theme', type: 'choice', options: Object.keys(THEMES), value: name(THEMES, S.get('theme', 'dark')) },
    { key: 'accent', label: 'Accent color', type: 'choice', options: Object.keys(ACCENTS).concat(['Custom']), value: name(ACCENTS, S.get('accent', '#4DB8A8')) || 'Custom' },
    { key: 'custom', label: 'Custom color', value: S.get('accent', '#4DB8A8'), hint: '#4DB8A8' },
    { key: 'checkboxes', label: 'Checkboxes beside files', type: 'check', value: S.get('checkboxes', false) },
    { key: 'gridLines', label: 'Grid lines in details', type: 'check', value: S.get('gridLines', false) },
    { key: 'friendlyDates', label: 'Say Today and Yesterday', type: 'check', value: S.get('friendlyDates', true) },
    { key: 'hoverInfo', label: 'Show details of the file under the mouse', type: 'check', value: S.get('hoverInfo', true) },
    { key: 'autoThumbs', label: 'Thumbnails for picture folders', type: 'check', value: S.get('autoThumbs', true) },
    { key: 'blankUp', label: 'Double-click a blank spot to go up', type: 'check', value: S.get('blankUp', true) },
    { key: 'console', label: 'Run console programs in here', type: 'check', value: S.get('console', true) },
    { key: 'history', label: 'Remember the folders I open', type: 'check', value: S.get('history', true) },
    { key: 'editsChangeDate', label: 'Editing details updates Modified', type: 'check', value: S.get('editsChangeDate', false) },
    { key: 'typing', label: 'Typing in a list', type: 'choice', options: ['Filters it', 'Jumps to a name'], value: S.get('typing', 'filter') === 'find' ? 'Jumps to a name' : 'Filters it' },
    { key: 'editor', label: 'Editor for addons', value: S.get('editor', ''), hint: 'Found by itself, or a program: code.exe' },
    { key: 'closeToTray', label: 'Keep running in the tray when closed', type: 'check', value: S.get('closeToTray', true) },
    { key: 'startup', label: 'Start with Windows, in the tray', type: 'check', value: startup },
    { key: 'folders', label: 'Open folders from other programs', type: 'check', value: folders },
    { key: 'admin', label: 'Run as administrator', type: 'check', value: app.admin() }
  ],
  change: (v, p) => {
    const c = v.accent === 'Custom' ? v.custom.trim() : ACCENTS[v.accent];
    const want = { theme: THEMES[v.theme], checkboxes: v.checkboxes, gridLines: v.gridLines, friendlyDates: v.friendlyDates, hoverInfo: v.hoverInfo, autoThumbs: v.autoThumbs, blankUp: v.blankUp, console: v.console, history: v.history, editsChangeDate: v.editsChangeDate, typing: v.typing === 'Filters it' ? 'filter' : 'find', closeToTray: v.closeToTray };
    if (v.editor.trim() !== S.get('editor', '')) S.set('editor', v.editor.trim());
    if (/^#[0-9a-f]{6}$/i.test(c)) want.accent = c;
    Object.keys(want).forEach(k => { if (S.get(k, null) !== want[k]) S.set(k, want[k]); });
    // Windows can refuse these, and then the tick goes away again.
    if (v.startup !== startup) { startup = app.startup(v.startup); if (startup !== v.startup) p.set('startup', startup); }
    if (v.folders !== folders) { folders = app.opensFolders(v.folders); if (folders !== v.folders) p.set('folders', folders); }
    if (v.admin !== app.admin()) { const now = app.admin(v.admin); if (now !== v.admin) p.set('admin', now); }
  }
}); } });
