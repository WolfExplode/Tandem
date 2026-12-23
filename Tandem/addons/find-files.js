// Finds files by any mix of rules: names, contents, dates, sizes, tags, details inside the files. Results open as a list you can sort, select and act on.
// Rows and text are two views of the same rules. What each rule asks for is worked out in "test" and answered by app.find.
const kb = 1024, mb = kb * kb, gb = mb * kb, DAY = 864e5;
const BYTES = { bytes: 1, KB: kb, MB: mb, GB: gb }, LONG = { seconds: 1e7, minutes: 6e8, hours: 3.6e10 };
const EXTS = {
  Picture: 'jpg jpeg jfif png gif bmp webp tif tiff heic avif psd kra svg ico raw cr2 cr3 nef arw dng', Music: 'mp3 flac wav m4a aac ogg opus wma aiff alac', Video: 'mp4 mkv avi mov wmv webm m4v mpg mpeg flv ts',
  Document: 'pdf doc docx docm odt rtf txt md xls xlsx xlsm ods csv ppt pptx pptm odp epub', Archive: 'zip 7z rar tar gz bz2 xz zst iso cab', Program: 'exe msi bat cmd ps1 com scr'
};
const ATTRS = { 'Read-only': 'readonly', Hidden: 'hidden', System: 'system', Archive: 'archive', Compressed: 'compressed', Encrypted: 'encrypted', 'Online only': 'offline', 'Always kept on this PC': 'pinned', 'Not indexed': 'notIndexed' };
const LABELS = { 'Any label': '', Red: '#e57373', Orange: '#f0a35e', Yellow: '#e6cf5c', Green: '#7cc576', Blue: '#6fa8ee', Purple: '#b08ce8', Done: '\uE73E', Important: '\uE8C9', 'To do': '\uE823', Favorite: '\uE734' };  // as in labels.js
const t = (what, hint) => ({ kind: 'text', what, hint }), n = (what, units, o) => Object.assign({ kind: 'number', what, units }, o), d = (what, prop) => ({ kind: 'date', what, prop }), c = (options, make) => ({ kind: 'choice', options, make });
const S = (x) => 'System.' + x;
const FIELDS = {
  'Name': t('name', 'report  or  *.jpg;*.png'), 'Name without extension': t('stem'), 'Extension': t('ext', 'pdf'),
  'Contents': t('contents', 'text inside the file, also in PDF, Word, Excel and PowerPoint files'),
  'Kind': c(['File', 'Folder', 'Link or shortcut'].concat(Object.keys(EXTS)), (v) => EXTS[v] ? { match: 'all', rules: [{ what: 'is', value: 'file' }, { what: 'name', is: 'like', value: EXTS[v].split(' ').map(x => '*.' + x).join(';') }] } : { what: 'is', value: v === 'Folder' ? 'folder' : v === 'File' ? 'file' : 'link' }),
  'Windows type': t('type', 'JPG File'), 'Size': n('size', BYTES, { unit: 'MB' }), 'Changed': d('modified'), 'Created': d('created'), 'Opened': d('opened'), 'Time of day changed': { kind: 'time', what: 'timeOfDay' },
  'Folder': t('folder', 'part of the path of the folder it is in'), 'Full path': t('path'), 'Path length': n('pathLength'), 'Items in the folder': n('items'), 'Size of the folder': n('folderSize', BYTES, { unit: 'MB' }),
  'Tags': t(S('Keywords')), 'Rating': n(S('Rating'), { stars: 1 }), 'Label': c(Object.keys(LABELS), (v) => LABELS[v] ? { what: 'label', value: LABELS[v] } : { what: 'label', is: 'empty', not: true }), 'Comment': t(S('Comment')),
  'Attribute': c(Object.keys(ATTRS), (v) => ({ what: 'is', value: ATTRS[v] })), 'Owner': t(S('FileOwner')), 'Link target': t('target', 'where a shortcut or link leads'),
  'Any detail': t(['Title', 'Subject', 'Author', 'Comment', 'Keywords', 'Company', 'Copyright', 'Music.Artist', 'Music.AlbumTitle', 'Music.AlbumArtist', 'Music.Genre', 'Music.Composer', 'Photo.CameraModel'].map(S), 'title, artist, author, camera\u2026'),
  'Title': t(S('Title')), 'Author': t(S('Author')), 'Subject': t(S('Subject')), 'Company': t(S('Company')), 'Copyright': t(S('Copyright')), 'Last saved by': t(S('Document.LastAuthor')), 'Pages': n(S('Document.PageCount')), 'Document created': d(S('Document.DateCreated'), true),
  'Width': n([S('Image.HorizontalSize'), S('Video.FrameWidth')], { pixels: 1 }), 'Height': n([S('Image.VerticalSize'), S('Video.FrameHeight')], { pixels: 1 }), 'Bit depth': n(S('Image.BitDepth')),
  'Date taken': d(S('Photo.DateTaken'), true), 'Camera': t(S('Photo.CameraModel')), 'Camera maker': t(S('Photo.CameraManufacturer')), 'Lens': t(S('Photo.LensModel')), 'ISO': n(S('Photo.ISOSpeed')), 'F-number': n(S('Photo.FNumber'), null, { fine: true }), 'Exposure time': n(S('Photo.ExposureTime'), { seconds: 1 }, { fine: true }), 'Focal length': n(S('Photo.FocalLength'), { mm: 1 }, { fine: true }),
  'Length': n(S('Media.Duration'), LONG, { unit: 'minutes' }), 'Artist': t(S('Music.Artist')), 'Album artist': t(S('Music.AlbumArtist')), 'Album': t(S('Music.AlbumTitle')), 'Genre': t(S('Music.Genre')), 'Composer': t(S('Music.Composer')), 'Year': n(S('Media.Year')), 'Track': n(S('Music.TrackNumber')),
  'Audio bitrate': n(S('Audio.EncodingBitrate'), { kbps: 1000 }), 'Sample rate': n(S('Audio.SampleRate'), { Hz: 1, kHz: 1000 }), 'Video bitrate': n(S('Video.TotalBitrate'), { kbps: 1000, Mbps: 1e6 }), 'Frame rate': n(S('Video.FrameRate'), { fps: 1000 })
};
const TEXT = { 'contains': 'contains', "doesn't contain": '!contains', 'is': 'equals', 'is not': '!equals', 'starts with': 'starts', 'ends with': 'ends', 'matches': 'like', "doesn't match": '!like', 'fits the regular expression': 'regex', 'has any of the words': 'any', 'has all the words': 'all', 'is blank': 'empty', "isn't blank": '!empty' };
const IN_FILES = ['contains', "doesn't contain", 'has any of the words', 'has all the words', 'matches', 'fits the regular expression'];
const AGO = { hours: 0, days: 1, weeks: 7, months: 0, years: 0 };
const opsOf = (f) => { const x = FIELDS[f]; return f === 'Contents' ? IN_FILES : x.kind === 'text' ? Object.keys(TEXT) : x.kind === 'number' ? ['is', 'is not', 'at least', 'at most', 'more than', 'less than', 'between'] : x.kind === 'date' ? ['in the last', 'older than', 'on', 'after', 'before', 'between'] : x.kind === 'time' ? ['after', 'before', 'between'] : ['is', 'is not']; };
const blank = (op) => / blank$/.test(op), ago = (op) => op === 'in the last' || op === 'older than';
const unitsOf = (r) => { const x = FIELDS[r.f]; return x.kind === 'date' ? (ago(r.op) ? Object.keys(AGO) : []) : x.units ? Object.keys(x.units) : []; };
const GROUPS = { 'All of these': 'all', 'Any of these': 'any', 'None of these': 'none', 'A folder holding something with all of these': 'holds' };
const OPTS = [['aa', 'match case', 'Aa'], ['ww', 'whole words', 'Words'], ['ac', 'match accents', '\u00e9']];
const rule = (f, op, v, o) => { const x = FIELDS[f]; return Object.assign({ f, op: op || opsOf(f)[0], v: v === undefined ? (x.options ? x.options[0] : '') : String(v), v2: '', u: x.kind === 'date' ? 'days' : x.unit || Object.keys(x.units || {})[0] || '' }, o); };
const group = (g, rules) => ({ g, rules });
const fresh = () => group('all', [rule('Name'), rule('Contents')]);

// ---------- what a rule asks for ----------
const num = (s, r) => { if (!/^\s*-?[\d.,]+\s*$/.test(s)) throw new Error(r.f + ': "' + s + '" isn\'t a number'); return parseFloat(s.replace(',', '.')); };
// "2026", "2026-12", "2026-12-31", "2026-12-31 14:30", today or yesterday, as the time it starts and the time it ends
function span(s, r) {
  s = s.trim().toLowerCase();
  const at = new Date(); at.setHours(0, 0, 0, 0);
  if (s === 'today' || s === 'yesterday') { if (s !== 'today') at.setDate(at.getDate() - 1); const e = new Date(at); e.setDate(e.getDate() + 1); return [+at, +e]; }
  const m = /^(\d{4})(?:-(\d\d?)(?:-(\d\d?)(?:[ t](\d\d?):(\d\d))?)?)?$/.exec(s), g = m && m.slice(1).map(x => x === undefined ? null : +x);
  const make = (y, mo, da, h, mi) => +new Date(y, mo, da, h, mi);
  if (!m || (g[1] !== null && (g[1] < 1 || g[1] > 12)) || (g[2] !== null && new Date(g[0], g[1] - 1, g[2]).getDate() !== g[2]) || g[3] > 23 || g[4] > 59) throw new Error(r.f + ': "' + s + '" isn\'t a date. Write it like 2026-12-31');
  const [y, mo, da, h, mi] = g, from = make(y, (mo || 1) - 1, da || 1, h || 0, mi || 0);
  return [from, h !== null ? from + 60000 : da !== null ? make(y, mo - 1, da + 1, 0, 0) : mo !== null ? make(y, mo, 1, 0, 0) : make(y + 1, 0, 1, 0, 0)];
}
const clock = (s, r) => { const m = /^\s*(\d\d?):(\d\d)\s*$/.exec(s); if (!m || m[1] > 23 || m[2] > 59) throw new Error(r.f + ': "' + s + '" isn\'t a time. Write it like 14:30'); return m[1] * 60 + +m[2]; };
function since(r) {
  const k = num(r.v, r), at = new Date();
  if (r.u === 'hours') return +at - k * 36e5;
  at.setHours(0, 0, 0, 0);
  if (r.u === 'months') at.setMonth(at.getMonth() - k); else if (r.u === 'years') at.setFullYear(at.getFullYear() - k); else at.setDate(at.getDate() - k * AGO[r.u] + 1);  // the last 1 days is today
  return +at;
}
// Turns a row into a rule for app.find, or null if it isn't filled in.
function test(r) {
  if (r.on === false) return null;
  if (r.rules) {
    const rules = r.rules.map(test).filter(x => x);
    return !rules.length ? null : r.g === 'holds' ? { match: 'all', inside: true, rules } : { match: r.g, rules };
  }
  const x = FIELDS[r.f], two = r.op === 'between', has = (s) => s.trim() !== '';
  if (!blank(r.op) && !has(r.v) && !(two && has(r.v2))) return null;
  if (x.kind === 'choice') { const m = x.make(r.v); if (r.op === 'is not') m.not = !m.not; return m; }
  if (x.kind === 'text') { let is = TEXT[r.op]; if (/contains$/.test(is) && /^(name|stem|ext|path|folder)$/.test(x.what) && /[*?]/.test(r.v)) is = is.replace('contains', 'like');  /* names can't hold these, so they are wildcards */ return { what: x.what, is: is.replace('!', ''), not: is[0] === '!', value: r.v, matchCase: !!r.aa, wholeWords: !!r.ww, matchAccents: !!r.ac }; }
  const out = { what: x.what }, lim = (a, b) => { if (a !== null) out.min = a; if (b !== null) out.max = b; return out; };
  if (x.kind === 'time') return two ? (has(r.v) && has(r.v2) && clock(r.v, r) > clock(r.v2, r) ? { match: 'any', rules: [{ what: x.what, min: clock(r.v, r) }, { what: x.what, max: clock(r.v2, r) }] } : lim(has(r.v) ? clock(r.v, r) : null, has(r.v2) ? clock(r.v2, r) : null)) : r.op === 'after' ? lim(clock(r.v, r), null) : lim(null, clock(r.v, r) - 1);
  if (x.kind === 'date') {
    out.date = !!x.prop;
    if (ago(r.op)) return r.op === 'in the last' ? lim(since(r), null) : lim(null, since(r) - 1);
    const a = has(r.v) ? span(r.v, r) : null, b = two && has(r.v2) ? span(r.v2, r) : null;
    return two ? lim(a && a[0], b && b[1] - 1) : r.op === 'on' ? lim(a[0], a[1] - 1) : r.op === 'after' ? lim(a[1], null) : lim(null, a[0] - 1);
  }
  const k = x.units ? x.units[r.u] || 1 : 1, v = has(r.v) ? num(r.v, r) * k : null, near = x.fine ? k * .0005 : k / 2;
  if (two) return lim(v, has(r.v2) ? num(r.v2, r) * k : null);
  if (r.op === 'at least') return lim(v, null);
  if (r.op === 'at most') return lim(null, v);
  if (r.op === 'more than') return lim(x.fine ? v + 1e-6 : Math.floor(v) + 1, null);
  if (r.op === 'less than') return lim(null, x.fine ? v - 1e-6 : Math.ceil(v) - 1);
  if (r.op === 'is not') out.not = true;
  return k === 1 && !x.fine ? lim(v, v) : lim(v - near, v + near - (x.fine ? 0 : 1));  // 10 MB means what is shown as 10 MB
}

// ---------- rules as text ----------
function write(r, deep) {
  const pad = '  '.repeat(deep || 0) + (r.on === false ? '# ' : '');
  if (r.rules) return [pad + Object.keys(GROUPS).filter(k => GROUPS[k] === r.g)[0] + ':'].concat(r.rules.map(x => write(x, (deep || 0) + 1))).join('\n');
  const o = OPTS.filter(([k]) => r[k]).map(x => x[1]).join(', ');
  return pad + r.f + ' ' + r.op + (blank(r.op) ? '' : ' ' + (r.op === 'between' ? r.v + ' and ' + r.v2 : r.v)) + (unitsOf(r).length ? ' ' + r.u : '') + (o && FIELDS[r.f].kind === 'text' ? ' (' + o + ')' : '');
}
const starts = (s, list) => list.filter(k => { const a = s.toLowerCase(), b = k.toLowerCase(); return a === b || a.startsWith(b + ' '); }).sort((a, b) => b.length - a.length)[0];
function read(text) {
  let root = null; const open = [];
  text.split('\n').forEach((line, i) => {
    if (!line.trim()) return;
    const bad = (m) => { throw new Error('Line ' + (i + 1) + ': ' + m); };
    const deep = /^\s*/.exec(line)[0].replace(/\t/g, '  ').length;
    let s = line.trim(), on = true, r;
    if (/^#/.test(s)) { on = false; s = s.slice(1).trim(); }
    const g = Object.keys(GROUPS).filter(k => k.toLowerCase() === s.replace(/:$/, '').toLowerCase())[0];
    if (g) r = group(GROUPS[g], []);
    else {
      const f = starts(s, Object.keys(FIELDS)); if (!f) bad('"' + s + '" doesn\'t start with something to look at, such as Name or Size');
      s = s.slice(f.length).trim();
      const op = starts(s, opsOf(f)); if (!op) bad(f + ' goes with: ' + opsOf(f).join(', '));
      s = s.slice(op.length).replace(/^ /, ''); r = rule(f, op, '');
      const x = FIELDS[f];
      if (x.kind === 'text') { const m = /^(.*?)\s*\(([^()]+)\)$/.exec(s), names = m && m[2].split(',').map(y => y.trim().toLowerCase()); if (names && names.every(y => OPTS.some(o => o[1] === y))) { OPTS.forEach(o => { if (names.includes(o[1])) r[o[0]] = true; }); s = m[1]; } }
      const units = unitsOf(r), u = units.filter(y => s.toLowerCase().endsWith(' ' + y.toLowerCase()) || (y.length < 5 && s.toLowerCase().endsWith(y.toLowerCase())))[0];
      if (u) { r.u = u; s = s.slice(0, -u.length).trim(); } else if (units.length && s.trim() && units.length > 1) bad('add one of: ' + units.join(', '));
      if (op === 'between') { const m = /^(.*?)\s*\band\b\s*(.*)$/.exec(s); if (!m && s) bad('write between \u2026 and \u2026'); r.v = m ? m[1].trim() : ''; r.v2 = m ? m[2].trim() : ''; } else r.v = s;
      if (x.options) { r.v = x.options.filter(y => y.toLowerCase() === s.toLowerCase())[0]; if (r.v === undefined) bad(f + ' can be: ' + x.options.join(', ')); }
    }
    if (!on) r.on = false;
    if (!root && r.rules) { root = r; open.push([deep, r]); return; }
    if (!root) { root = group('all', []); open.push([-1, root]); }
    while (open.length > 1 && open[open.length - 1][0] >= deep) open.pop();
    open[open.length - 1][1].rules.push(r);
    if (r.rules) open.push([deep, r]);
  });
  return root || fresh();
}

// ---------- the panel ----------
const WHERE = ['This tab', 'New tab', 'Other pane'];
let panel = null, tree = null, nodes = [], asText = null, found = [], turn = 0, busy = 0;
const copy = (x) => JSON.parse(JSON.stringify(x));
function rows(focus) {
  const out = []; nodes = [];
  const add = (r, up, deep, off) => {
    const faint = off || r.on === false;
    const i = nodes.push({ r, up }) - 1, k = (s) => i + '.' + s, cells = up ? [{ key: k('on'), type: 'check', w: 16, value: r.on !== false, hover: r.on !== false, tip: 'Untick to leave this out without deleting it' }] : [];
    const cell = (key, type, w, value, o) => cells.push(Object.assign({ key: k(key), type, w, value, focus: focus === k(key) || (focus && focus.r === r && focus.key === key) }, o));
    if (r.rules) {
      cell('g', 'choice', r.g === 'holds' ? 280 : 130, Object.keys(GROUPS).filter(x => GROUPS[x] === r.g)[0], { options: Object.keys(GROUPS).slice(0, up ? 4 : 3) });
      cell('rule', 'button', 82, '+ Add rule', { quiet: true }); cell('group', 'button', 92, '+ Add group', { quiet: true, hover: true, tip: 'Rules that are judged together, like brackets' });
      cells.push({ type: 'label', value: '' }); if (up) cell('del', 'button', 26, '\uE711', { hover: true, tip: 'Remove the group' });
    } else {
      const x = FIELDS[r.f], units = unitsOf(r);
      cell('f', 'choice', 150, r.f, { options: Object.keys(FIELDS) }); cell('op', 'choice', / /.test(r.op) && r.op.length > 20 ? 172 : 140, r.op, { options: opsOf(r.f) });
      const hint = x.kind === 'date' && !ago(r.op) ? '2026-12-31  or  2026-12-31 14:30' : x.kind === 'time' ? '14:30' : r.op === 'matches' || r.op === "doesn't match" ? '* and ? are wildcards; separate several with ;' : / words$/.test(r.op) ? 'words, or "several words"' + (r.op.includes('any') ? '; +must have  -must not' : '') : x.hint || '';
      if (blank(r.op)) cells.push({ type: 'label', value: '' });
      else if (x.options) { cell('v', 'choice', 230, r.v, { options: x.options }); cells.push({ type: 'label', value: '' }); }
      else { cell('v', 'text', x.kind === 'number' || ago(r.op) ? 110 : 0, r.v, { hint }); if (r.op === 'between') { cells.push({ type: 'label', w: 24, value: 'and' }); cell('v2', 'text', x.kind === 'number' ? 110 : 0, r.v2, { hint }); } }
      if (units.length > 1) cell('u', 'choice', 92, r.u, { options: units }); else if (units.length) cells.push({ type: 'label', w: 60, value: units[0] });
      if (x.kind === 'number' || ago(r.op)) cells.push({ type: 'label', value: '' });
      if (x.kind === 'text' && !blank(r.op)) { const on = OPTS.filter(o => r[o[0]]); cell('opt', 'button', on.length ? 30 + on.length * 28 : 26, on.map(o => o[2]).join(' ') || '\uE712', { quiet: true, hover: !on.length, tip: 'More: match case, whole words, accents' }); }
      cell('del', 'button', 26, '\uE711', { hover: true, tip: 'Remove this rule' });
    }
    out.push({ indent: deep, cells, faint });
    if (r.rules) r.rules.forEach(y => add(y, r, deep + 1, faint));
  };
  add(tree, null, 0);
  return out;
}
const textRow = () => [{ cells: [{ key: 'text', type: 'area', value: asText, focus: true }] }];
const draw = (focus) => panel.rows(asText === null ? rows(focus) : textRow());
// The options that are usually left alone. Folded away, the line says how many are in use.
const EXTRA = ['skip', 'everything', 'where', 'hidden', 'keep'];
let extra = app.store.get('extra', false);
function fold(p) {
  const v = p.values, n = [v.skip.trim(), v.everything.trim(), v.where !== WHERE[0], v.hidden, v.keep].filter(x => x).length;
  p.set('extra', extra ? 'Fewer options' : 'More options' + (n ? ' (' + n + ' in use)' : '')); p.show(EXTRA, extra);
}
function edited(key, v) {
  if (key === 'extra') { extra = !extra; app.store.set('extra', extra); return fold(panel); }
  if (key === 'text') { asText = v; return; }
  const [i, k] = key.split('.'), at = nodes[+i]; if (!at || asText !== null) return;
  const { r, up } = at;
  if (k === 'v' || k === 'v2' || k === 'u') { r[k] = v; return; }
  if (k === 'on') { r.on = v; return draw(); }
  if (k === 'g') { r.g = GROUPS[v]; return draw(); }
  if (k === 'opt') { const j = app.choose(OPTS.map(o => ({ label: o[1].charAt(0).toUpperCase() + o[1].slice(1), on: !!r[o[0]] })), { at: 'button' }); if (j < 0) return; r[OPTS[j][0]] = !r[OPTS[j][0]]; return draw(); }
  if (k === 'f') { if (v === r.f) return; const y = rule(v), same = FIELDS[v].kind === FIELDS[r.f].kind && FIELDS[v].kind !== 'choice'; if (same) { y.v = r.v; y.v2 = r.v2; if (opsOf(v).includes(r.op)) y.op = r.op; if (unitsOf(y).includes(r.u)) y.u = r.u; } ['v2'].concat(OPTS.map(o => o[0])).forEach(z => { if (!same) delete r[z]; }); Object.assign(r, y); return draw(); }
  if (k === 'op') { if (v === r.op) return; r.op = v; return draw(); }
  if (k === 'del') { up.rules.splice(up.rules.indexOf(r), 1); return draw({ r: up, key: 'rule' }); }
  const y = k === 'group' ? group(r.g === 'any' ? 'all' : 'any', [rule('Name')]) : rule('Name');
  r.rules.push(y);
  draw({ r: y.rules ? y.rules[0] : y, key: 'v' });
}
// Searches saved by earlier versions had fixed boxes.
function upgrade(v) {
  if (v.rules) return copy(v);
  const r = [], add = (...a) => r.push(rule(...a));
  if (v.names) add('Name', /[*?;]/.test(v.names) ? 'matches' : 'contains', v.names);
  if (v.contains) add('Contents', 'contains', v.contains, { aa: !!v.matchCase });
  if (v.kind === 'Files' || v.kind === 'Folders') add('Kind', 'is', v.kind.slice(0, -1));
  if (v.min || v.min === 0) add('Size', 'at least', v.min); if (v.max || v.max === 0) add('Size', 'at most', v.max);
  const days = { 'Today': 1, 'Last 7 days': 7, 'Last 30 days': 30, 'Last year': 365 }[v.when]; if (days) add('Changed', 'in the last', days);
  (v.tags || '').split(';').map(x => x.trim()).filter(x => x).forEach(x => add('Tags', 'is', x));
  if (/^\d/.test(v.stars || '')) add('Rating', 'at least', v.stars[0]);
  if (!r.some(x => x.f === 'Name')) r.unshift(rule('Name')); if (!r.some(x => x.f === 'Contents')) r.splice(1, 0, rule('Contents'));
  return { rules: group('all', r), skip: v.skip || '', deep: v.deep !== false, hidden: !!v.hidden };
}
const READY = {
  'Empty folders': group('all', [rule('Items in the folder', 'is', 0)]), 'Changed today': group('all', [rule('Kind', 'is', 'File'), rule('Changed', 'in the last', 1)]), 'Larger than 500 MB': group('all', [rule('Size', 'more than', 500)]),
  'Paths too long for some programs': group('all', [rule('Path length', 'at least', 260)])
};
const now = (v) => { if (asText !== null) tree = read(asText); return { rules: tree, skip: v.skip, everything: v.everything, where: v.where, deep: v.deep, hidden: v.hidden, keep: v.keep }; };
function first(r) { if (r.on === false) return ''; if (!r.rules) return r.v.trim() || (blank(r.op) ? r.f + ' ' + r.op : ''); for (const x of r.rules) { const s = first(x); if (s) return s; } return ''; }

async function go(v, listed) {
  const p = panel, mine = ++turn, pane = app.pane, items = listed ? pane.items.map(i => i.path) : null;
  let where, all, from = items;
  try { all = now(v); where = test(tree) || { match: 'all', rules: [] }; } catch (e) { return p.status(e.message); }
  if (!v.dir.trim() && !from && !v.everything.trim()) return p.status('Choose a folder to look in');
  if (!where.rules.length && !from && !v.everything.trim()) return p.status('Fill in a rule first');
  app.store.set('last', all);
  const title = first(tree) || v.everything || 'everything', old = v.keep ? found : [];
  const live = () => mine === turn && panel === p;
  let last = { looked: 0, unread: 0 }, r;
  p.status('Searching\u2026'); p.button(1, { hidden: false });
  if (busy) app.stop();  // a new search replaces the one that is running
  busy = mine;
  const over = () => { if (busy === mine) busy = 0; if (panel === p && mine === turn) p.button(1, { hidden: true }); };
  try {
    if (!from && v.everything.trim()) from = await app.everything(v.everything, { max: 200000 });
    if (!live()) return over();
    const o = { dirs: listed ? [] : v.dir.split(';').filter(x => x.trim()), where, skip: listed ? '' : v.skip + ';$Recycle.Bin;System Volume Information', deep: v.deep || !!listed, hidden: v.hidden || !!listed, partial: true, progress: (x) => { last = x; if (live()) p.status(x.found + ' found, looking\u2026 ' + x.looked); } };
    if (from) o.from = from;
    r = await app.find(o);
  } catch (e) { over(); if (live()) p.status(e.message); return; }
  over();
  if (!live()) return;
  turn++;  // no more progress
  const paths = r.map(f => f.path), seen = {}; paths.forEach(x => { seen[x.toLowerCase()] = 1; });
  found = old.filter(x => !seen[x.toLowerCase()] && app.exists(x)).concat(paths);
  p.status(paths.length + ' found' + (r.length >= 100000 ? ' (stopped there)' : '') + (old.length ? ', ' + found.length + ' listed' : '') + (last.unread ? '. ' + last.unread + ' couldn\'t be read' : ''));
  if (v.where === WHERE[1] && !listed && !v.keep) pane.go(pane.path || v.dir.split(';')[0].trim(), { newTab: true });
  (v.where === WHERE[2] && !listed ? app.other : pane).show('Found: ' + title, found);
}
function saved(v) {
  const list = app.store.get('saved', {}), names = Object.keys(list), ready = Object.keys(READY);
  const i = app.choose((v ? ['Save this search\u2026', ''] : []).concat(names, names.length ? [''] : [], ready, names.length ? ['', 'Forget one\u2026'] : []), { at: v ? 'button' : '' }) - (v ? 2 : 0);
  if (i === -2 && v) {
    let all; try { all = now(v); } catch (e) { return panel.status(e.message); }
    const name = app.ask('Name for this search', first(tree)); if (!name) return;
    list[name] = copy(all); app.store.set('saved', list); return panel.status('Saved as ' + name);
  }
  if (i < 0) return;
  const j = i - names.length - (names.length ? 1 : 0), run = (x) => { open(x, v && v.dir); return go(panel.values); };
  if (i < names.length) return run(list[names[i]]);
  if (j >= 0 && j < ready.length) return run({ rules: READY[ready[j]], deep: true });
  if (j > ready.length) { const k = app.choose(names, { at: v ? 'button' : '' }); if (k >= 0) { delete list[names[k]]; app.store.set('saved', list); app.toast('Forgot ' + names[k]); } }
}
function open(preset, folder) {
  const dir = folder || app.pane.path, was = Object.assign({ skip: '', deep: true }, upgrade(preset || app.store.get('last', {})));
  tree = was.rules; asText = null;
  const value = tree.rules.findIndex(r => !r.rules && r.on !== false && !blank(r.op));
  panel = app.panel({
    title: 'Find files',
    fields: [
      { key: 'dir', label: 'Look in', type: 'folder', value: dir, hint: 'separate several with ;' },
      { key: 'deep', label: 'Include subfolders', type: 'check', value: was.deep !== false },
      { key: 'extra', type: 'button' },
      { key: 'skip', label: 'Leave out', value: was.skip, hint: 'node_modules;*.tmp;D:\\Old', hidden: true },
      { key: 'everything', label: 'Start from', value: was.everything || '', hint: 'an Everything search, for speed', hidden: true },
      { key: 'where', label: 'Show results in', type: 'choice', options: WHERE, value: was.where || WHERE[0], hidden: true },
      { key: 'hidden', label: 'Include hidden files', type: 'check', value: !!was.hidden, hidden: true },
      { key: 'keep', label: 'Keep earlier results', type: 'check', value: !!was.keep, hidden: true }
    ],
    rows: rows(value < 0 ? null : { r: tree.rules[value], key: tree.rules[value].f && FIELDS[tree.rules[value].f].options ? 'f' : 'v' }), cell: edited,
    close: () => { panel = null; turn++; },
    buttons: [
      { label: 'Find', run: (v) => go(v) },
      { label: 'Stop', run: () => app.stop() },
      { label: '\uE712', run: (v, p) => {
        const i = app.choose(['Search only what is listed now', '', 'Saved searches\u2026', asText === null ? 'Edit as text' : 'Edit as rows', 'Clear the rules'], { at: 'button' });
        if (i === 0) return go(v, true);
        if (i === 2) return saved(v);
        if (i === 4) { tree = fresh(); asText = null; p.status(''); return draw({ r: tree.rules[0], key: 'v' }); }
        if (i !== 3) return;
        if (asText === null) { asText = write(tree); p.status('One rule per line, two spaces for each group. # turns a line off'); } else { try { tree = read(asText); asText = null; p.status(''); } catch (e) { return p.status(e.message); } }
        draw();
      } }
    ]
  });
  panel.button(1, { hidden: true });
  fold(panel);
  panel.status('Fill in what you know, then press Enter');
}
app.command({ title: 'Find files', key: 'Ctrl+F', group: 'Find', run: () => open() });
app.command({ title: 'Saved searches\u2026', group: 'Find', run: () => saved(null) });
