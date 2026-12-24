// Shows a folder of 3D assets, with everything below it, as one tile per asset: a material with all its texture maps, a model, an HDRI.
// Nothing on the disk is moved or changed. A tile stands for its files: dragging, copying, tagging and deleting it does so for all of them.

// ---------- telling files apart ----------
const IMAGES = 'png jpg jpeg tif tiff exr hdr tga bmp webp dds psd jxl avif', MODELS = 'fbx obj glb gltf usd usda usdc usdz abc stl ply dae 3ds', PROJECTS = 'blend max c4d ma mb skp ztl zpr hip hipnc spp sbs sbsar';
const KIND = {};
IMAGES.split(' ').forEach(x => { KIND['.' + x] = 'image'; });
MODELS.split(' ').forEach(x => { KIND['.' + x] = 'model'; });
PROJECTS.split(' ').forEach(x => { KIND['.' + x] = 'project'; });
const BESIDE = { '.mtl': ['.obj'], '.bin': ['.gltf'] };  // files a model needs and can't be used without
const GROUPS = ['Materials', 'Models', 'HDRIs', 'Projects', 'Images'];

// What a texture is for, by the words its name can end in. Words of several parts are written with a space.
const MAPS = {
  Color: 'color colour col basecolor base color base colour albedo alb diffuse diff dif bc diffusecolor diffuse color',
  Normal: 'normal normals nrm nor nrml norm nm nmap normalmap normal map',
  Roughness: 'roughness rough rgh roughnessmap',
  Glossiness: 'glossiness gloss glossy gls smoothness smooth',
  Metalness: 'metalness metallic metal mtl metalic met',
  Specular: 'specular spec spc reflection refl reflect specularity specularlevel specular level',
  Height: 'height displacement disp displace dsp heightmap height map depth zdepth z depth parallax',
  Bump: 'bump bmp bumpmap',
  Occlusion: 'ao occlusion ambientocclusion ambient occlusion ambient occ occ mixed ao',
  Opacity: 'opacity alpha transparency transparent alphamasked cutout opac',
  Emission: 'emission emissive emit emis glow selfillumination self illumination',
  Translucency: 'translucency translucent transmission trans sss subsurface scattering subsurface',
  Cavity: 'cavity curvature curv',
  Mask: 'mask masks idmask id mask id matid',
  Sheen: 'sheen fuzz',
  Anisotropy: 'anisotropy anisotropic aniso',
  Coat: 'clearcoat clear coat coat',
  Packed: 'orm arm rma mra mrao rmo maskmap mask map aorm metallicroughness metallic roughness metallicsmoothness occlusionroughnessmetallic'
};
const WORDS = {};
Object.keys(MAPS).forEach(k => { const v = MAPS[k].split(' '); v.forEach(w => { WORDS[w] = WORDS[w] || k; }); });
// The words above that only count together, and ones too common to stand alone
['base', 'map', 'level', 'self', 'z', 'mixed', 'clear', 'ambient', 'scattering', 'illumination', 'id'].forEach(w => { delete WORDS[w]; });
const PAIRS = { 'base color': 'Color', 'base colour': 'Color', 'diffuse color': 'Color', 'normal map': 'Normal', 'height map': 'Height', 'bump map': 'Bump', 'roughness map': 'Roughness', 'z depth': 'Height', 'ambient occlusion': 'Occlusion', 'ambient occ': 'Occlusion', 'mixed ao': 'Occlusion', 'self illumination': 'Emission', 'subsurface scattering': 'Translucency', 'subsurface color': 'Translucency', 'sss color': 'Translucency', 'id mask': 'Mask', 'mask map': 'Packed', 'clear coat': 'Coat', 'clearcoat roughness': 'Coat', 'coat roughness': 'Coat', 'clearcoat normal': 'Coat', 'coat normal': 'Coat', 'specular level': 'Specular', 'specular color': 'Specular', 'metallic roughness': 'Packed', 'metallic smoothness': 'Packed' };
const LETTERS = { d: 'Color', c: 'Color', a: 'Color', b: 'Color', n: 'Normal', r: 'Roughness', m: 'Metalness', h: 'Height', s: 'Specular', e: 'Emission', o: 'Occlusion', g: 'Glossiness' };  // T_Rock_D, T_Rock_N: only believed when a set has a color and a normal map
const EXTRA = /^(gl|dx|opengl|directx|ogl|png|jpe?g|tiff?|exr|tga|var\d*|lod\d*|srgb|linear|raw|8|16|32|8bit|16bit|32bit|bit|hires|lowres|udim|10[0-9]{2}|\d+k|\d{3,5}x\d{3,5}|256|512|1024|2048|4096|8192|16384)$/;
const SIZE = /^(\d+k|\d{3,5}x\d{3,5}|256|512|1024|2048|4096|8192|16384)$/;
const PREVIEW = /^(popup|sp|3840|preview|previews|thumb|thumbnail|render|rendered|sphere|ball|cube|plane|flat|cover|icon|cyl|cylinder|shaderball)$/;

// The words of a name and where each one starts: "Wood_BaseColor-2K" is Wood, Base, Color, 2K.
function words(stem) {
  const r = [], re = /\d+[kK](?![a-zA-Z])|\d+x\d+|\d+|[A-Z]+(?![a-z])|[A-Z]?[a-z]+|[^\x00-\x7f]+/g;
  for (let m; (m = re.exec(stem));) r.push({ t: m[0].toLowerCase(), at: m.index, end: m.index + m[0].length });
  return r;
}
const sizeOf = (w) => { for (let i = w.length - 1; i >= 0; i--) if (SIZE.test(w[i].t)) { const n = parseInt(w[i].t, 10); return /k$/.test(w[i].t) ? n : Math.max(1, Math.round(n / 1024)); } return 0; };
// Drops sizes, file types and so on from the end.
const strip = (w, n) => { while (n > 0 && EXTRA.test(w[n - 1].t)) n--; return n; };
// The map a name ends in, as { map, from: the word it starts at, to }, or null.
function mapAt(w, n) {
  if (n > 1 && PAIRS[w[n - 2].t + ' ' + w[n - 1].t]) return { map: PAIRS[w[n - 2].t + ' ' + w[n - 1].t], from: n - 2, to: n };
  const m = n > 0 && WORDS[w[n - 1].t];
  return m ? { map: m, from: n - 1, to: n } : null;
}
// What a texture is: { base: the name of the set, map, sure, gl: 'DirectX' or 'OpenGL', size: in K }. Null if the name doesn't say.
function read(stem) {
  const w = words(stem);
  let n = strip(w, w.length), at = mapAt(w, n), tail = '';
  if (!at && n > 1 && /^\d{1,3}$/.test(w[n - 1].t)) {  // leaf_diffuse_01
    const k = strip(w, n - 1);
    at = mapAt(w, k);
    if (at) tail = ' ' + w[n - 1].t;
  }
  let sure = true;
  if (at && /^(Metalness|Specular)$/.test(at.map)) {  // Tiles_COL_1K_METALNESS: made for the metalness workflow, but the map is the color
    const k = strip(w, at.from), before = k < at.from && mapAt(w, k);
    if (before) at = before;
  }
  if (!at && n > 1 && w[n - 1].t.length === 1 && LETTERS[w[n - 1].t] && stem[w[n - 1].at - 1] === '_') { at = { map: LETTERS[w[n - 1].t], from: n - 1, to: n }; sure = false; }
  if (!at) return null;
  let from = at.from, map = at.map;
  if (/^(Roughness|Metalness|Height)$/.test(map)) for (let p; from > 0 && (p = mapAt(w, from)) && /^(ao|occlusion|roughness|curv|curvature|cavity)$/.test(w[from - 1].t); from = p.from) map = 'Packed';  // several maps in the channels of one picture
  const rest = w.slice(at.from).map(x => x.t).join(' ');
  from = strip(w, from);
  const base = from ? stem.slice(0, w[from - 1].end) : '';
  return { base, tail, map, sure, gl: map === 'Normal' ? (/\b(dx|directx)\b/.test(rest + ' ' + w.slice(0, at.from).map(x => x.t).slice(-2).join(' ')) ? 'DirectX' : /\b(gl|ogl|opengl)\b/.test(rest + ' ' + w.slice(0, at.from).map(x => x.t).slice(-2).join(' ')) ? 'OpenGL' : '') : '', size: sizeOf(w) };
}

// ---------- grouping ----------
// A folder's name for a set whose files have none. One that is only a number gets the folder above it too.
const folderName = (dir) => /^\d*$/.test(leaf(dir)) && leaf(parent(dir)) ? leaf(parent(dir)) + ' ' + leaf(dir) : leaf(dir);
const leaf = (p) => p.slice(p.lastIndexOf('\\') + 1), parent = (p) => p.slice(0, p.lastIndexOf('\\'));
const extOf = (n) => { const i = n.lastIndexOf('.'); return i > 0 ? n.slice(i).toLowerCase() : ''; };
const API = /(^|[ _\-.])(gl|dx|opengl|directx|ogl)$/i;  // Metal_OpenGL_normal: the set is Metal

// The assets among the files of one folder. Each has kind, name, files (the one that stands for it first), picture and, for materials, maps.
// pins: { path in lower case: group }: files the user put together, or '' for one to leave alone.
function groupFolder(dir, files, pins) {
  const out = [], sets = {}, pinned = {}, loose = [], pics = [], models = [], byStem = {}, projects = {};
  for (const f of files) {
    const name = f.name || leaf(f.path), ext = extOf(name), stem = ext ? name.slice(0, -ext.length) : name, x = { f, name, ext, stem, kind: KIND[ext] };
    (byStem[stem.toLowerCase()] = byStem[stem.toLowerCase()] || []).push(x);
    const pin = pins && pins[f.path.toLowerCase()];
    if (pin) { x.map = read(stem); (pinned[pin] = pinned[pin] || []).push(x); continue; }
    if (x.kind === 'model') models.push(x);
    else if (x.kind === 'project') out.push(projects[stem.toLowerCase()] = { kind: 'Projects', name: stem, files: [f], ext, picture: '' });
    else if (x.kind === 'image') {
      const m = pin === '' ? null : read(stem);
      if (!m) { pics.push(x); continue; }
      x.map = m;
      m.base = m.base.replace(API, '');
      const key = (m.base + m.tail).toLowerCase() || '\n';
      (sets[key] = sets[key] || []).push(x);
    }
  }
  const material = (list, name) => {
    const maps = {}, sizes = {};
    list.forEach(x => { if (!x.map) return; maps[x.map.map] = 1; if (x.map.size) sizes[x.map.size] = 1; });
    const order = Object.keys(MAPS), rank = (x) => x.map ? order.indexOf(x.map.map) * 100 - Math.min(99, x.map.size) : 9999;
    list.sort((a, b) => rank(a) - rank(b));
    return { kind: 'Materials', name, files: list.map(x => x.f), maps: order.filter(k => maps[k]), sizes: Object.keys(sizes).map(Number).sort((a, b) => a - b), picture: '' };
  };
  const taken = {}, lone = {};
  for (const id in pinned) { const l = pinned[id], first = l.filter(x => x.map && x.map.base)[0]; out.push(material(l, first ? first.map.base : l[0].stem)); }
  for (const key in sets) {
    const list = sets[key], kinds = {};
    list.forEach(x => { kinds[x.map.map] = 1; });
    const sure = list.filter(x => x.map.sure).length, n = Object.keys(kinds).length;
    const m = list[0].map;
    if (n < 2 && sure && m.base) { lone[key] = list; continue; }
    if (n < 2 || (!sure && !(kinds.Color && kinds.Normal))) { list.forEach(x => pics.push(x)); continue; }
    const set = material(list, m.base + m.tail.replace(' ', '_') || folderName(dir) || 'Material');
    taken[key] = set;
    out.push(set);
  }
  // A picture named after a set, or with a word such as "preview" after it, shows what the set looks like.
  const names = Object.keys(taken), rest = [];
  // One map by itself, such as a roughness map of scratches, is a material if it comes in several sizes or with a preview.
  const about = (x) => { const w = words(x.stem); let n = w.length; while (n > 0 && (EXTRA.test(w[n - 1].t) || PREVIEW.test(w[n - 1].t))) n--; return n && n < w.length ? x.stem.slice(0, w[n - 1].end).toLowerCase() : ''; };
  const shown = {};
  if (Object.keys(lone).length) pics.forEach(x => { if (!x.map) shown[about(x)] = 1; });
  for (const key in lone) {
    const l = lone[key], sizes = {};
    l.forEach(x => { sizes[x.map.size] = 1; });
    if (!shown[key] && Object.keys(sizes).length < 2) { l.forEach(x => pics.push(x)); continue; }
    out.push(taken[key] = material(l, l[0].map.base + l[0].map.tail.replace(' ', '_')));
  }
  for (const x of pics) {
    const w = words(x.stem);
    let n = w.length;
    while (n > 0 && (EXTRA.test(w[n - 1].t) || PREVIEW.test(w[n - 1].t))) n--;
    const project = !x.map && projects[x.stem.toLowerCase()];  // decal.png beside decal.blend shows what both look like
    if (project) project.picture = x.f.path;
    const set = x.kind === 'image' && !x.map && !(pins && pins[x.f.path.toLowerCase()] === '') && (taken[x.stem.toLowerCase()] || (n && taken[x.stem.slice(0, w[n - 1].end).toLowerCase()]) || (!n && names.length === 1 && taken[names[0]]) || (project && names.length === 1 && names[0] === '\n' && taken['\n']));
    if (set) { set.files.push(x.f); set.picture = set.picture || x.f.path; } else rest.push(x);
  }
  for (const x of models) {
    const files = [x.f];
    for (const y of byStem[x.stem.toLowerCase()]) if (BESIDE[y.ext] && BESIDE[y.ext].indexOf(x.ext) >= 0) files.push(y.f);
    const a = { kind: 'Models', name: x.stem, files, ext: x.ext, picture: '' };
    loose.push(a);
    out.push(a);
  }
  // The frames of a rendered sequence
  const runs = {};
  for (const x of rest) if (/^\.(exr|tga|tiff?)$/.test(x.ext) && !x.map) { const m = /^(.*?)[ ._-]?(\d{3,})$/.exec(x.stem); if (m && !SIZE.test(m[2])) { const k = m[1].toLowerCase() + x.ext; (runs[k] = runs[k] || { name: m[1], list: [] }).list.push(x); } }
  for (const k in runs) if (runs[k].list.length >= 12) {
    const l = runs[k].list.sort((a, b) => a.stem < b.stem ? -1 : 1);
    l.forEach(x => { x.used = true; });
    out.push({ kind: 'Images', name: runs[k].name || leaf(dir), files: l.map(x => x.f), ext: l[0].ext, frames: l.length, picture: l[l.length >> 1].f.path });
  }
  // One HDRI often comes in several sizes, with a small picture of it.
  const skies = {}, plain = [];
  for (const x of rest) {
    if (x.used) continue;
    const w = words(x.stem), n = strip(w, w.length), base = n ? x.stem.slice(0, w[n - 1].end) : x.stem;
    x.base = base;
    if ((x.ext === '.hdr' || x.ext === '.exr') && !x.map) (skies[base.toLowerCase()] = skies[base.toLowerCase()] || []).push(x); else plain.push(x);
  }
  const sky = {};
  for (const key in skies) {
    const l = skies[key].sort((a, b) => sizeOf(words(b.stem)) - sizeOf(words(a.stem)));
    out.push(sky[key] = { kind: 'HDRIs', name: l[0].base, files: l.map(x => x.f), ext: l[0].ext, sizes: l.map(x => sizeOf(words(x.stem))).filter(n => n).reverse(), picture: '' });
  }
  for (const x of plain) {
    const w = words(x.stem);
    let n = w.length;
    while (n > 0 && (EXTRA.test(w[n - 1].t) || PREVIEW.test(w[n - 1].t))) n--;
    const s = !x.map && (sky[x.stem.toLowerCase()] || (n && sky[x.stem.slice(0, w[n - 1].end).toLowerCase()]));
    const m = !s && !x.map && loose.filter(a => a.name.toLowerCase() === x.stem.toLowerCase() || (n && n < w.length && a.name.toLowerCase() === x.stem.slice(0, w[n - 1].end).toLowerCase()))[0];
    if (s) { s.files.push(x.f); s.picture = s.picture || x.f.path; }
    else if (m) { m.files.push(x.f); m.picture = m.picture || x.f.path; }
    else out.push({ kind: 'Images', name: x.stem, files: [x.f], ext: x.ext, map: x.map && x.map.map });
  }
  return out;
}

// ---------- the view ----------
const NAMES = Object.keys(KIND).concat(Object.keys(BESIDE)).map(x => '*' + x).join(';'), SKIP = '.git;node_modules;__pycache__;$RECYCLE.BIN;.alg_meta;.mayaSwatches;__MACOSX';
const ONE = { Materials: 'Material', Models: 'Model', HDRIs: 'HDRI', Projects: 'Project', Images: 'Image' };
const same = (a, b) => a.toLowerCase() === b.toLowerCase(), titleFor = (folder) => 'Assets in ' + (leaf(folder.replace(/\\$/, '')) || folder);
const showing = (pane) => !!pane.path && pane.title === titleFor(pane.path);
const panes = () => [app.pane, app.other].filter(p => p.shown !== false);
const number = (n) => String(n).replace(/\B(?=(\d{3})+$)/g, ',');
const latest = {};  // by folder: the newest look at it, and what it found

function noteFor(a) {
  const n = a.files.length, k = (a.sizes || []).map(s => s + 'K').join(', ');
  if (a.kind === 'Materials') return n + (n === 1 ? ' file' : ' files') + (k ? '  \u00b7  ' + k : '');
  const type = (a.ext || '').slice(1).toUpperCase();
  if (a.frames) return a.frames + ' frames  \u00b7  ' + type;
  return (a.map ? a.map + ' map' : type) + (k ? '  \u00b7  ' + k : '');
}
// The picture for a tile: one that came with it, or else the smallest color map, which is the quickest to read.
function pictureFor(a) {
  if (a.picture) return a.picture;
  if (a.kind === 'HDRIs') return a.files[a.files.length - 1].path;
  if (a.kind !== 'Materials') return '';
  const color = a.files.filter(f => { const m = read(f.name.slice(0, f.name.length - extOf(f.name).length)); return m && m.map === 'Color'; });
  return color.length ? color[color.length - 1].path : '';
}
async function look(folder) {
  const files = await app.find({ dirs: folder, names: NAMES, kind: 'files', skip: SKIP, limit: 400000 });
  const pins = app.store.get('pins', {}), dirs = {}, together = {}, all = [];
  for (const f of files) {
    if (f.name.slice(0, 2) === '._') continue;  // what a Mac leaves beside each file
    const pin = pins[f.path.toLowerCase()], into = pin ? together : dirs, key = pin || parent(f.path);
    (into[key] = into[key] || []).push(f);
  }
  let n = 0;
  for (const set of [dirs, together]) for (const key in set) {
    for (const a of groupFolder(set === dirs ? key : parent(set[key][0].path), set[key], pins)) all.push(a);
    n += set[key].length;
    if (n > 15000) { n = 0; await app.sleep(1); }  // the window shares this thread
  }
  all.forEach(a => { a.order = GROUPS.indexOf(a.kind) + a.name.toLowerCase().replace(/\d+/g, d => ('00000000' + d).slice(-Math.max(8, d.length))); });
  return all.sort((a, b) => a.order < b.order ? -1 : a.order > b.order ? 1 : 0);
}
function put(folder, keep) {
  const have = latest[folder.toLowerCase()], hide = app.store.get('hide', []);
  if (!have || !have.all) return;
  const list = have.all.filter(a => hide.indexOf(a.kind) < 0), title = titleFor(folder);
  const tiles = list.map(a => ({ label: a.name, note: noteFor(a), kind: ONE[a.kind], picture: pictureFor(a), files: a.files.map(f => ({ path: f.path, size: f.size, modified: f.modified })) }));
  const groups = list.map(a => a.kind);
  for (const pane of panes()) if (same(pane.path, folder) && (keep ? pane.title === title : pane === have.pane || !panes().some(p => p !== pane && same(p.path, folder)) || pane.path === app.pane.path)) {
    const fresh = pane.title !== title;
    pane.show(title, tiles, groups, { keep });
    if (fresh) pane.view = 'thumbs';
    if (!keep) break;
  }
  app.refreshStatus();
}
async function show(folder, keep) {
  const key = folder.toLowerCase(), mine = latest[key] = { all: latest[key] && latest[key].all }, start = Date.now();
  if (!keep) app.toast('Looking for assets\u2026');
  const all = await look(folder);
  if (latest[key] !== mine) return;  // a newer look has started
  mine.all = all;
  mine.took = Date.now() - start;
  if (!panes().some(p => same(p.path, folder))) return;
  if (!all.length && !keep) return app.toast('No 3D assets in ' + titleFor(folder).slice(10));
  put(folder, keep);
  if (!keep) { const n = {}; all.forEach(a => { n[a.kind] = (n[a.kind] || 0) + 1; }); app.toast(GROUPS.filter(g => n[g]).map(g => number(n[g]) + ' ' + (n[g] === 1 ? ONE[g] : g).replace(/^[A-Z](?=[a-z])/, c => c.toLowerCase())).join(', ')); }
  follow();
}

// Keeps the lists up to date. A big folder is looked through again less often.
let watched = '', due = {};
function follow() {
  const now = panes().filter(showing).map(p => p.path);
  if (now.join('|') === watched) return;
  watched = now.join('|');
  app.watch(now, async (folder) => {
    if (due[folder]) return;
    due[folder] = true;
    const last = latest[folder.toLowerCase()];
    await app.sleep(Math.max(1000, (last && last.took || 0) * 5));
    due[folder] = false;
    if (panes().some(p => showing(p) && same(p.path, folder))) await show(folder, true);
  });
}
app.on('navigate', follow);

const toggle = () => {
  const pane = app.pane, folder = pane.path;
  if (!folder) return app.toast('Open a folder first');
  if (showing(pane)) { delete latest[folder.toLowerCase()]; return pane.go(folder); }
  return show(folder);
};
app.command({ title: 'Assets: materials, models and HDRIs', key: 'Ctrl+Shift+E', group: 'Assets', run: toggle });
app.menu({ label: 'Show as assets', when: (items) => items.length === 1 && items[0].isDir, run: ([f]) => { app.pane.go(f.path); return show(f.path); } });

const kinds = (at) => {
  const hide = app.store.get('hide', []), i = app.choose(GROUPS.map(g => ({ label: g, on: hide.indexOf(g) < 0 })));
  if (i < 0) return;
  const g = GROUPS[i];
  app.store.set('hide', hide.indexOf(g) < 0 ? hide.concat(g) : hide.filter(x => x !== g));
  panes().filter(showing).forEach(p => put(p.path, true));
};
app.command({ title: 'Kinds of assets to show', group: 'Assets', run: kinds });
app.status(path => {
  if (!panes().some(p => showing(p) && same(p.path, path))) return '';
  const hide = app.store.get('hide', []);
  return { text: hide.length ? GROUPS.filter(g => hide.indexOf(g) < 0).join(', ') || 'No kinds' : 'All assets', tip: 'Click to choose the kinds of assets to show' };
}, { click: kinds });

// ---------- one asset ----------
// Its files, in a new tab of their folder.
async function files(list) {
  const dir = parent(list[0]);
  app.pane.go(dir, { newTab: true });
  for (let i = 0; i < 100; i++) {
    await app.sleep(50);
    if (!same(app.pane.path, dir)) return;
    if (app.pane.items.some(x => same(x.path, list[0]))) break;
  }
  app.pane.select(list);
}
app.on('open', (item) => {
  if (!item.files || item.files.length < 2 || KIND[item.ext] !== 'image') return false;
  files(item.files);
  return true;
});
const tiles = () => showing(app.pane) ? app.pane.tiles.filter(t => t.files) : [];
app.menu({ label: 'Show its files', group: 'Asset', when: () => { const t = tiles(); return t.length === 1 && t[0].files.length > 1; }, run: () => files(tiles()[0].files) });

// Corrections by hand, remembered by path
const pin = (paths, id) => {
  const pins = app.store.get('pins', {});
  paths.forEach(p => { if (id === null) delete pins[p.toLowerCase()]; else pins[p.toLowerCase()] = id; });
  app.store.set('pins', pins);
  return show(app.pane.path, true);
};
const isPinned = (t) => { const pins = app.store.get('pins', {}); return t.some(x => x.files.some(p => pins[p.toLowerCase()] !== undefined)); };
const pictures = (t) => t.length && t.every(x => x.files.every(p => KIND[extOf(p)] === 'image'));
app.menu({ label: 'Group as one asset', group: 'Asset', when: () => { const t = tiles(); return t.length > 1 && pictures(t); }, run: () => { const all = [].concat(...tiles().map(t => t.files)); return pin(all, all[0].toLowerCase()); } });
app.menu({ label: 'Take apart', group: 'Asset', when: () => { const t = tiles(); return t.length === 1 && t[0].files.length > 1 && pictures(t); }, run: () => pin(tiles()[0].files, '') });
app.menu({ label: 'Group automatically again', group: 'Asset', when: () => isPinned(tiles()), run: () => pin([].concat(...tiles().map(t => t.files)), null) });
app.on('moved', (pairs) => {
  const pins = app.store.get('pins', {});
  let any = false;
  (pairs || []).forEach(([from, to]) => { const k = from.toLowerCase(); if (pins[k] !== undefined) { pins[to.toLowerCase()] = pins[k]; delete pins[k]; any = true; } });
  if (any) app.store.set('pins', pins);
});

app.section({
  title: 'Files of the asset',
  when: () => { const t = tiles(); return t.length === 1 && t[0].files.length > 1; },
  rows: () => tiles()[0].files.map(p => {
    const name = leaf(p), m = KIND[extOf(p)] === 'image' && read(name.slice(0, name.length - extOf(p).length));
    return [m ? m.map + (m.gl ? ' (' + m.gl + ')' : '') + (m.size ? ' ' + m.size + 'K' : '') : extOf(p).slice(1).toUpperCase(), name];
  })
});
