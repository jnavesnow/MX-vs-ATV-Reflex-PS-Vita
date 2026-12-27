#!/usr/bin/env python3
"""Copy the rxcore sources into a build folder and apply the Vita edits to the copy. The originals are never written.

usage: patch_sources.py <OpenReflex core dir> <output dir>
Every edit states how many matches it expects, so an upstream change fails the build instead of being skipped silently.
"""
import re
import shutil
import sys
from pathlib import Path

src, out = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
if out == src or src in out.parents:
    sys.exit("patch_sources: the output folder must be outside the original tree")
if out.exists():
    shutil.rmtree(out)
for d in ("src", "game", "api", "include", "data"):
    shutil.copytree(src / d, out / d)


def sub(path, pattern, repl, count, flags=0):
    p = out / path
    text, n = re.subn(pattern, repl, p.read_text(encoding="utf-8", errors="surrogateescape"), flags=flags)
    if n != count:
        sys.exit(f"patch_sources: {path}: expected {count} match(es) of {pattern!r}, found {n}")
    p.write_text(text, encoding="utf-8", errors="surrogateescape")


def lit(path, old, new, count=1):
    sub(path, re.escape(old), lambda _: new, count)


# -- segmented arena -----------------------------------------------------------------------------------------------------
lit("src/rx_mem.h", "extern uint8_t* rx_base;", '#include "rx_vita_mem.h"\nextern uint8_t* rx_base;')
lit("src/rx_mem.h", "memcpy(&v, rx_base + a,", "memcpy(&v, rx_host(a),", 3)
lit("src/rx_mem.h", "memcpy(rx_base + a,", "memcpy(rx_host(a),", 3)
lit("src/rx_mem.h", "return rx_base[a];", "return *rx_host(a);")
lit("src/rx_mem.h", "rx_base[a] = v;", "*rx_host(a) = v;")
lit("src/rx_mem.h", "memmove(rx_base + d, rx_base + s, n)", "memmove(rx_host(d), rx_host(s), n)")

# the mmap implementation is replaced by compat/rx_vita_mem.c
lit("src/rx_mem.c", "#include <sys/mman.h>\n", "")
sub("src/rx_mem.c", r"int rx_mem_init\(void\) \{.*?(?=/\* RX_BACKTRACE)", "", 1, re.S)

# every other direct use of the arena pointer: rx_base + X  ->  rx_host(X)
OPERAND = r"rx_base ?\+ ?([A-Za-z_]\w*(?:\[[^\]]*\])?(?:(?:->|\.)\w+)*)"
for path, count in (("src/rx_d3d.c", 6), ("src/rx_image.c", 2), ("src/rx_heap.c", 2), ("game/fx_deform.c", 2),
                    ("api/rx_session.c", 1), ("api/water_session.inc", 2)):
    sub(path, OPERAND, r"rx_host(\1)", count)

lit("src/rx_heap.c", "#define HEAP_HI 0x70000000u", "#define HEAP_HI RX_VITA_HEAP_HI")

# -- 128-bit integers (not available on 32-bit ARM) -----------------------------------------------------------------------
lit("src/f80/f80.cpp", "typedef unsigned __int128 u128;", '} }\n#include "rx_u128.hpp"\nnamespace rxf80 { namespace {\ntypedef rx_u128 u128;')

lit("game/crt_math.c", "    unsigned __int128 r = x.mant % y.mant;\n", "    uint64_t r = x.mant % y.mant;\n")
sub("game/crt_math.c", r"    for \(int64_t rem = d; rem > 0;\) \{.*?\n    \}\n", "    r = rx_shift_mod(r, d, y.mant);\n", 1, re.S)
lit("game/crt_math.c", "int p = 127; while (!((r >> p) & 1)) p--;", "int p = 63; while (!((r >> p) & 1)) p--;")

sub("game/crt_printf.c", r"        unsigned __int128 x = .*?sd12\(&v, 8, \(uint32_t\)\(x >> 64\)\);\n",
    "        uint32_t x[3] = {d12(&v, 0), d12(&v, 4), d12(&v, 8)};\n"
    "        rx_mul10_96(x);\n"
    "        sd12(&v, 0, x[0]); sd12(&v, 4, x[1]); sd12(&v, 8, x[2]);\n", 1, re.S)
for path in ("game/crt_math.c", "game/crt_printf.c"):
    p = out / path
    p.write_text('#include "rx_int_shims.h"\n' + p.read_text(encoding="utf-8", errors="surrogateescape"),
                 encoding="utf-8", errors="surrogateescape")

# -- texture pixels only a renderer needs are not stored ------------------------------------------------------------------
lit("src/rx_d3d.c", "SU32(e, L_BITS, rx_heap_alloc(bytes > 16 ? bytes : 16, 16));",
    "SU32(e, L_BITS, rx_vita_skip_pixels ? RX_VITA_NO_PIXELS : rx_heap_alloc(bytes > 16 ? bytes : 16, 16));")
TEX = "game/build_render_asset_texture.c"
lit(TEX, "        rx_stream_read(s, dst, row);\n",
    "        if (dst >= RX_VITA_NO_PIXELS && dst < RX_VITA_NO_PIXELS_END) s->pos += row < s->size - s->pos ? row : s->size - s->pos;\n"
    "        else rx_stream_read(s, dst, row);\n")
lit(TEX, "        if (!strcmp(nm, \"PX_LA_Bink_MAIN\")) cls = 1;\n",
    "        if (!strcmp(nm, \"PX_LA_Bink_MAIN\")) cls = 1;\n"
    "        rx_vita_skip_pixels = cls == 0 && !rx_vita_keep_pixels(nm);\n")
lit(TEX, "    if ((flags & 9) == 0) {                                  /* the levels' rows */\n",
    "    rx_vita_skip_pixels = 0;\n"
    "    if ((flags & 9) == 0) {                                  /* the levels' rows */\n")

# ... and not even unpacked, nor the films of the tracks' big screens, which nothing here shows yet: their sizes are at the front, so the file's first 64 KB chunk is read and the rest left (a 32 MB one did not fit in memory)
lit("game/build_asset.c", "        if (fmt_install_read(in, fa, &b) != 0) {\n",
    "        { extern _Thread_local int fmt_head_only; extern int rx_vita_keep_pixels(const char*); fmt_head_only = !strcmp(fa->type, \"bink\") || !strcmp(fa->type, \"texture\") && !rx_vita_keep_pixels(fa->name); }\n"
    "        const int read_failed = fmt_install_read(in, fa, &b) != 0; { extern _Thread_local int fmt_head_only; fmt_head_only = 0; }\n"
    "        if (read_failed) {\n")
lit("src/fmt_db.c", "int fmt_db_read(const fmt_vfs* vfs, const fmt_asset* a, fmt_buf* out)\n{\n", "_Thread_local int fmt_head_only; /* of this thread: the display reads its pictures on another */\nint fmt_db_read(const fmt_vfs* vfs, const fmt_asset* a, fmt_buf* out)\n{\n")
lit("src/fmt_db.c", "    uint8_t* raw = (uint8_t*)fmt_alloc(a->size);\n    if (!raw) return -1;\n",
    "    if (fmt_head_only && a->size > 70000) {\n"
    "        uint8_t* h = (uint8_t*)fmt_alloc(70000);\n        if (!h) return -1;\n"
    "        if (fmt_vfs_read_at(vfs, fi, a->offset, h, 70000) < 0) { free(h); return -1; }\n"
    "        if (!a->lzx) { out->data = h; out->size = 65536; return 0; }\n"
    "        const uint32_t end = 12 + ((uint32_t)h[8] | (uint32_t)h[9] << 8 | (uint32_t)h[10] << 16 | (uint32_t)h[11] << 24); /* the first chunk's */\n"
    "        if (end <= 70000) { for (int i = 0; i < 4; i++) h[i] = (uint8_t)(end >> (8 * i)); const int rc = fmt_xmem_resource(h, end, MAX_RESOURCE, out); free(h); return rc; }\n"
    "        free(h);\n    }\n"
    "    uint8_t* raw = (uint8_t*)rx_vita_big(a->size);\n    if (!raw) return -1;\n")
# a resource being unpacked takes up to 30 MB for a moment (the ground's height picture): from the far end of the game's own heap where there is room (rx_vita_big)
lit("src/fmt_db.c", "    if (fmt_vfs_read_at(vfs, fi, a->offset, raw, a->size) < 0) { free(raw); return -1; }\n", "    if (fmt_vfs_read_at(vfs, fi, a->offset, raw, a->size) < 0) { rx_vita_big_free(raw); return -1; }\n")
lit("src/fmt_db.c", "    int rc = fmt_xmem_resource(raw, a->size, MAX_RESOURCE, out);\n    free(raw);\n", "    int rc = fmt_xmem_resource(raw, a->size, MAX_RESOURCE, out);\n    rx_vita_big_free(raw);\n")
lit("src/fmt_lzx.c", "uint8_t* n = (uint8_t*)fmt_realloc(res, ncap);", "uint8_t* n = (uint8_t*)rx_vita_big_grow(res, len, ncap);")
lit("src/fmt_lzx.c", "    fmt_lzx_free(z); free(stream); free(res);", "    fmt_lzx_free(z); free(stream); rx_vita_big_free(res);")
lit("src/fmt_common.c", "    free(b->data);\n    b->data = NULL;", "    rx_vita_big_free(b->data);\n    b->data = NULL;")
for f in ("src/fmt_db.c", "src/fmt_lzx.c", "src/fmt_common.c"): sub(f, r"\A", lambda _: '#include "rx_vita_big.h"\n', 1)
lit("src/rx_heap.c", "static rx_addr g_top = HEAP_LO;", '#include "rx_vita_big.h"\nstatic rx_addr g_top = HEAP_LO;\nuint32_t rx_heap_top(void) { return g_top; }')
lit("src/rx_heap.c", "    if ((uint64_t)a + size > HEAP_HI) {", "    if ((uint64_t)a + size > HEAP_HI - rx_vita_lent) {")
lit("src/rx_heap.c", "        if ((uint64_t)a + new_size > HEAP_HI) return 0;", "        if ((uint64_t)a + new_size > HEAP_HI - rx_vita_lent) return 0;")

# -- slim copies of the game's packages (tools/slim.c): the same files without the textures' pixels. "RXSLIM1\0", u64 size of the original, u32 ranges, u32 0,
# ranges x {u64 where in the original, u32 length, u32 where here / 16}; what lies between them reads as zeros ----------
V = "src/fmt_vfs.c"
# a real Vita lets a program have about 64 files open; two cores with 32 each, the packs and the sounds came to more, and what could not be opened was taken for missing
lit(V, "#define FMT_VFS_HANDLES 32\n", "#define FMT_VFS_HANDLES 8\n")
lit(V, "        fmt_file f = open_file(full);\n        free(full);\n", """        fmt_file f = open_file(full);
        if (f == FMT_BAD_FILE) { /* too many open: what nobody reads at the moment goes, then again */
            for (int i = 0; i < FMT_VFS_HANDLES; i++) if (v->slots[i].entry >= 0 && !v->slots[i].users) { close_file(v->slots[i].file); v->slots[i].entry = -1; victim = &v->slots[i]; }
            f = open_file(full);
        }
        free(full);
""")
lit(V, "int arc, arc_index; int mounted; } vfs_entry;", "int arc, arc_index; int mounted; struct slim* slim; } vfs_entry;\n"
    "typedef struct { uint64_t off; uint32_t len, at; } slim_range;\ntypedef struct slim { slim_range* r; uint32_t n; } slim;")
lit(V, "    e->arc = -1; e->arc_index = -1; e->mounted = 0;\n    l->n++;\n", "    e->arc = -1; e->arc_index = -1; e->mounted = 0; e->slim = NULL;\n    l->n++;\n")
lit(V, "        else if (S_ISREG(st.st_mode) && list_add(out, sub, (uint64_t)st.st_size) < 0) { rc = -1; break; }\n",
    "        else if (S_ISREG(st.st_mode)) {\n"
    "            uint32_t h[6] = {0}; uint64_t size = (uint64_t)st.st_size; const size_t ln = strlen(sub); slim* sl = NULL;\n"
    "            if (ln > 8 && !strcmp(sub + ln - 8, \".package\")) { fmt_file f = open_file(full); if (f != FMT_BAD_FILE) { if (!pread_all(f, 0, h, sizeof h) && !memcmp(h, \"RXSLIM1\", 8)) { size = h[2] | (uint64_t)h[3] << 32; sl = (slim*)calloc(1, sizeof *sl); if (sl) sl->n = h[4]; } close_file(f); } }\n"
    "            if (list_add(out, sub, size) < 0) { rc = -1; break; }\n"
    "            out->a[out->n - 1].slim = sl;\n        }\n")
lit(V, "int fmt_vfs_read_at(const fmt_vfs* cv, int index, uint64_t offset, void* dst, size_t n)\n{\n", """static int slim_read(fmt_vfs* v, int index, fmt_file f, uint64_t off, void* dst, size_t n)
{
    slim* s = v->files[index].slim;
    if (!s) return pread_all(f, off, dst, n);
    fmt_mutex_lock(&v->lock);
    if (!s->r) { slim_range* r = (slim_range*)fmt_alloc(s->n * sizeof *r); if (r && pread_all(f, 24, r, s->n * sizeof *r) < 0) { free(r); r = NULL; } s->r = r; }
    fmt_mutex_unlock(&v->lock);
    if (!s->r) return -1;
    memset(dst, 0, n);
    uint32_t lo = 0, hi = s->n; /* the first range that ends after off */
    while (lo < hi) { const uint32_t m = (lo + hi) / 2; if (s->r[m].off + s->r[m].len <= off) lo = m + 1; else hi = m; }
    for (; lo < s->n && s->r[lo].off < off + n; lo++) {
        const uint64_t a = s->r[lo].off > off ? s->r[lo].off : off, e = s->r[lo].off + s->r[lo].len, b = e < off + n ? e : off + n;
        if (pread_all(f, (uint64_t)s->r[lo].at * 16 + (a - s->r[lo].off), (uint8_t*)dst + (a - off), (size_t)(b - a)) < 0) return -1;
    }
    return 0;
}

int fmt_vfs_read_at(const fmt_vfs* cv, int index, uint64_t offset, void* dst, size_t n)
{
""")
lit(V, "pread_all(f, offset, dst, n);", "slim_read(v, index, f, offset, dst, n);", 2)

# -- x87 division: both mantissas are normalized, so divide in 32-bit digits instead of bit by bit ---------------------
lit("src/f80/f80.cpp",
    "  u128 N = (u128)ma << 63;\n  u128 q1 = N / mb;\n  uint64_t r1 = (uint64_t)(N % mb);\n  u128 N2 = (u128)r1 << 32;\n"
    "  u128 q2 = N2 / mb;\n  uint64_t r2 = (uint64_t)(N2 % mb);\n  Q = (q1 << 32) | q2;\n",
    "  uint64_t r1, r2;\n  const uint64_t q1 = rx_divlu_norm(ma >> 1, ma << 63, mb, r1);\n"
    "  const uint64_t q2 = rx_divlu_norm(r1 >> 32, r1 << 32, mb, r2);\n  Q = ((u128)q1 << 32) | (u128)q2;\n")

# -- particle effects (dust, dirt spray) are only visual and a large part of the frame: not simulated -----------------
lit("game/fx_particle.c", "void rx_fx_particle_entity_update_managers(rx_addr ent, float dt) {\n",
    "void rx_fx_particle_entity_update_managers(rx_addr ent, float dt) {\n"
    "#ifndef RX_VITA_PARTICLES\n    (void)ent; (void)dt;\n    return;\n#endif\n")

# -- session fault guard: no POSIX signals on the Vita ---------------------------------------------------------------------
lit("api/rx_session.c", "#else\nstatic _Thread_local sigjmp_buf* t_guard_env;",
    '#elif defined(__vita__)\n#include "rx_vita_guard.inc"\n#else\nstatic _Thread_local sigjmp_buf* t_guard_env;')

# -- a packed resource says how large each piece becomes: its buffer is made once at that size, not doubled up to it -----------
lit("src/fmt_lzx.c", "    size_t p = 4;\n    while (p < limit) {\n        if (p + 8 > limit) { fmt_fail(\"xmem: truncated chunk header\");",
    "    size_t p = 4;\n    {\n        size_t all = 0;\n        for (size_t q = 4; q + 8 <= limit;) {\n"
    "            const uint32_t c = fmt_u32(data + q), k = fmt_u32(data + q + 4);\n            if (!c || c > 65536 || !k || k > limit - q - 8) { all = 0; break; }\n"
    "            all += c; q += 8 + (size_t)k;\n        }\n"
    "        if (all && all <= max_out) { res = (uint8_t*)rx_vita_big(all); if (!res) goto fail; cap = all; }\n    }\n"
    "    while (p < limit) {\n        if (p + 8 > limit) { fmt_fail(\"xmem: truncated chunk header\");")

# -- no forest here: its thousands of trees are not in the picture, so their trunks must not be solid either ---------------------
lit("game/build_scene_forest.c", "void rx_physics_world_install_forest(rx_addr world) {\n",
    "int rx_vita_forest; /* 1: a replay from before test 20, whose ride met the trunks */\nvoid rx_physics_world_install_forest(rx_addr world) {\n    if (!rx_vita_forest) return;\n")

print("patch_sources: ok")
