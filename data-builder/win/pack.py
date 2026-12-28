"""The app as one file for Windows: pack.py <start.exe> <folder of the app> <out.exe>; win/start.c has the other half of this layout.
start.exe, every file deflated, the table (name, where, packed, size, crc32), the foot."""
import hashlib, os, struct, sys, zlib
from concurrent.futures import ThreadPoolExecutor
start, folder, out = sys.argv[1:4]
names = sorted(os.path.relpath(os.path.join(d, f), folder).replace(os.sep, "/") for d, _, fs in os.walk(folder) for f in fs)
def read(n):
    with open(os.path.join(folder, n), "rb") as f:
        b = f.read()
    return b, zlib.compress(b, 9)
with ThreadPoolExecutor(8) as pool:
    files = list(pool.map(read, names))
with open(start, "rb") as f:
    head = f.read()
table, at, total, one = b"", len(head) + -len(head) % 16, 0, hashlib.sha1(head)
with open(out, "wb") as f:
    f.write(head.ljust(at, b"\0"))
    for n, (b, z) in zip(names, files):
        name = n.encode()
        assert len(name) < 104, n
        table += struct.pack("<104sQIIII", name, at, len(z), len(b), zlib.crc32(b), 0)
        f.write(z); at += len(z); total += len(b); one.update(name + b)
    f.write(b"\0" * (-at % 16)); at += -at % 16
    f.write(table + struct.pack("<8sQIIQ", b"RXPACK1", at, len(names), struct.unpack("<I", one.digest()[:4])[0], total))
print("%s: %d files, %.0f MB, packed %.0f MB" % (os.path.basename(out), len(names), total / 1e6, os.path.getsize(out) / 1e6))
