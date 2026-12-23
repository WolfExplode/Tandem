"""Creates the throwaway folder used by tests/run.js."""
import sys, os, shutil, struct, time, wave, zlib, pathlib
root = pathlib.Path(sys.argv[1])
assert root.name == 'tandem-fixture'
if root.exists(): shutil.rmtree(root)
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
# a made-up Directory Opus setup; its icons are plain squares
import io, zipfile
def sheet(size):  # four across; dark ones above, light ones below
    dark, light = [(200, 0, 0), (0, 200, 0), (0, 0, 200), (200, 200, 0)], [(100, 0, 0), (0, 100, 0), (0, 0, 100), (100, 100, 0)]
    raw = b''.join(b'\0' + b''.join(bytes(c) * size for c in row) for row in (dark, light) for _ in range(size))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size * 4, size * 2, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')
icons = ''.join(f'<icon col="{i + 1}" row="2" name="{n}">\t<dark col="{i + 1}" row="1" /></icon>\n' for i, n in enumerate(('dualdisplay', 'view', 'sortby', 'folder')))
z = io.BytesIO()
with zipfile.ZipFile(z, 'w') as a:
    a.writestr('set.xml', '<?xml version="2.0" encoding="UTF-8"?>\n<iconset name="Test"><set filename="s_22.png" size="small" width="22" height="22"><dpi base="100"><scale factor="150" filename="s_32.PNG" width="32" height="32" /></dpi>\n' + icons + '</set></iconset>')
    for s in (22, 32): a.writestr(f's_{s}.png', sheet(s))
put('Opus/Icons/Test.dis', z.getvalue())
b = lambda label, icon, cmd, at='display="both"', more='': f'<button {at}><label>{label}</label><icon1>{icon}</icon1>{more}<function type="normal">' + ''.join(f'<instruction>{c}</instruction>' for c in cmd) + '</function></button>\n'
put('Opus/Buttons/Mine.dop', ('\ufeff<?xml version="1.0" encoding="UTF-8"?>\n<toolbar><buttons type="menu">'
    + '<button display="both" type="menu"><label>&amp;View</label><icon1>#view</icon1>' + b('x', '#x', ['Set VIEW=List']) + '</button>' + b('Two', '#dualdisplay', ['Set DUAL=Toggle'], 'display="icon" separate="yes"')
    + '<button display="icon" type="menu_button"><icon1>#flat</icon1><function><instruction>@toggle:if Set FLATVIEW=Toggle</instruction></function>' + b('Off', '#x', ['Set FLATVIEW=Off']) + '</button>'
    + '<button display="both" type="menu"><label>Mo&amp;re things</label><icon1>#folder</icon1>' + b('&amp;Undo', '#undo', ['Undo']) + b('Edit it', '#x', ['&quot;/windows\\notepad.exe&quot; {allfilepath$}']) + '</button>'
    + b('Find', '', ['Go QUERYFIELD']) + b('Test_Tool', '/windows/explorer.exe,0', ['Test_Tool'], 'display="icon"') + b('Burn a disc', '#x', ['BurnCD']) + '</buttons></toolbar>').encode())
put('Opus/ConfigFiles/favorites.ofv', ('\ufeff<?xml version="1.0" encoding="UTF-8"?>\n<favorites><folder label="Favorites Bar"><path label="A &amp; B"><dir><pathstring>' + str(root / 'A') + '</pathstring></dir></path><path label="Bin"><dir><pidl>?AAAAFAAfeEDwX2SBUBsQnwgAqgAvlU4AAA==</pidl></dir></path>'
    '<path label="PC"><dir><pidl>?AAAAFAAfUOBP0CDqOmkQotgIACswMJ0AAA==</pidl></dir></path><folder label="In"><path label="B"><dir><pathstring>' + str(root / 'B') + '</pathstring></dir></path></folder></folder></favorites>').encode())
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
