"""Creates the throwaway folder used by tests/run.js."""
import sys, os, shutil, stat, struct, time, wave, zlib, pathlib
root = pathlib.Path(sys.argv[1])
assert root.name == 'tandem-fixture'
def writable(remove, path, error): os.chmod(path, stat.S_IWRITE); remove(path)  # Git makes its files read-only, which stops Windows deleting them
if root.exists(): shutil.rmtree(root, onerror=writable)
now = time.time()
def put(rel, data=b'x', days=0):
    p = root / rel; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(data); os.utime(p, (now - days * 86400,) * 2)
def png(w, h, c):
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress((b'\0' + bytes(c) * w) * h)) + ch(b'IEND', b'')
put('A/file2.txt', b'b' * 2000, 0); put('A/file10.txt', b'c' * 100, 1); put('A/file1.txt', b'a' * 500000, 40); put('A/old.log', b'', 800)
put("A/it's 100% & [odd] \u5fc3\u97f3 \u2b50\U0001f48e.txt", b'odd', 9)
put('A/pic.png', png(320, 200, (80, 160, 220)), 0); put('A/wide.png', png(640, 100, (220, 120, 80)), 9)
put('Tags/\u2b50\U0001f31f\U0001f4a6\U0001f40c\U0001f442\u2693\U0001f4e6\U0001f48e\u2694\ufe0f tags.txt')
put('A/sub/inner.txt', b'z' * 3000); put('A/sub/deep/bottom.txt', b'y' * 7000); put('A/empty/.keep', b'')
for n, s in (('short', 1), ('long', 65)):
    p = root / 'A' / (n + '.wav')
    with wave.open(str(p), 'wb') as w: w.setnchannels(1); w.setsampwidth(1); w.setframerate(4000); w.writeframes(b'\x80' * 4000 * s)
(root / 'B').mkdir()
for i in range(20000): (root / 'Big').mkdir(exist_ok=True) if i == 0 else None; open(root / 'Big' / f'item{i}.dat', 'wb').close()

# Music with things in it that an editor must not lose: custom tags, a play counter, an old-style genre, text at the end.
AUDIO = b'\xff\xfb\x90\x00' + b'\x55' * 413
def id3(ver, frames, pad=0):
    safe = lambda n: bytes((n >> s) & 127 for s in (21, 14, 7, 0))
    body = b''.join(i + (struct.pack('>I', len(d)) if ver == 3 else safe(len(d))) + b'\0\0' + d for i, d in frames) + b'\0' * pad
    return b'ID3' + bytes([ver]) + b'\0\0' + safe(len(body)) + body
custom = [(b'TXXX', b'\0MYTAG\0keep'), (b'UFID', b'http://x\0\1\2\3'), (b'PRIV', b'owner\0\xff\0\xe0data'), (b'POPM', b'someone\0\x80\0\0\0\x07')]
put('Media/one.mp3', id3(3, [(b'TIT2', b'\0Old title'), (b'TPE1', b'\1' + '\u5fc3 Artist'.encode('utf-16')), (b'TCON', b'\0(17)'), (b'TRCK', b'\0' + b'3/12')] + custom) + AUDIO * 40 + b'TAG' + b'Old title'.ljust(125, b'\0'), 30)
put('Media/two.mp3', id3(4, [(b'TIT2', b'\3Two'), (b'TPE1', b'\3A\0B'), (b'TDRC', b'\0' + b'2019-04-05')] + custom, 600) + AUDIO * 40, 20)
v22 = b''.join(i + struct.pack('>I', len(d))[1:] + d for i, d in [(b'TT2', b'\0Ancient'), (b'TP1', b'\1' + '\u5fc3'.encode('utf-16')), (b'TXX', b'\0MYTAG\0keep'), (b'PIC', b'\0PNG\3\0' + png(8, 8, (1, 2, 3)))]) + b'\0' * 30
put('Media/old22.mp3', b'ID3\2\0\0\0\0' + bytes([len(v22) >> 7, len(v22) & 127]) + v22 + AUDIO * 40)
put('Media/bare.mp3', AUDIO * 40, 10)
put('Media/broken.mp3', b'ID3\3\0\0\0\0\1\0' + b'TIT2\0\0\x7f\0\0\0abc' + b'\1' * 200 + AUDIO * 10)
vc = lambda *t: struct.pack('<I', 3) + b'ref' + struct.pack('<I', len(t)) + b''.join(struct.pack('<I', len(x)) + x for x in t)
block = lambda t, d: bytes([t]) + struct.pack('>I', len(d))[1:] + d
put('Media/song.flac', b'fLaC' + block(0, struct.pack('>HH', 4096, 4096) + b'\0' * 6 + bytes.fromhex('0ac442f000000000') + b'\0' * 16) + block(4, vc(b'TITLE=Flac one', b'ARTIST=X', b'ARTIST=Y', b'REPLAYGAIN_TRACK_GAIN=-3 dB')) + block(2, b'APPLdata') + b'\x81\0\0\x10' + b'\0' * 16 + b'\xff\xf8' + b'\x33' * 5000)
for n, s, c in (('a', (400, 300), (92, 140, 190)), ('b', (200, 420), (196, 110, 90)), ('c', (500, 200), (110, 170, 120)), ('d', (300, 300), (150, 110, 180))): put(f'Pics/{n}.png', png(*s, c))
put('Media/cover.png', png(300, 300, (200, 60, 90)))
put('Media/IMG_20210304_050607.png', png(64, 48, (90, 60, 200)), 3); put('Media/notes.txt', b'plain')
if shutil.which('ffmpeg'):
    import subprocess
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc=s=64x48:d=1', '-f', 'lavfi', '-i', 'sine=d=1', '-metadata', 'title=Clip', '-metadata', 'copyright=CC', str(root / 'Media' / 'clip.mp4')])
try:  # a photo that says where it was taken
    from PIL import Image
    im = Image.new('RGB', (80, 60), (40, 120, 90)); e = im.getexif(); e[0x0110] = 'Camera X'; g = e.get_ifd(0x8825); g.update({1: 'N', 2: (51.0, 30.0, 0.0), 3: 'W', 4: (0.0, 7.0, 30.0)}); im.save(root / 'Media' / 'place.jpg', exif=e)
except ImportError: pass
import io, json, zipfile
# an icon set of plain squares
def sheet(size):  # four across; dark ones above, light ones below
    dark, light = [(200, 0, 0), (0, 200, 0), (0, 0, 200), (200, 200, 0)], [(100, 0, 0), (0, 100, 0), (0, 0, 100), (100, 100, 0)]
    raw = b''.join(b'\0' + b''.join(bytes(c) * size for c in row) for row in (dark, light) for _ in range(size))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size * 4, size * 2, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')
names = ('dual', 'view', 'Sort by', 'folder')
for s in (22, 32): put(f'Icons/s_{s}.png', sheet(s))
put('Icons/icons.json', json.dumps({'sheets': [{'file': f's_{s}.png', 'size': s} for s in (22, 32)], 'icons': {n: [i + 1, 2] for i, n in enumerate(names)}, 'dark': {n: [i + 1, 1] for i, n in enumerate(names)}}).encode())
shutil.copytree(root / 'Media', root / 'Look')  # for the pictures, while the tests change the other one
# for the search rules: a PDF whose sentence is broken over two lines, a Word file whose words are split into pieces, and plain text
def pdf(*lines):
    text = b'BT /F1 12 Tf 72 700 Td 14 TL ' + b' '.join(b'(' + l + b") '" for l in lines) + b' ET'
    parts, out, at = [b'<</Type/Catalog/Pages 2 0 R>>', b'<</Type/Pages/Kids[3 0 R]/Count 1>>', b'<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>>>', b'<</Length %d>>stream\n' % len(text) + text + b'\nendstream', b'<</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>>'], b'%PDF-1.4\n', []
    for i, x in enumerate(parts): at.append(len(out)); out += b'%d 0 obj\n' % (i + 1) + x + b'\nendobj\n'
    return out + b'xref\n0 6\n0000000000 65535 f \n' + b''.join(b'%010d 00000 n \n' % a for a in at) + b'trailer<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF' % len(out)
def docx(xml):
    z = io.BytesIO()
    with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED) as a:
        a.writestr('[Content_Types].xml', '<?xml version="1.0" encoding="UTF-8"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/></Types>')
        a.writestr('_rels/.rels', '<?xml version="1.0" encoding="UTF-8"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="r1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/></Relationships>')
        a.writestr('word/document.xml', '<?xml version="1.0" encoding="UTF-8"?><w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:body>' + xml + '</w:body></w:document>')
    return z.getvalue()
put('Find/paper.pdf', pdf(b'Here we compare our algorithm with the', b'existing state of the art algorithm.'))
put('Find/letter.docx', docx('<w:p><w:r><w:t xml:space="preserve">We com</w:t></w:r><w:r><w:t>pare our algorithm &amp; others</w:t></w:r></w:p><w:p><w:r><w:t>Second line</w:t></w:r></w:p>'), 3)
put('Find/broken.docx', b'not really a Word file')
put('Find/notes.txt', 'compare our\r\n  algorithm, caf\u00e9 cat concatenate'.encode(), 10); put('Find/utf16.txt', 'compare our algorithm'.encode('utf-16'), 400)
put('Find/sub/song.mp3', AUDIO * 40, 40); put('Find/sub/big.bin', b'q' * 3000000, 2); put('Find/sub/deep/last.txt', b'cat', 1); (root / 'Find' / 'hollow').mkdir()
# Text files in every form a preview has to read, and some that only look like text
code = b''.join(b'// line %d\nfunction f%d() {\n\treturn %d;\n}\n' % (i, i, i) for i in range(400))
put('Texts/code.js', code); put('Texts/few.json', b'{ "a": 1 }'); put('Texts/prose.md', b'# Title\n\n' + b'A long paragraph that has to wrap to be readable. ' * 30)
put('Texts/utf16.txt', 'Wide \u5fc3\u97f3 text\r\nsecond'.encode('utf-16')); put('Texts/utf8.txt', '\u5fc3\u97f3 '.encode() * 3000); put('Texts/ansi.txt', b'caf\xe9 na\xefve\r\n' * 5)
put('Texts/empty.txt', b''); put('Texts/binary.dat', bytes(range(256)) * 20); put('Texts/link.url', b'[InternetShortcut]\r\nURL=https://example.com/\r\n'); put('Texts/pic.png', png(320, 200, (80, 160, 220)))
# 3D assets as they are really named, by several makers. Only the pictures are real.
tone = lambda *c: png(64, 64, c)
for n, c in (('basecolor', (150, 90, 60)), ('normal', (128, 128, 255)), ('roughness', (170, 170, 170)), ('metallic', (10, 10, 10))): put(f'Assets/Rusty_Metal_{n}.png', tone(*c))
for k in (1, 2): [put(f'Assets/Bricks/Bricks076_{k}K-JPG_{n}.jpg', tone(*c)) for n, c in (('Color', (160, 70, 50)), ('NormalGL', (128, 128, 255)), ('NormalDX', (128, 120, 255)), ('AmbientOcclusion', (230, 230, 230)))]
put('Assets/Bricks/Bricks076.png', tone(200, 80, 60)); put('Assets/Bricks/TilesFish_COL_1K_METALNESS.png', tone(60, 90, 140)); put('Assets/Bricks/TilesFish_NRM_1K_METALNESS.png', tone(128, 128, 255))
for n in ('normal', 'emission'): put(f'Assets/Lamp/{n}.png', tone(90, 90, 200))
for k in (1, 4): put(f'Assets/Scratches/ultufiac_{k}K_Roughness.jpg', tone(90, 90, 90))
put('Assets/Scratches/ultufiac_Preview.png', tone(120, 120, 120)); put('Assets/Scratches/lonely_Roughness.jpg', tone(70, 70, 70))
put('Assets/Models/chair.obj', b'v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n'); put('Assets/Models/chair.mtl', b'newmtl a\n'); put('Assets/Models/chair.fbx', b'x'); put('Assets/Models/chair_preview.png', tone(100, 140, 100)); put('Assets/Models/scene.blend', b'BLENDER')
for k in (2, 8): put(f'Assets/Sky/lounge_{k}k.hdr', b'#?RADIANCE\n')
for i in range(20): put(f'Assets/Rain/rain.{i + 1100}.exr', b'v/1\x01')
for n in ('normal', 'emission', 'masks', 'decal'): put(f'Assets/Decals/007/{n}.png', tone(100, 60, 160))
for w, c in (('Wood/Oak', (150, 110, 70)), ('Wood/Pine', (190, 150, 100)), ('Brick/Brick', (160, 70, 50))): put(f'Library/Textures/{w}_2K_Color.png', tone(*c)); put(f'Library/Textures/{w}_2K_Normal.png', tone(128, 128, 255))
# Materials: one that repeats, one that is a sheet of parts, and one with its maps in the channels of a picture
sheet = Image.new('RGB', (64, 64), (0, 0, 0)); sheet.paste((200, 60, 40), (8, 8, 30, 56)); sheet.paste((60, 60, 200), (36, 20, 60, 40)); b = io.BytesIO(); sheet.save(b, 'png'); put('Balls/Sheet_Color.png', b.getvalue())
put('Balls/Sheet_Normal.png', tone(128, 128, 255)); put('Balls/Plain_Color.png', tone(40, 160, 60)); put('Balls/Plain_Normal.png', tone(128, 128, 255)); put('Balls/Steel_Color.png', tone(180, 180, 180)); put('Balls/Steel_ORM.png', tone(255, 60, 255)); put('Balls/Shape_Normal.png', tone(128, 128, 255)); put('Balls/Shape_Roughness.png', tone(200, 200, 200)); put('Balls/thing.abc', b'not a model')
# Boxes with a material each: one named after a set of textures, one that names a picture that has moved, one without any
box = 'mtllib %s.mtl\n' + ''.join(f'v {x} {y} {z}\n' for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)) + 'vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nusemtl %s\n' + ''.join('f ' + ' '.join(f'{v}/{i + 1}' for i, v in enumerate(q)) + '\n' for q in ((1, 2, 4, 3), (5, 7, 8, 6), (1, 5, 6, 2), (3, 4, 8, 7), (1, 3, 7, 5), (2, 6, 8, 4)))
for n, m, more in ('crate', 'M_Crate', ''), ('barrel', 'other', 'map_Kd C:/gone/barrel wood.png\n'), ('plain', 'nothing', ''):
    put(f'View/{n}.obj', (box % (n, m)).encode()); put(f'View/{n}.mtl', f'newmtl {m}\nKd 0.8 0.8 0.8\n{more}'.encode())
put('View/textures/Crate_BaseColor.png', tone(30, 170, 50)); put('View/textures/Crate_Roughness.png', tone(200, 200, 200)); put('View/textures/Crate_Normal_DirectX.png', tone(128, 128, 255)); put('View/textures/barrel wood.png', tone(190, 40, 30)); put('View/zz.txt', b'text')
# Skies of one color with a brighter side, as plain pixels: red, green, blue and an exponent
def sky(c, w=64, h=32): return f'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {h} +X {w}\n'.encode() + b''.join(bytes((*c, 130 if w // 4 < x < w // 2 else 127)) for y in range(h) for x in range(w))
put('View/skies/Red_1k.hdr', sky((220, 20, 20))); put('View/skies/Blue_1k.hdr', sky((20, 20, 220)))
# Three kinds of patterns, each in a few colors, to be told apart by their look
from PIL import ImageDraw
def drawn(kind, c, n):
    im = Image.new('RGB', (256, 256), (225, 220, 210)); d = ImageDraw.Draw(im)
    for i in range(0, 256, 32):
        for j in range(0, 256, 32):
            if kind == 'dots': d.ellipse((i + 4 + n, j + 4, i + 24 + n, j + 24), fill=c)
            elif kind == 'stripes': d.rectangle((i + n, 0, i + 12 + n, 256), fill=c)
            else: d.line((i, j, 256 - j, 256 - i + n * 9), fill=c, width=2)
    b = io.BytesIO(); im.save(b, 'png'); return b.getvalue()
for k in ('dots', 'stripes', 'lines'):
    for n, c in enumerate(((170, 40, 40), (40, 90, 170), (50, 130, 60))): put(f'Alike/{k[0]}/{"abc"[n]}{k}/thing {k} {n}.png', drawn(k, c, n * 2))
put('Alike/m/Cloth_Color.png', drawn('stripes', (120, 60, 130), 5)); put('Alike/m/Cloth_Normal.png', tone(128, 128, 255)); put('Elsewhere/new.png', drawn('dots', (200, 140, 30), 3)); put('Elsewhere/notes.txt', b'text')
put('Library/Models/chair.obj', b'v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n'); put('Library/sky.hdr', b'#?RADIANCE\n')
shutil.copytree(os.path.join(root, 'Library'), os.path.join(root, 'LibraryKept'))  # for session.js, as library.js changes files in the other
put('Assets/Decals/007/decal.blend', b'BLENDER'); put('Assets/.alg_meta/x_normal.png', b'-'); put('Assets/.alg_meta/x_basecolor.png', b'-')
put('Assets/photo.jpg', tone(30, 120, 200)); put('Assets/readme.txt', b'no')
# for findpicture.js: scenes full of corners, and cut-outs of them at another size
import random
def scene(seed):
    r = random.Random(seed); im = Image.new('RGB', (900, 600), (128, 128, 128)); d = ImageDraw.Draw(im)
    for _ in range(260):
        x, y = r.randrange(860), r.randrange(560); d.rectangle((x, y, x + r.randrange(12, 100), y + r.randrange(12, 100)), fill=tuple(r.randrange(256) for _ in range(3)))
    return im
def saved(im): b = io.BytesIO(); im.save(b, 'png', compress_level=0); return b.getvalue()
for n in range(6): put(f'Scenes/{"ab"[n % 2]}/scene {n}.png', saved(scene(n)))
put('Scenes/private/scene 6.png', saved(scene(6)))
for n in (3, 6, 9): put(f'Cuts/cut {n}.png', saved(scene(n).crop((430, 150, 730, 390)).resize((210, 168))))
