// Brings a Directory Opus setup over: its Favorites bar, a toolbar and its icons. Opus itself is only read.
// The icons are unpacked from the copy on this PC into Tandem's data folder.
const OPUS = app.env('OPUS_SETTINGS') || app.env('APPDATA') + '\\GPSoftware\\Directory Opus', G = 'Windows';
const inside = (dir, ext) => app.exists(dir) ? app.list(dir).filter(i => !i.isFolder && i.name.toLowerCase().endsWith(ext)) : [];
const plain = s => String(s || '').toLowerCase().replace(/[^a-z0-9]/g, '');

function xml(text) {  // just enough to read Opus's own files
  const un = s => s.replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&apos;/g, "'").replace(/&#(\d+);/g, (m, n) => String.fromCharCode(n)).replace(/&amp;/g, '&');
  const root = { tag: '', at: {}, kids: [], text: '' }, up = [root], re = /<!--[\s\S]*?-->|<[?!][^>]*>|<\/[^>]+>|<([^\s\/>]+)((?:\s+[^\s=\/>]+\s*=\s*"[^"]*")*)\s*(\/?)>|[^<]+/g;
  for (let m; (m = re.exec(text));) {
    const top = up[up.length - 1];
    if (m[1]) { const n = { tag: m[1], at: {}, kids: [], text: '' }; m[2].replace(/([^\s=]+)\s*=\s*"([^"]*)"/g, (x, k, v) => { n.at[k] = un(v); }); top.kids.push(n); if (!m[3]) up.push(n); }
    else if (m[0].startsWith('</')) { if (up.length > 1) up.pop(); }
    else if (m[0][0] !== '<') top.text += un(m[0]);
  }
  return root;
}
const read = p => xml(app.readText(p).replace(/^\uFEFF/, ''));
const all = (n, tag) => n.kids.reduce((r, k) => r.concat(k.tag === tag ? [k] : [], all(k, tag)), []);
const kid = (n, tag) => n.kids.filter(k => k.tag === tag)[0], text = (n, tag) => { const k = kid(n, tag); return k ? k.text.trim() : ''; };

// ---------- favorites ----------
function special(pidl) {  // Opus keeps places such as the Recycle Bin as coded ids only
  const A = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/', b = [];
  let v = 0, n = 0;
  for (const c of pidl.replace(/^\?/, '').replace(/=+$/, '')) { v = (v << 6 | A.indexOf(c)) & 0xFFFFFF; n += 6; if (n >= 8) { n -= 8; b.push(v >> n & 255); } }
  const id = b.slice(7, 23).map(x => ('0' + x.toString(16)).slice(-2)).join('');  // after the block size and the item's own size and kind
  return b.length > 28 ? null : { e04fd020ea3a6910a2d808002b30309d: '', '40f05f6481501b109f0800aa002f954e': 'shell:RecycleBinFolder' }[id];
}
const favorite = (n, lost) => {
  if (n.tag === 'folder') return { type: 'folder', name: n.at.label || 'Folder', items: n.kids.map(k => favorite(k, lost)).filter(x => x) };
  if (n.tag === 'separator') return { type: 'sep' };
  if (n.tag !== 'path') return null;
  const d = kid(n, 'dir') || n, p = text(d, 'pathstring') || special(text(d, 'pidl'));
  if (p === null || p === undefined) { lost.push(n.at.label || 'a favorite'); return null; }
  return { type: 'path', path: p, name: n.at.label || undefined };
};
function favorites(lost) {
  lost = lost || [];
  const f = OPUS + '\\ConfigFiles\\favorites.ofv';
  if (!app.exists(f)) return [];
  const top = read(f).kids.filter(k => k.tag === 'favorites')[0], bar = top && (top.kids.filter(k => k.tag === 'folder' && /bar/i.test(k.at.label))[0] || top);
  return bar ? bar.kids.map(k => favorite(k, lost)).filter(x => x) : [];
}

// ---------- toolbars ----------
const MENUS = { view: 'view', tools: 'tools', more: 'more', help: 'help' };
const ACTS = [[/^set flatview/, 'flat'], [/^set dual/, 'dual'], [/^set metapane/, 'detail'], [/^set tree/, 'tree'], [/^set view=thumbnails/, 'thumbs'], [/^set view=(large|small)icons/, 'thumbs-on'], [/^set view=details/, 'details'], [/^set view=list/, 'list'], [/^set columnsadd=thumbnail/, 'pics'],
  [/^set .*(showhidden|hidden)/, 'hidden'], [/^set checkboxmode/, 'checks'], [/^set gridlines/, 'grid'], [/^set utility=(filelog|undo|output)/, 'output'], [/^go swap|^set swap/, 'swap'], [/^go back/, 'back'], [/^go forward/, 'forward'], [/^go up/, 'up'], [/^go refresh/, 'refresh'], [/^go tabclose/, 'closetab'], [/^go tabundoclose/, 'reopen'], [/^go (current )?newtab/, 'newtab'], [/^go \/mycomputer/, 'pc'],
  [/^undo list/, 'undo-list'], [/^undo/, 'undo'], [/^clipboard cut/, 'cut'], [/^clipboard paste/, 'paste'], [/^clipboard copy$/, 'copy'], [/^copy move/, 'move-other'], [/^copy$/, 'copy-other'], [/^delete/, 'trash'], [/^rename/, 'rename'], [/^createfolder/, 'newfolder'], [/^select all/, 'all'], [/^select invert/, 'invert'], [/^setattr meta/, 'edit-details'], [/^properties$/, 'properties'], [/^favorites add/, 'mark'], [/^prefs customize/, 'customize'], [/^help/, 'keys']];
const same = (a, b) => { a = plain(a); b = plain(b); return a === b || (Math.min(a.length, b.length) > 2 && (a.startsWith(b) || b.startsWith(a))); };
const file = p => {  // Opus's names for standard folders
  const home = app.env('USERPROFILE'), at = { hostdocuments: home + '\\Documents', mydocuments: home + '\\Documents', desktop: home + '\\Desktop', downloads: home + '\\Downloads', profile: home, windows: app.env('WINDIR'), system: app.env('WINDIR') + '\\System32', programfiles: app.env('ProgramFiles'), appdata: app.env('APPDATA'), dopusdata: OPUS };
  p = p.replace(/^\/(\w+)/, (m, k) => at[k.toLowerCase()] || m).replace(/\//g, '\\');
  return p.indexOf(':\\') === 1 && app.exists(p.replace(/,-?\d+$/, '')) ? p.replace(/,0$/, '') : '';
};
function button(b, icons, missing) {
  const label = text(b, 'label').replace(/&(.)/g, '$1').replace(/(\.\.\.|\u2026)$/, ''), pic = text(b, 'icon1'), name = pic.replace(/^#/, ''), show = { icon: 'icon', label: 'text' }[b.at.display] || 'both', field = b.at.field_type || '';
  const runs = b.at.type && b.at.type !== 'normal' ? [] : all(b, 'instruction').map(i => i.text.trim().replace(/^@toggle:if\s+/i, '')).filter(s => s && s[0] !== '@');
  const inner = b.kids.filter(k => k.tag === 'button'), own = b.at.type === 'menu_button' ? all({ kids: b.kids.filter(k => k.tag !== 'button') }, 'instruction').map(i => i.text.trim().replace(/^@toggle:if\s+/i, '')).filter(s => s[0] !== '@') : runs;
  const cmd = own[0] || '', low = cmd.toLowerCase(), act = ACTS.filter(a => a[0].test(low))[0];
  const dress = o => { const p = pic[0] === '#' ? (icons && o.type !== 'button' && icons[name] ? 'set:opus.' + name : '') : file(pic); if (p) o.icon = p; if (show !== 'both') o.show = show; return o; };
  if (field === 'spacer' || low === 'set spacer') return { type: 'gap' };
  if (/^go (queryfield|filterfield)|^find .*queryfield/.test(low) || /search|query/.test(field)) return { type: 'search' };
  if (act) return Object.assign({ type: 'act', id: act[1] }, show === 'both' ? {} : { show });
  if (/^menu|three/.test(b.at.type || '')) {
    if (b.at.type === 'menu' && MENUS[name]) return Object.assign({ type: 'menu', id: name }, show === 'both' ? {} : { show });
    const items = strip(inner, icons, []);
    return items.length ? dress({ type: 'folder', name: label || 'Menu', items }) : null;
  }
  const mine = app.buttons.filter(x => same(x, label) || same(x, cmd))[0];
  if (mine) return dress({ type: 'button', id: mine });
  if (/^prefs$/.test(low)) return dress({ type: 'command', id: 'Settings' });
  const go = /^go "?([a-z]:\\[^"]*|\/\w+[^"]*)"?$/i.exec(cmd);
  if (go && (go[1][1] === ':' ? go[1] : file(go[1]))) return dress({ type: 'path', path: go[1][1] === ':' ? go[1] : file(go[1]), name: label || undefined });
  if (/^"?(\/\w+|[a-z]:)[\\\/].*\.exe\b/i.test(cmd)) {
    const c = cmd.replace(/^"?((?:\/\w+|[a-z]:)[\\\/][^"]*?\.exe)"?/i, (m, p) => '"' + (file(p) || p) + '"').replace(/\{(allfilepath|allfile)\$?\}/g, '{files}').replace(/\{(filepath|file)\$?\}/g, '{file}').replace(/\{sourcepath\$?\}/g, '{folder}').replace(/\{destpath\$?\}/g, '{other}');
    if (!/\{(?!files\}|file\}|folder\}|other\})/.test(c)) return dress({ type: 'run', name: label || 'Program', command: c });
  }
  if (label && !/pathfield|favorites/.test(low)) missing.push(label);
  return null;
}
function strip(list, icons, missing) {
  const r = [];
  list.forEach(b => { const o = button(b, icons, missing); if (o) r.push(o); if (b.at.separate === 'yes' && r.length && r[r.length - 1].type !== 'sep') r.push({ type: 'sep' }); });
  if (r.length && r[r.length - 1].type === 'sep') r.pop();
  return r;
}
const bars = () => inside(OPUS + '\\Buttons', '.dop').map(i => i.name.slice(0, -4));
function current() {  // the toolbar of the default window that isn't the Favorites bar
  const f = OPUS + '\\Layouts\\System\\default.oll', have = bars();
  const on = app.exists(f) ? all(read(f), 'toolbar').map(t => text(t, 'file').replace(/\.dop$/i, '')) : [];
  return on.filter(n => have.indexOf(n) >= 0 && !/favorites/i.test(n))[0] || (have.indexOf('Operations') >= 0 ? 'Operations' : have[0]);
}
function toolbar(name, icons) {
  const missing = [], top = read(OPUS + '\\Buttons\\' + name + '.dop').kids.filter(k => k.tag === 'toolbar')[0], b = top && kid(top, 'buttons');
  return { items: b ? strip(b.kids.filter(k => k.tag === 'button'), icons, missing) : [], missing };
}

// ---------- icons ----------
// Tandem's commands and menu entries, and which Opus icon each one takes.
const NAMES = { view: 'view', tools: 'tools', more: 'more', help: 'help', places: 'recentlist', newfolder: 'makedir', rename: 'rename', 'copy-other': 'copy', 'move-other': 'move', trash: 'delete', undo: 'undo', 'undo-list': 'undolist', cut: 'clipcut', copy: 'clipcopy', paste: 'clippaste', all: 'selectall', invert: 'selectinvert', properties: 'properties', 'edit-details': 'editmeta',
  refresh: 'refresh', pc: 'gomycomputer', history: 'recentlist', path: 'pathfield', search: 'find', palette: 'find', details: 'detailsmode', 'thumbs-on': 'thumbnails', thumbs: 'thumbnails', pics: 'thumbtails', list: 'listmode', flat: 'flatviewgrouped', hidden: 'showhidden', checks: 'checkboxmode', grid: 'gridlines', 'view-default': 'saveprefs', 'view-reset': 'reset', dual: 'dualdisplay', tree: 'foldertree', detail: 'metapane', output: 'outputwindow',
  newtab: 'newtab', closetab: 'closetab', reopen: 'undoclosetab', swap: 'swapsourcedest', mark: 'favoritesadd', customize: 'customize', reload: 'refresh', 'new-addon': 'newcommand', addons: 'folder', keys: 'keyboardmap', guide: 'manual', Settings: 'prefs', folder: 'folder', run: 'play',
  'Grouped by folder': 'flatviewgrouped', 'Files in one list': 'flatviewmixednofolders', 'Files and folders in one list': 'flatviewmixed', Off: 'flatviewoff', 'Sort by': 'sortby', 'Group by': 'groupby', 'Thumbnail size': 'thumbnailsize', Toolbars: 'toolbarlist', Addons: 'script', Find: 'find', Rename: 'rename', Files: 'file', 'Details and labels': 'editmeta', 'Pictures and media': 'imageconversion', Archives: 'pack', Archive: 'pack', Windows: 'window', 'Panes and tabs': 'foldertabs', Select: 'selectall', 'Copy as text': 'copyfilenames', Label: 'setcolor', 'Bookmark this folder': 'favoritesadd', 'Reopen closed tab': 'undoclosetab', 'Close tab': 'closetab', Duplicate: 'duplicatetab', 'Customize\u2026': 'customize', 'Open in a new tab': 'newtab', 'Open in the other pane': 'dualdisplay' };
async function unpack(pack) {
  const dir = app.dataFolder + '\\icons\\opus';
  app.mkdir(dir);
  const r = await app.run([app.env('WINDIR') + '\\System32\\tar.exe', '-xf', OPUS + '\\Icons\\' + pack + '.dis', '-C', dir], { show: 'hidden', title: 'Unpack icons' });
  const list = inside(dir, '.xml')[0];
  if (r.code || !list) throw new Error('Couldn\'t unpack ' + pack);
  const sets = all(read(dir + '\\' + list.name), 'set'), sheets = {}, icons = {}, dark = {};
  const shape = s => all(s, 'icon').map(i => i.at.name + i.at.col + ',' + i.at.row).join();
  sets.filter(s => shape(s) === shape(sets[0])).forEach(s => [s].concat(all(s, 'scale')).forEach(x => { if (x.at.filename) { const f = x.at.filename + (/\.\w+$/.test(x.at.filename) ? '' : '.png'); if (app.exists(dir + '\\' + f)) sheets[f.toLowerCase()] = +x.at.width; } }));
  const mine = {}, night = {};
  all(sets[0], 'icon').forEach(i => { const d = kid(i, 'dark'); mine[i.at.name] = [+i.at.col, +i.at.row]; night[i.at.name] = d ? [+d.at.col, +d.at.row] : mine[i.at.name]; });
  Object.keys(mine).forEach(n => { icons['opus.' + n] = mine[n]; dark['opus.' + n] = night[n]; });
  Object.keys(NAMES).forEach(n => { if (mine[NAMES[n]]) { icons[n] = mine[NAMES[n]]; dark[n] = night[NAMES[n]]; } });
  app.writeText(dir + '\\icons.json', JSON.stringify({ sheets: Object.keys(sheets).map(f => ({ file: f, size: sheets[f] })), icons, dark }));
  app.settings.set('iconSet', '');  // so that a set brought over twice is read again
  app.settings.set('iconSet', 'opus');
  return mine;
}

async function bring(v) {
  const S = app.settings, before = { bars: S.get('bars', null), iconSet: S.get('iconSet', '') }, now = JSON.parse(JSON.stringify(before.bars || app.usualToolbars)), notes = [];
  if (v.icons) await unpack(v.pack);
  const has = v.icons || before.iconSet === 'opus' ? JSON.parse(app.readText(app.dataFolder + '\\icons\\opus\\icons.json')).icons : null, icons = {};
  if (has) Object.keys(has).forEach(k => { if (k.startsWith('opus.')) icons[k.slice(5)] = 1; });
  if (v.toolbar) { const t = toolbar(v.bar, has && icons); if (t.items.length) now.splice(0, 1, { name: 'Main', big: true, items: t.items }); if (t.missing.length) notes.push('No match for ' + t.missing.join(', ')); }
  if (v.favorites) {
    const lost = [], f = favorites(lost), at = now.map(b => b.name).indexOf('Bookmarks');
    if (lost.length) notes.push('Favorites left out: ' + lost.join(', '));
    if (f.length) { if (at < 0) now.splice(1, 0, { name: 'Bookmarks', items: f }); else now[at].items = f; }
  }
  app.store.set('before', before);
  if (v.toolbar || v.favorites) S.set('bars', now);
  return notes.join('. ');
}
app.command({ title: 'Bring over Directory Opus\u2026', group: G, run: () => {
  if (!app.exists(OPUS)) return app.toast('No Directory Opus settings for this user');
  const packs = inside(OPUS + '\\Icons', '.dis').map(i => i.name.slice(0, -4)), names = bars(), fields = [];
  if (names.length) fields.push({ key: 'toolbar', label: 'Toolbar', type: 'check', value: true }, { key: 'bar', label: 'Which toolbar', type: 'choice', options: names, value: current() });
  if (favorites().length) fields.push({ key: 'favorites', label: 'Favorites bar', type: 'check', value: true });
  if (packs.length) fields.push({ key: 'icons', label: 'Icons', type: 'check', value: true }, { key: 'pack', label: 'Which icons', type: 'choice', options: packs, value: packs[0] });
  if (!fields.length) return app.toast('Nothing to bring over');
  const buttons = [{ label: 'Bring over', run: async (v, p) => { const n = await bring(v); p.status(n || 'Done'); } }];
  if (app.store.get('before', null)) buttons.push({ label: 'Put mine back', run: (v, p) => { const b = app.store.get('before'); app.settings.set('bars', b.bars); app.settings.set('iconSet', b.iconSet); p.status('As it was before'); } });
  app.panel({ title: 'Bring over Directory Opus', fields, buttons, change: (v, p) => { if (!v.toolbar) return p.preview('Your toolbars are replaced. "Put mine back" undoes it.'); const t = toolbar(v.bar, null); p.preview([t.items.length + ' of ' + (t.items.length + t.missing.length) + ' buttons have a match'].concat(t.missing.map(m => 'No match: ' + m))); } });
} });
