"""Reads the files meta.js edited without any of Tandem's or Windows' code, to see that nothing was lost."""
import sys, struct, pathlib, shutil, subprocess
d = pathlib.Path(sys.argv[1]) / 'Edited'; src = pathlib.Path(sys.argv[1]) / 'Media'; bad = 0
def ok(n, c, got=''):
    global bad; bad += not c; print(('ok    ' if c else 'FAIL  ') + n + ('' if c else f'   got: {got!r}'))
def id3(p):
    b = p.read_bytes(); v = b[3]; safe = lambda s: s[0] << 21 | s[1] << 14 | s[2] << 7 | s[3]; n = safe(b[6:10]); at = 10; f = []
    while at < 10 + n and b[at]:
        z = struct.unpack('>I', b[at+4:at+8])[0] if v == 3 else safe(b[at+4:at+8]); f.append((b[at:at+4].decode(), b[at+10:at+10+z])); at += 10 + z
    return v, f, b[10+n:]
AUDIO = b'\xff\xfb\x90\x00' + b'\x55' * 413
for name, ver, tail in (('one.mp3', 3, 128), ('two.mp3', 4, 0), ('bare.mp3', 3, 0)):
    v, f, rest = id3(d / name); ids = [i for i, _ in f]
    ok(name + ': version and sound untouched', v == ver and rest[:len(rest)-tail] == AUDIO * 40, (v, len(rest)))
    ok(name + ': no frame twice', len({x for x in ids if x[0] == 'T' and x != 'TXXX'}) == len([x for x in ids if x[0] == 'T' and x != 'TXXX']), ids)
    if name != 'bare.mp3':
        ok(name + ': custom tags kept', ('TXXX', b'\0MYTAG\0keep') in f and ('UFID', b'http://x\0\1\2\3') in f and ('PRIV', b'owner\0\xff\0\xe0data') in f, f)
        ok(name + ': play count kept', [x[-1] for i, x in f if i == 'POPM'] == [7], f)
v, f, rest = id3(d / 'one.mp3'); f = dict(f)
ok('title is UTF-16 in v2.3', f['TIT2'] == b'\1\xff\xfe' + 'New \u2603 title'.encode('utf-16-le'), f['TIT2'])
ok('cover inside', f['APIC'].startswith(b'\0image/png\0\3\0\x89PNG') and f['APIC'].endswith((src / 'cover.png').read_bytes()))
ok('short tag at the end updated', rest[-128:][:3] == b'TAG' and rest[-128:][33:].startswith(b'? Artist') and rest[-128:][93:97] == b'1999', rest[-128:])
f = dict(id3(d / 'two.mp3')[1]); ok('several artists in v2.4', f['TPE1'] == b'\0C\0D', f['TPE1'])
v, f, rest = id3(d / 'old22.mp3'); f = dict(f); ok('v2.2 becomes v2.3 with everything in it', v == 3 and rest == AUDIO * 40 and f['TIT2'] == b'\0Ancient' and f['TALB'] == b'\0Kept' and f['TXXX'] == b'\0MYTAG\0keep' and f['APIC'][:13] == b'\0image/png\0\3\0' and f['APIC'][13:17] == b'\x89PNG', (v, f))
ok('damaged file untouched', (d / 'broken.mp3').read_bytes() == (src / 'broken.mp3').read_bytes())
b = (d / 'song.flac').read_bytes(); at = 4; kinds = []
while True:
    t, z = b[at], struct.unpack('>I', b'\0' + b[at+1:at+4])[0]; kinds.append((t & 127, b[at+4:at+4+z])); at += 4 + z
    if t & 128: break
ok('FLAC: sound untouched', b[at:] == b'\xff\xf8' + b'\x33' * 5000); k = dict(kinds)
ok('FLAC: other parts kept', kinds[0][0] == 0 and k[2] == b'APPLdata' and b'REPLAYGAIN_TRACK_GAIN=-3 dB' in k[4] and b'GENRE=Soul' in k[4] and 'TITLE=Flac \u2603'.encode() in k[4] and k[6].endswith((src / 'cover.png').read_bytes()), k[4])
if (d / 'clip.mp4').exists():
    md5 = lambda p: subprocess.run(['ffmpeg', '-v', 'error', '-i', str(p), '-map', '0:v:0', '-map', '0:a', '-f', 'md5', '-'], capture_output=True, text=True)
    a, c = md5(src / 'clip.mp4'), md5(d / 'clip.mp4'); ok('MP4: picture and sound untouched', a.stdout == c.stdout and a.stdout and not c.stderr, (a, c))
    t = subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'format_tags', str(d / 'clip.mp4')], capture_output=True, text=True).stdout; ok('MP4: tags', 'title=Movie' in t and 'copyright=CC' in t, t)
try:
    from PIL import Image
    x = Image.open(d / 'photo.jpg'); x.load(); e = x.getexif().get_ifd(0x8769); ok('JPEG: date taken is local time', e.get(0x9003) == '2020:03:04 07:06:07', dict(e))
    ok('JPEG: picture untouched', x.size == (300, 300) and x.tobytes() == Image.open(src / 'photo.jpg').convert('RGB').tobytes())
    if (d / 'place.jpg').exists(): g = Image.open(d / 'place.jpg').getexif(); ok('JPEG: location really gone', not {2, 4} & set(g.get_ifd(0x8825)) and g.get(0x0110) == 'Camera X', dict(g.get_ifd(0x8825)))
except ImportError: pass
print(f'{bad} FAILED' if bad else 'all passed')
