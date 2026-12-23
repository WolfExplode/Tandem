"""Draws the app icon: two overlapping cards. Writes app.ico next to this file."""
import struct, zlib, pathlib
def card(x, y, l, t, r, b, q):
    cx, cy = min(max(x, l + q), r - q), min(max(y, t + q), b - q)
    return l <= x <= r and t <= y <= b and (x - cx) ** 2 + (y - cy) ** 2 <= q * q
def pixel(x, y):
    if card(x, y, .42, .30, .94, .90, .08): return (77, 184, 168, 255)
    if card(x, y, .06, .10, .60, .70, .08): return (232, 236, 240, 255)
    return (0, 0, 0, 0)
def png(n, k=4):
    raw = b''
    for j in range(n):
        raw += b'\0'
        for i in range(n):
            s = [pixel((i + (a + .5) / k) / n, (j + (b + .5) / k) / n) for a in range(k) for b in range(k)]
            al = sum(c[3] for c in s)
            raw += bytes([sum(c[m] * c[3] for c in s) // al if al else 0 for m in range(3)] + [al // len(s)])
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', n, n, 8, 6, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b'')
sizes = [16, 20, 24, 32, 48, 256]
imgs = [png(n) for n in sizes]
off = 6 + 16 * len(sizes)
head = struct.pack('<HHH', 0, 1, len(sizes))
for n, d in zip(sizes, imgs):
    head += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(d), off); off += len(d)
(pathlib.Path(__file__).parent / 'app.ico').write_bytes(head + b''.join(imgs))
