"""icon.py <icon.png> <out.ico> <ffmpeg>: the picture in the sizes Windows asks for"""
import struct, subprocess, sys
png, out, ffmpeg = sys.argv[1:4]
sizes, files = (256, 64, 48, 32, 24, 20, 16), []
for z in sizes:
    r = subprocess.run([ffmpeg, "-v", "error", "-i", png, "-vf", "scale=%d:%d:flags=area,format=bgra" % (z, z), "-frames:v", "1"] + (["-f", "image2pipe", "-c:v", "png", "-pix_fmt", "rgba", "-"] if z == 256 else ["-f", "rawvideo", "-"]), stdout=subprocess.PIPE, check=True).stdout
    if z != 256:   # as a bitmap, from the bottom up, with an empty mask
        r = struct.pack("<IiiHHIIiiII", 40, z, 2 * z, 1, 32, 0, 0, 0, 0, 0, 0) + b"".join(r[y * z * 4:(y + 1) * z * 4] for y in range(z - 1, -1, -1)) + b"\0" * ((z + 31) // 32 * 4 * z)
    files.append(r)
at, head = 6 + 16 * len(sizes), struct.pack("<HHH", 0, 1, len(sizes))
for z, r in zip(sizes, files):
    head += struct.pack("<BBBBHHII", z % 256, z % 256, 0, 0, 1, 32, len(r), at); at += len(r)
open(out, "wb").write(head + b"".join(files))
