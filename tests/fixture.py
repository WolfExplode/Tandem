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
