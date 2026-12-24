// Shows 3D assets as one tile each: a material with all its texture maps, a model, an HDRI. Either those of one folder, with everything
// below it, or the library: the folders the user keeps assets in, all together.
// The library is an app of two tabs. The Library panel is its home, with the search, the kinds and the folders; what is picked there
// shows in the Assets tab. They open together, and closing the panel closes both.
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
  Metalness: 'metalness metallic metal mtl metalic met mt',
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
// The picture for a tile, if one came with it. Without any, the file that stands for the asset is shown, or a material on a ball.
const pictureFor = (a) => a.picture || (a.kind === 'HDRIs' ? a.files[a.files.length - 1].path : '');
// Which of a material's files are the maps Tandem draws on that ball, by their place among them. The smallest of several sizes will do.
// For a picture that holds several maps, also which channel each is in.
const PACKED = [[/metallic_?roughness$/, { rough: 1, metal: 2 }], [/mask_?map$/, { metal: 0, dark: 1 }], [/metallic_?smoothness$/, { metal: 0 }], [/a?orm$|arm$/, { dark: 0, rough: 1, metal: 2 }], [/rm[ao]$/, { rough: 0, metal: 1, dark: 2 }], [/mrao?$/, { metal: 0, rough: 1, dark: 2 }]];
const PARTS = [['dark', /^(ambient_?occlusion|occlusion|ao)$/], ['rough', /^rough/], ['metal', /^metal/]];
function channels(stem) {
  const name = stem.toLowerCase().replace(/([_\- .]\d+k?)+$/, '').replace(/[\- .]/g, '_'), known = PACKED.filter(p => p[0].test(name))[0];
  if (known) return known[1];
  const o = {};  // rock_AO_Roughness_Metallic: in the order they are named
  (name.match(/ambient_?occlusion|occlusion|roughness|rough|metalness|metallic|metal|height|displacement|disp|cavity|curvature|curv|(^|_)ao(?=_|$)/g) || []).forEach((w, i) => { const part = PARTS.filter(p => p[1].test(w.replace(/^_/, '')))[0]; if (part && i < 3) o[part[0]] = i; });
  return o;
}
function partsOf(files) {
  const o = {};
  files.forEach((f, i) => {
    const name = f.name || leaf(f.path), stem = name.slice(0, name.length - extOf(name).length), m = read(stem);
    if (!m) return;
    if (m.map === 'Color') o.color = i;
    else if (m.map === 'Normal') { const dx = m.gl === 'DirectX'; if (o.normal === undefined || !dx || o.directX) { o.normal = i; o.directX = dx; } }
    else if (m.map === 'Roughness') { o.rough = i; o.roughAt = 0; o.gloss = false; }
    else if (m.map === 'Glossiness' && (o.rough === undefined || o.gloss)) { o.rough = i; o.roughAt = 0; o.gloss = true; }
    else if (m.map === 'Metalness') { o.metal = i; o.metalAt = 0; }
    else if (m.map === 'Occlusion') { o.dark = i; o.darkAt = 0; }
    else if (m.map === 'Packed') { const c = channels(stem); for (const k in c) if (o[k] === undefined || (k === 'rough' && o.gloss)) { o[k] = i; o[k + 'At'] = c[k]; if (k === 'rough') o.gloss = false; } }
  });
  return o.color === undefined && o.normal === undefined ? undefined : o;
}
const ballOf = (a) => a.kind !== 'Materials' || a.picture ? undefined : partsOf(a.files);
// For the 3D view: the largest map of each kind among these files, as { color: { path, at (its channel), invert }, normal... }.
function mapsOf(files) {
  const l = files.slice().reverse(), o = partsOf(l) || {}, r = {}, stem = (f) => { const n = f.name || leaf(f.path); return n.slice(0, n.length - extOf(n).length); };
  ['color', 'normal', 'rough', 'metal', 'dark'].forEach(k => { if (o[k] !== undefined) r[k] = { path: l[o[k]].path, at: o[k + 'At'] || 0, invert: k === 'normal' ? !!o.directX : k === 'rough' && !!o.gloss }; });
  l.forEach(f => { const m = read(stem(f)), k = m && { Emission: 'glow', Opacity: 'see', Roughness: 'rough', Metalness: 'metal', Glossiness: 'rough', Occlusion: 'dark' }[m.map]; if (k && !r[k]) r[k] = { path: f.path, at: 0, invert: m.map === 'Glossiness' }; });
  return r;
}
app.share('maps', mapsOf);
app.share('skies', () => skiesIn());
// The sets of textures among the pictures of one folder, and single pictures as sets of one: [{ name, files, maps, lone }]
app.share('texture sets', (dir, files) => groupFolder(dir, files, app.store.get('pins', {})).filter(a => a.kind === 'Materials' || (a.kind === 'Images' && !a.frames)).map(a => {
  if (a.kind === 'Materials') return { name: a.name, files: a.files, maps: mapsOf(a.files) };
  const m = read(a.name), maps = m ? mapsOf(a.files) : { color: { path: a.files[0].path, at: 0, invert: false } };
  return { name: m && m.base || a.name, files: a.files, maps, lone: true, plain: !m };
}));
const filesIn = (folder) => app.find({ dirs: folder, names: NAMES, kind: 'files', skip: [SKIP].concat(app.store.get('skip', '').trim() || []).join(';'), limit: 400000 });
const byOrder = (a, b) => a.order < b.order ? -1 : a.order > b.order ? 1 : 0;
async function gather(files) {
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
  return all.sort(byOrder);
}
const tileOf = (a) => ({ label: a.name, note: noteFor(a), kind: ONE[a.kind], picture: pictureFor(a), ball: ballOf(a), files: a.files.map(f => ({ path: f.path, size: f.size, modified: f.modified })) });
function put(folder, keep) {
  const have = latest[folder.toLowerCase()], hide = app.store.get('hide', []);
  if (!have || !have.all) return;
  const list = have.all.filter(a => hide.indexOf(a.kind) < 0), title = titleFor(folder);
  const tiles = list.map(tileOf), groups = list.map(a => a.kind);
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
  const all = await gather(await filesIn(folder));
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
  const now = panes().filter(showing).map(p => p.path).concat(P ? folders().map(f => f.path) : []).filter((x, i, l) => l.indexOf(x) === i);
  if (now.join('|') === watched) return;
  watched = now.join('|');
  app.watch(now, async (folder) => {
    if (due[folder]) return;
    due[folder] = true;
    const last = latest[folder.toLowerCase()], part = parts[folder.toLowerCase()];
    await app.sleep(Math.max(1000, Math.max(last && last.took || 0, part && part.took || 0) * 5));
    due[folder] = false;
    if (panes().some(p => showing(p) && same(p.path, folder))) await show(folder, true);
    if (P && inLibrary(folder)) await scan(folder);
  });
}
app.on('navigate', follow);

const toggle = () => {
  const pane = app.pane, folder = pane.path;
  if (!folder) return app.toast('Open a folder first');
  if (showing(pane)) { delete latest[folder.toLowerCase()]; return pane.go(folder); }
  return show(folder);
};
app.command({ title: 'Show this folder as assets', group: 'Assets', run: toggle });
app.menu({ label: 'Show as assets', group: 'Asset', when: (items) => items.length === 1 && items[0].isDir, run: ([f]) => { app.pane.go(f.path); return show(f.path); } });

const kinds = (at) => {
  const hide = app.store.get('hide', []), i = app.choose(GROUPS.map(g => ({ label: g, on: hide.indexOf(g) < 0 })));
  if (i < 0) return;
  showKind(GROUPS[i]);
};
function showKind(g) {
  const hide = app.store.get('hide', []);
  app.store.set('hide', hide.indexOf(g) < 0 ? hide.concat(g) : hide.filter(x => x !== g));
  panes().filter(showing).forEach(p => put(p.path, true));
  if (!P) return;
  if (kind === g) kind = '';
  lay(true);
}
app.command({ title: 'Kinds of assets to show', group: 'Assets', run: kinds });
app.status(path => {
  if (!panes().some(p => showing(p) && same(p.path, path))) return '';
  const hide = app.store.get('hide', []);
  return { text: hide.length ? GROUPS.filter(g => hide.indexOf(g) < 0).join(', ') || 'No kinds' : 'All assets', tip: 'Click to choose the kinds of assets to show' };
}, { click: kinds });

// ---------- the library ----------
// What is in its folders is kept in a file, so that it opens at once; the disk is looked through afterwards and while it is open.
const ICON = '\uE7B8', INDEX = app.dataFolder + '\\library.json', KIND_ICONS = { Materials: '\uE790', Models: '\uE7B8', HDRIs: '\uE706', Projects: '\uE8A5', Images: '\uE8B9' };
const list = app.listTab({ key: 'library', title: 'Assets', icon: ICON, empty: 'Add a folder to the library, and its assets show here', fill: (again) => again ? scan() : fill() });
const bare = (p) => p.replace(/\\+$/, ''), low = (p) => bare(p).toLowerCase(), within = (p, dir) => p === dir || p.indexOf(dir + '\\') === 0;  // both in lower case
const folders = () => app.store.get('library', []), inLibrary = (p) => folders().some(f => same(f.path, p));  // [{ path, out: [folders left out, in lower case] }]
const parts = {};  // by library folder: its files, the assets they make, and a sum that tells whether anything changed
let like = null, looking = '', seer = null;  // like: what the assets are compared with, while they are
let S = null, P = null, all = [], text = '', kind = '', under = '', reading = null, scanning = false, waiting = {}, tree = {};
const unfolded = {};
app.store.get('unfolded', []).forEach(k => { unfolded[k] = true; });

const signOf = (files) => {
  let sum = files.length;
  for (const f of files) { let h = f.size + f.modified % 1e9; for (let i = 0; i < f.path.length; i++) h = (h * 31 + f.path.charCodeAt(i)) | 0; sum = (sum + h) % 9e15; }
  return sum;
};
function save() {
  const o = {};
  folders().forEach(f => {
    const part = parts[f.path.toLowerCase()], dirs = {};
    if (!part) return;
    part.files.forEach(x => { const d = parent(x.path); (dirs[d] = dirs[d] || []).push(leaf(x.path), x.size, x.modified); });
    o[f.path] = dirs;
  });
  app.writeText(INDEX, JSON.stringify({ version: 1, folders: o }));
}
async function readIndex() {
  let o = {};
  try { if (app.exists(INDEX)) o = JSON.parse(app.readText(INDEX)).folders || {}; } catch (e) { app.log('The library file could not be read, so it is made again', String(e)); }
  for (const f of folders()) {
    const dirs = o[f.path], files = [];
    if (!dirs) continue;
    for (const d in dirs) { const l = dirs[d]; for (let i = 0; i < l.length; i += 3) files.push({ path: d + '\\' + l[i], name: l[i], size: l[i + 1], modified: l[i + 2] }); }
    parts[f.path.toLowerCase()] = { files, sign: signOf(files), all: await gather(files) };
  }
}
// The HDRIs of the library, also while it is closed: [{ name, path, files }]
async function skiesIn() {
  let l = [].concat(...folders().map(f => (parts[f.path.toLowerCase()] || { all: [] }).all));  // hidden or not
  if (!P) {
    let o = {};
    const files = [];
    try { if (app.exists(INDEX)) o = JSON.parse(app.readText(INDEX)).folders || {}; } catch (e) { return []; }
    folders().forEach(f => { const dirs = o[f.path] || {}; for (const d in dirs) for (let i = 0; i < dirs[d].length; i += 3) if (/\.(hdr|exr)$/i.test(dirs[d][i])) files.push({ path: d + '\\' + dirs[d][i], name: dirs[d][i], size: dirs[d][i + 1], modified: dirs[d][i + 2] }); });
    l = await gather(files);
  }
  return l.filter(a => a.kind === 'HDRIs').map(a => ({ name: a.name, path: a.files[0].path, files: a.files.map(f => f.path) }));
}
async function fill() {
  if (reading) return;  // asked for twice when Tandem starts: by the tab and by the panel
  await (reading = readIndex());
  reading = null;
  if (!P && !list.isOpen) return;
  lay(false);
  return scan();
}
// Looks through the folders again, or one of them. A second request waits for the first.
async function scan(only) {
  if (only) waiting[only.toLowerCase()] = true; else folders().forEach(f => { waiting[f.path.toLowerCase()] = true; });
  if (scanning) return;
  scanning = true;
  say();
  try {
    for (let key; (key = Object.keys(waiting)[0]);) {
      delete waiting[key];
      const f = folders().filter(x => x.path.toLowerCase() === key)[0];
      if (!f || !app.exists(f.path)) continue;  // a drive that isn't there keeps what was known about it
      const start = Date.now();
      let files = await filesIn(f.path);
      if (!P) return;
      const now = folders().filter(x => x.path.toLowerCase() === key)[0];
      if (!now) continue;
      files = keepIn(now, files);
      const sign = signOf(files), had = parts[key];
      if (had && had.sign === sign) { had.took = Date.now() - start; continue; }
      parts[key] = { files, sign, all: await gather(files), took: Date.now() - start };
      lay(true);
      save();
    }
  } finally { scanning = false; say(); }
}
const keepIn = (f, files) => !(f.out || []).length ? files : files.filter(x => { const p = x.path.toLowerCase(); return !f.out.some(o => within(p, o)); });
async function regroup() {
  for (const key in parts) parts[key].all = await gather(parts[key].files);
  lay(true);
}
// Puts everything in the Assets tab, which then shows only what is picked and searched for.
function lay(keep) {
  const hide = app.store.get('hide', []);
  all = [].concat(...folders().map(f => (parts[f.path.toLowerCase()] || { all: [] }).all)).filter(a => hide.indexOf(a.kind) < 0).sort(byOrder);
  if (list.isOpen && !like) list.fill(all.map(tileOf), all.map(a => a.kind), { keep });
  grow();
  sift();
}
// The folders with assets in them, and how many of each kind are in and below each.
function grow() {
  tree = {};
  const roots = folders().map(f => low(f.path));
  for (const a of all) {
    let d = bare(parent(a.files[0].path)), k = d.toLowerCase(), below = null;
    const root = roots.filter(r => within(k, r))[0];
    if (!root) continue;
    for (;;) {
      const fresh = !tree[k], n = tree[k] = tree[k] || { path: d, all: 0, kids: [] };
      n.all++;
      n[a.kind] = (n[a.kind] || 0) + 1;
      if (below) n.kids.push(below);
      below = fresh && k !== root ? k : null;
      if (k === root) break;
      d = parent(d); k = d.toLowerCase();
    }
  }
  if (under && !tree[under]) under = '';
}
const count = (n, k) => n ? n[k || 'all'] || 0 : 0;
const natural = (k) => k.replace(/\d+/g, d => ('00000000' + d).slice(-Math.max(8, d.length)));
function rows() {
  if (!P) return;
  const l = folders(), r = like ? [{ id: 'x:', text: (like.words ? '' : 'Looks like ') + like.name, icon: '\uE721', side: 'clear', bold: true }] : [], total = (k) => l.reduce((n, f) => n + count(tree[low(f.path)], k), 0), here = (k) => under ? count(tree[under], k) : total(k);
  if (l.length && text.trim() && canDescribe()) r.push({ id: 'd:', text: 'Find by description', icon: '\uE8F2', side: 'Enter' });
  if (l.length) {
    r.push({ id: 'k:', text: 'All assets', icon: '\uE71D', side: number(here('')) });
    GROUPS.forEach(g => { if (total(g)) r.push({ id: 'k:' + g, text: g, icon: KIND_ICONS[g], side: number(here(g)), faint: !here(g) }); });
    r.push({ id: 'h', text: 'Folders', head: true }, { id: 'f:', text: 'All folders', icon: '\uE8F1', side: number(total(kind)) });
  }
  // A folder with a single asset is left to its tile. One without any of this kind stays, in gray, so that nothing jumps around.
  const add = (key, path, name, indent, away) => {
    const n = tree[key], kids = n ? n.kids.filter(k => tree[k].all > 1 || k === under) : [], isOpen = kids.length > 0 && !!unfolded[key];
    r.push({ id: 'f:' + key, text: name, icon: '\uE8D5', side: away ? 'not there' : number(count(n, kind)), faint: away || !count(n, kind), indent, fold: kids.length ? isOpen : 'none', copy: path });
    if (isOpen) kids.map(k => [natural(leaf(k)), k]).sort((a, b) => a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0).forEach(k => add(k[1], tree[k[1]].path, leaf(tree[k[1]].path), indent + 1));
  };
  l.map(f => [natural(leaf(low(f.path))), f]).sort((a, b) => a[0] < b[0] ? -1 : 1).forEach(x => add(low(x[1].path), x[1].path, leaf(bare(x[1].path)) || x[1].path, 0, !app.exists(x[1].path)));
  P.view('places', { rows: r, pick: ['k:' + kind, 'f:' + under], empty: 'Add the folders where you keep textures, models and HDRIs. Their files stay where they are.' });
  P.look('add', { main: !l.length });
  settingRows();
}
let found = 0;
const say = () => { if (P) P.status(like ? (like.shown ? number(found) + ' closest' : '') + (looking || like.busy ? '  \u00b7  ' + (looking || 'searching') : '') : !all.length ? scanning ? 'Looking\u2026' : '' : (found === all.length ? number(all.length) + (all.length === 1 ? ' asset' : ' assets') : number(found) + ' of ' + number(all.length)) + (scanning ? '  \u00b7  updating' : '') + (looking ? '  \u00b7  ' + looking : '')); };
function sift() {
  if (like) {
    const near = nearest();
    list.fill(near.map(tileOf), [], { keep: like.shown });
    like.shown = near.length > 0;
    found = list.sift({ text });
    say();
    return rows();
  }
  found = list.sift({ text, kinds: kind ? [ONE[kind]] : [], under: under && tree[under] ? tree[under].path : '' });
  say();
  rows();
}

// ---------- the folders of the library ----------
function addFolder(path) {
  const l = folders(), key = low(path), into = l.filter(f => within(key, low(f.path)))[0];
  if (into) {  // there already, unless it was left out
    const out = (into.out || []).filter(o => !within(key, o) && !within(o, key));
    if (out.length === (into.out || []).length) return app.toast(leaf(bare(path)) + ' is already in the library' + (key === low(into.path) ? '' : ', as part of ' + leaf(bare(into.path))));
    into.out = out;
  } else {
    const inside = l.filter(f => within(low(f.path), key));  // those give way to the folder they are in
    l.push({ path: path.length > 3 ? bare(path) : path, out: [].concat(...inside.map(f => f.out || [])) });
    inside.forEach(f => { l.splice(l.indexOf(f), 1); delete parts[f.path.toLowerCase()]; });
    unfolded[key] = true;
    keepFolds();
  }
  app.store.set('library', l);
  if (!P) return openLibrary();
  show1st();
  follow();
  grow();
  sift();
  return scan(into ? into.path : l[l.length - 1].path);
}
function dropFolder(key) {
  const l = folders(), root = l.filter(f => low(f.path) === key)[0], into = root || l.filter(f => within(key, low(f.path)))[0];
  if (!into) return;
  if (root) { l.splice(l.indexOf(root), 1); delete parts[root.path.toLowerCase()]; app.toast(leaf(bare(root.path)) + ' is no longer in the library. Its files are untouched'); }
  else into.out = (into.out || []).filter(o => !within(o, key)).concat(key);
  app.store.set('library', l);
  if (under && within(under, key)) under = '';
  follow();
  const part = !root && parts[into.path.toLowerCase()];
  if (part) { part.files = keepIn(into, part.files); part.sign = signOf(part.files); part.all = part.all.filter(a => !within(a.files[0].path.toLowerCase(), key)); }
  lay(true);
  save();
}
const keepFolds = () => app.store.set('unfolded', Object.keys(unfolded));
function bringBack(path, key) {  // one folder that was left out, or all of them
  const l = folders();
  l.forEach(x => { if (x.path === path) x.out = key ? x.out.filter(o => o !== key) : []; });
  app.store.set('library', l);
  rows();
  return scan(path);
}
function folderMenu(key) {
  const f = folders().filter(x => low(x.path) === key)[0], path = f ? f.path : tree[key] && tree[key].path;
  if (!path) return;
  const on = [['Open in a tab', () => app.pane.go(path, { newTab: true })]];
  if (f) on.push(['Look for changes now', () => scan(f.path)]);
  if (f && (f.out || []).length) on.push(['Bring back what was left out (' + f.out.length + ')', () => bringBack(f.path)]);
  on.push([f ? 'Remove from the library' : 'Leave out of the library', () => dropFolder(key)]);
  const i = app.choose(on.map(x => x[0]));
  if (i >= 0) return on[i][1]();
}

// ---------- its settings ----------
const written = {};  // folders left out are kept in lower case; this finds how they are written
function writtenAs(root, path) {
  if (written[path]) return written[path];
  let at = bare(root);
  for (const n of path.slice(at.length + 1).split('\\')) { const d = app.exists(at) && app.list(at).filter(f => f.isDir && f.name.toLowerCase() === n)[0]; at += '\\' + (d ? d.name : n); }
  return written[path] = at.slice(bare(root).length + 1);
}
let shown = '', typed = 0;
function settingRows() {
  if (!S) return;
  const l = folders(), hide = app.store.get('hide', []), r = [{ cells: [{ type: 'label', value: 'Folders' }, { key: 'add', type: 'button', value: 'Add a folder', w: 120 }] }];
  l.forEach((f, i) => {
    r.push({ indent: 1, cells: [{ type: 'label', value: (leaf(bare(f.path)) || f.path) + (app.exists(f.path) ? '' : '  (not there)') + '  \u00b7  ' + parent(bare(f.path)), tip: f.path }, { key: 'out:' + i, type: 'button', value: 'Leave out\u2026', w: 100, tip: 'Pick a folder inside this one that the library should skip' }, { key: 'drop:' + i, type: 'button', value: 'Remove', w: 90, tip: 'Takes it out of the library. Its files are untouched' }] });
    (f.out || []).forEach((o, k) => r.push({ indent: 2, faint: true, cells: [{ type: 'label', value: 'without ' + writtenAs(f.path, o), tip: o }, { key: 'back:' + i + ':' + k, type: 'button', value: 'Bring back', w: 90 }] }));
  });
  r.push({ cells: [{ type: 'label', value: 'Leave out every folder named', w: 190 }, { key: 'skip', value: app.store.get('skip', ''), hint: 'Such as: backup; old*', tip: 'Names with ; between them. * stands for anything' }] });
  r.push({ cells: [{ type: 'label', value: 'Show' }] });
  GROUPS.forEach(g => r.push({ indent: 1, cells: [{ key: 'kind:' + g, type: 'check', value: hide.indexOf(g) < 0, w: 16 }, { type: 'label', value: g }] }));
  const now = JSON.stringify([l, hide]);
  if (now === shown) return;  // what is being typed stays as it is
  shown = now;
  S.rows(r);
}
async function skipNames(names) {
  const mine = ++typed;
  await app.sleep(800);
  if (mine !== typed || names.trim() === app.store.get('skip', '')) return;
  app.store.set('skip', names.trim());
  return scan();
}
function set(key, value) {
  const [what, i, k] = key.split(':'), f = folders()[+i];
  if (what === 'add') { const p = app.pickFolder(app.pane.path); if (p) return addFolder(p); }
  if (what === 'skip') return skipNames(value);
  if (what === 'kind') return showKind(i);
  if (what === 'drop') return dropFolder(low(f.path));
  if (what === 'back') return bringBack(f.path, f.out[+k]);
  if (what === 'out') {
    const p = app.pickFolder(f.path), key = p && low(p);
    if (!p) return;
    if (key === low(f.path) || !within(key, low(f.path))) return app.toast('Pick a folder inside ' + leaf(bare(f.path)));
    return dropFolder(key);
  }
}
function openSettings() {
  if (!P) openLibrary();
  if (S) return S.front();
  shown = '';
  S = app.panel({ title: 'Library settings', dock: 'middle', icon: '\uE713', rows: [], cell: set, close: () => { S = null; } });
  settingRows();
}
app.command({ title: 'Settings of the library', group: 'Assets', run: openSettings });  // named unlike the panel, which so stays closed after a restart

// ---------- its panel ----------
const show1st = () => { if (!list.seen) list.open(true); };
function openLibrary() {
  if (P && P.seen && list.seen) return P.close();
  if (P) { P.front(); show1st(); P.focus('find'); return; }
  text = '';
  P = app.panel({
    title: 'Library', dock: 'left', icon: ICON, height: 420,
    views: [{ key: 'places', many: false }],
    fields: [{ key: 'again', type: 'button', at: 'right', value: '\uE72C', plain: true }, { key: 'set', type: 'button', at: 'right', value: '\uE713', plain: true }, { key: 'find', at: 'over:places', enter: true, hint: canDescribe() ? 'Search or describe assets' : 'Search assets' }, { key: 'add', type: 'button', at: 'under:places', value: 'Add a folder' }],
    change: (v) => { if (v.find === text) return; text = v.find; show1st(); sift(); },
    cell: (key, value) => {
      if (key === 'find' && value === 'enter') return describe();
      if (key === 'again') return scan();
      if (key === 'set') return openSettings();
      if (key === 'add') { const p = app.pickFolder(app.pane.path); if (p) return addFolder(p); }
    },
    view: (what, view, ids, more) => {
      const id = what === 'pick' || what === 'menu' ? more : ids[0];
      if (!id) return;
      if (id === 'x:') { if (what === 'pick') { like = null; lay(false); } return; }
      if (id === 'd:') { if (what === 'pick') return describe(); return; }
      const v = id.slice(2), isFolder = id[0] === 'f';
      if (what === 'fold') { if (more) unfolded[v] = true; else delete unfolded[v]; keepFolds(); return rows(); }
      if (what === 'pick') { if (isFolder) under = v; else kind = v; show1st(); return sift(); }
      if (what === 'menu' && isFolder && v) return folderMenu(v);
      if (what === 'open' && isFolder && tree[v]) app.pane.go(tree[v].path, { newTab: true });
    },
    close: () => { P = null; if (S) S.close(); stopLooking(); like = null; all = []; tree = {}; kind = under = text = ''; reading = null; for (const k in parts) delete parts[k]; list.close(); follow(); }
  });
  rows();
  const had = list.isOpen;
  show1st();
  if (had) fill().then(null, e => app.log(String(e && e.stack || e)));  // a new tab asks by itself
  follow();
  P.focus('find');
}
app.command({ title: 'Library', key: 'Ctrl+Shift+E', group: 'Assets', run: openLibrary });
app.menu({ label: 'Add to the library', group: 'Asset', when: (items) => items.length > 0 && items.every(i => i.isDir) && items.some(i => !inLibrary(i.path)), run: async (items) => { for (const i of items) await addFolder(i.path); } });
app.on('start', async () => { await app.sleep(1500); if (list.isOpen && !P) openLibrary(); });  // the tab never stays without its panel, such as when addons are loaded again

// ---------- finding look-alikes ----------
// Done by the look command of czkawka, a model that sees what is in a picture. It keeps what the pictures of the library look like, so
// that only new ones take time. The folder "look" beside Tandem holds the program and its model; the README says how to get them.
const LOOK = app.env('TANDEM_LOOK') || app.dataFolder.replace(/\\[^\\]+\\?$/, '') + '\\look', SEER = LOOK + '\\czkawka_cli.exe', MODEL = LOOK + '\\picture.onnx', SEEN = app.dataFolder + '\\look.bin';
const canLook = () => app.exists(SEER) && app.exists(MODEL), canDescribe = () => canLook() && app.exists(LOOK + '\\words.onnx') && app.exists(LOOK + '\\words.txt');
// The picture that shows best what an asset looks like. For a material that is its color: previews made in the same scene look alike
// whatever is in them.
const lookOf = (a) => { const m = a.kind === 'Materials' ? mapsOf(a.files) : {}; return m.color ? m.color.path : a.picture || (a.kind === 'HDRIs' ? a.files[a.files.length - 1].path : a.files[0].path); };
const CLOSEST = 300;
function nearest() {
  const r = [];
  for (const a of all) { const n = like.order[lookOf(a).toLowerCase()]; if (n !== undefined && (!kind || a.kind === kind) && (!under || within(a.files[0].path.toLowerCase(), under))) r.push([n, a]); }
  return r.sort((a, b) => a[0] - b[0]).slice(0, CLOSEST).map(x => x[1]);
}
// Looks at the pictures that are new, and tells whether there were any. Searches wait for the same look instead of starting over.
function lookNew() {
  if (seer) return seer.done;
  const me = seer = { pid: 0 };
  me.done = (async () => {
    const known = {}, wanted = [], file = app.dataFolder + '\\look.txt';
    all.forEach(a => { const p = lookOf(a); if (!known[p]) { known[p] = true; wanted.push(p); } });
    app.writeText(file, wanted.join('\n'));
    let heard = '';
    const r = await app.run([SEER, 'look', 'index', '-m', MODEL, '-i', SEEN, '-l', file], { show: 'hidden', title: 'Library', heard: (t) => {
      heard = (heard + t).slice(-400);
      const id = /pid\t(\d+)/.exec(heard), at = heard.match(/progress\t\d+\t\d+(?=\r?\n)/g);
      if (id && !me.pid) { me.pid = +id[1]; if (seer !== me) end(me); }
      if (!at || seer !== me) return;
      const n = at[at.length - 1].split('\t');
      looking = 'looking at new pictures, ' + number(n[1]) + ' of ' + number(n[2]);
      say();
    } });
    if (seer !== me) return false;  // stopped
    seer = null; looking = '';
    say();
    const done = /done\t(\d+)\t(\d+)\t(\d+)\t(\d+)/.exec(r.output);
    if (!done) throw new Error(r.output.trim().split('\n').pop() || 'It could not look at the pictures');
    return +done[1] > 0 || +done[3] > 0;
  })();
  return me.done;
}
const end = (s) => { if (s.pid) app.exec(['taskkill', '/f', '/pid', s.pid]); };
function stopLooking() { const s = seer; seer = null; looking = ''; if (s) end(s); }
async function askLook(what) {  // ['-p', path of a picture] or ['-w', description]
  const r = await app.exec([SEER, 'look', 'find', '-m', MODEL, '-i', SEEN, '-n', '100000'].concat(what)), order = {};
  if (r.code) throw new Error(r.error.trim().split('\n').pop() || 'The search stopped');
  r.output.split('\n').forEach((l, i) => { const m = /^-?\d\.\d+\t(.+?)\r?$/.exec(l); if (m) order[m[1].toLowerCase()] = i; });
  return order;
}
async function findLike(what, name) {
  if (!folders().length) return app.toast('Add a folder to the library first');
  if (!P) openLibrary(); else { P.front(); show1st(); }
  const mine = like = { name, order: {}, shown: false, words: what[0] === '-w', busy: true }, still = () => P && like === mine;
  text = kind = under = '';
  P.set('find', '');
  sift();
  try {
    for (let i = 0; i < 600 && (reading || !all.length); i++) { await app.sleep(50); if (!still()) return; }
    const show = async () => { const order = await askLook(what); if (still()) { mine.order = order; sift(); } };
    if (app.exists(SEEN)) await show();  // what is known already comes at once
    if (!still()) return;
    mine.busy = !mine.shown;
    say();
    const fresh = await lookNew();
    if (still() && (fresh || !mine.shown)) await show();
  } catch (e) { if (still()) app.toast(String(e && e.message || e)); }
  if (still()) { mine.busy = false; say(); }
}
// What is typed in the search box, as a description instead of words in the names
function describe() {
  const s = String(P && P.values.find || '').trim();
  if (s && canDescribe()) return findLike(['-w', s], '\u201c' + s + '\u201d');
}
// What is selected, as { path of its picture, name }: a tile, or any picture, model or project in a folder
function toFind() {
  const t = tiles(), l = t.length ? t.length === 1 ? t[0].files : [] : app.pane.selected.filter(x => !x.isDir).map(x => x.path);
  if (!l.length || (!t.length && l.length > 1) || !KIND[extOf(l[0])]) return null;
  if (!t.length) return { path: l[0], name: leaf(l[0]) };
  const a = groupFolder(parent(l[0]), l.map(p => ({ path: p, name: leaf(p) })))[0];
  return a && { path: lookOf(a), name: t[0].label || a.name };
}
const findSelected = () => { const f = toFind(); return f ? findLike(['-p', f.path], f.name) : app.toast('Select a picture or an asset first'); };
app.menu({ label: 'Find look-alikes', group: 'Asset', when: () => !!toFind() && canLook(), run: findSelected });
app.command({ title: 'Find look-alikes in the library', group: 'Assets', run: () => canLook() ? findSelected() : app.toast('This needs czkawka and its model in ' + LOOK) });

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
const tiles = () => showing(app.pane) || app.pane.list === list.id ? app.pane.tiles.filter(t => t.files) : [];
app.menu({ label: 'Show its files', group: 'Asset', when: () => { const t = tiles(); return t.length === 1 && t[0].files.length > 1; }, run: () => files(tiles()[0].files) });

// Corrections by hand, remembered by path
const pin = (paths, id) => {
  const pins = app.store.get('pins', {});
  paths.forEach(p => { if (id === null) delete pins[p.toLowerCase()]; else pins[p.toLowerCase()] = id; });
  app.store.set('pins', pins);
  if (P) regroup();
  return app.pane.list === list.id ? undefined : show(app.pane.path, true);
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
