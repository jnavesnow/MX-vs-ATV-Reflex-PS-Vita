"""What a PC can do faster with the very same results, for the data builder's programs: speed.py <gen> <out>. Every number comes out bit for bit as before."""
import os, sys
gen, out = sys.argv[1:3]; here = os.path.dirname(os.path.abspath(__file__)) + "/../.."
def read(p):
    with open(p, encoding="utf-8") as f: return f.read()
def sub(s, a, b):
    assert s.count(a) == 1, (s.count(a), a); return s.replace(a, b)
# a sixth of a race is the two sines of each turn between two poses: both at once, each in its own lane
s = read(gen + "/game/phys_math.c")
s = sub(s, "rx_v4 phys_vec4_sin(rx_v4 x) {\n    for (int i = 0; i < 4; i++) x.v[i] = sin_lane(x.v[i]);\n    return x;\n}\n", """#include <emmintrin.h>
/* sin_lane, four times. Small angles take fewer of the eleven terms: one below a 2^26th of the sum so far cannot change it, nor can those after it. They were slow as
 * well: y^23 of a small angle is a denormal number. Compared with sin_lane for every one of the 2^32 floats */
static inline __m128 sin_lanes(__m128 x) {
    const __m128 q = _mm_mul_ps(_mm_set1_ps(rx_bf(K_INV_2PI)), x);
    const __m128 fits = _mm_castsi128_ps(_mm_cmpgt_epi32(_mm_set1_epi32(0x4b000000), _mm_and_si128(_mm_castps_si128(q), _mm_set1_epi32(0x7fffffff))));
    const __m128 turns = _mm_or_ps(_mm_and_ps(fits, _mm_cvtepi32_ps(_mm_cvtps_epi32(q))), _mm_andnot_ps(fits, q));
    const __m128 y = _mm_sub_ps(x, _mm_mul_ps(turns, _mm_set1_ps(rx_bf(K_2PI)))), y2 = _mm_mul_ps(y, y); __m128 p = _mm_mul_ps(y2, y), acc = _mm_add_ps(_mm_mul_ps(_mm_set1_ps(rx_bf(k_sin_coeff[0])), p), y);
    #define TERM(k) p = _mm_mul_ps(p, y2); acc = _mm_add_ps(_mm_mul_ps(_mm_set1_ps(rx_bf(k_sin_coeff[k])), p), acc);
    TERM(1) if (_mm_movemask_ps(_mm_cmple_ps(y2, _mm_set1_ps(0.03f))) == 15) return acc; TERM(2) TERM(3) if (_mm_movemask_ps(_mm_cmple_ps(y2, _mm_set1_ps(0.7f))) == 15) return acc;
    TERM(4) TERM(5) if (_mm_movemask_ps(_mm_cmple_ps(y2, _mm_set1_ps(2.5f))) == 15) return acc; TERM(6) TERM(7) TERM(8) TERM(9)
    #undef TERM
    return _mm_add_ps(_mm_mul_ps(_mm_mul_ps(p, y2), _mm_set1_ps(rx_bf(k_sin_coeff[10]))), acc);
}
rx_v4 phys_vec4_sin(rx_v4 x) { _mm_storeu_ps(x.v, sin_lanes(_mm_loadu_ps(x.v))); return x; }
""")
s = sub(s, "        k0 = sin_lane(angle * w0) / sine;\n        k1 = sin_lane(angle * w1) / sine;\n", "        float k[4]; _mm_storeu_ps(k, _mm_div_ps(sin_lanes(_mm_mul_ps(_mm_set1_ps(angle), _mm_set_ps(0, 0, w1, w0))), _mm_set1_ps(sine))); k0 = k[0]; k1 = k[1];\n")
open(out + "/phys_math.c", "w", encoding="utf-8", newline="").write(s)
# the recordings' packing: how long two places are alike, eight bytes at a time
s = read(here + "/replay-app/zlib/deflate.c"); a = s.index("local uInt longest_match(s, cur_match)"); z = s.index("local uInt longest_match_fast(s, cur_match)"); t = s[a:z]; i = t.index("#else /* UNALIGNED_OK */"); j = t.index("        do {\n", i); k = t.index("scan < strend);\n", j) + len("scan < strend);\n")
t = t[:j] + "        { int o = 0; for (; o < 256; o += 8) { unsigned long long p, q; __builtin_memcpy(&p, scan + o, 8); __builtin_memcpy(&q, match + o, 8); if (p != q) { o += __builtin_ctzll(p ^ q) >> 3; break; } } scan += o; } /* from the third byte to the 258th */\n" + t[k:]
open(out + "/deflate.c", "w", encoding="utf-8", newline="").write(s[:a] + t + s[z:])
# the ruts: each frame copied, twice, the one rectangle around everything the wheels had pressed, with twelve riders most of the track. Now a rectangle for each wheel; the core's own
# check (RX_D3D_VERIFY=1) compares each such copy with the whole image
s = read(gen + "/game/fx_deform.c")
s = sub(s, "static deform_rect apply_stamps(", "static deform_rect g_part[64]; static int g_parts; /* what each quad (two triangles) has written */\nstatic deform_rect apply_stamps(")
s = sub(s, "    if (nv < 3) return rect;\n", "    g_parts = 0; if (nv < 3) return rect;\n")
s = sub(s, "        const stamp_vertex* tri[3] = {&verts[t], &verts[t + 1], &verts[t + 2]};\n", "        if (t % 6 == 0) g_part[g_parts++] = (deform_rect){0x7fffffff, 0x7fffffff, -1, -1};\n        deform_rect* const part = &g_part[g_parts - 1];\n        const stamp_vertex* tri[3] = {&verts[t], &verts[t + 1], &verts[t + 2]};\n")
s = sub(s, "                if (ix < rect.x0) rect.x0 = ix;\n", "                if (ix < part->x0) part->x0 = ix;\n                if (ix + 1 > part->x1) part->x1 = ix + 1;\n                if (iy < part->z0) part->z0 = iy;\n                if (iy + 1 > part->z1) part->z1 = iy + 1;\n                if (ix < rect.x0) rect.x0 = ix;\n")
a = s.index("    if (r.x1 > r.x0 && r.z1 > r.z0) {\n        for (int z = r.z0; z < r.z1; z++) {\n"); z = s.index("the dirty rectangle */\n    }\n", a) + len("the dirty rectangle */\n    }\n"); assert "memmove(rx_host(src)" in s[a:z]
s = s[:a] + """    (void)r;
    for (int i = 0; i < g_parts; i++) {
        const deform_rect p = g_part[i]; if (p.x1 <= p.x0 || p.z1 <= p.z0) continue;
        for (int z = p.z0; z < p.z1; z++) memmove(rx_host(src) + (uint32_t)z * pitch + 4u * (uint32_t)p.x0, rx_host(dst) + (uint32_t)z * pitch + 4u * (uint32_t)p.x0, 4u * (uint32_t)(p.x1 - p.x0));
        rx_d3d_track_note(U32(surf, 0x240), p.x0, p.z0, p.x1, p.z1);
    }
""" + s[z:]
open(out + "/fx_deform.c", "w", encoding="utf-8", newline="").write(s)
s = read(gen + "/src/rx_d3d.c")
s = sub(s, "uint64_t full, part, bytes_part; } d3d_track;", "uint64_t full, part, bytes_part; int n; int32_t each[256][4]; } d3d_track; /* each: the n rectangles whose union is c...; more than fit: only the union */")
s = sub(s, "    if (t) rect_union(&t->cx0, &t->cz0, &t->cx1, &t->cz1, x0, z0, x1, z1);\n", "    if (t && x1 > x0 && z1 > z0) { if (t->n < 256) { int32_t* e = t->each[t->n]; e[0] = x0; e[1] = z0; e[2] = x1; e[3] = z1; } t->n++; }\n    if (t) rect_union(&t->cx0, &t->cz0, &t->cx1, &t->cz1, x0, z0, x1, z1);\n")
s = sub(s, "                if (x1 > x0 && z1 > z0) {\n                    for (int32_t z = z0; z < z1; z++)\n", """                if (x1 > x0 && z1 > z0) {
                    if (t->n <= 256) for (int i = 0; i < t->n; i++) {
                        const int32_t* e = t->each[i]; const int32_t a0 = e[0] < 0 ? 0 : e[0], b0 = e[1] < 0 ? 0 : e[1], a1 = e[2] > (int32_t)w ? (int32_t)w : e[2], b1 = e[3] > (int32_t)h ? (int32_t)h : e[3];
                        if (a1 > a0) for (int32_t z = b0; z < b1; z++) memmove(rx_host(db) + (uint32_t)z * pitch + 4u * (uint32_t)a0, rx_host(sb) + (uint32_t)z * pitch + 4u * (uint32_t)a0, 4u * (uint32_t)(a1 - a0));
                    } else for (int32_t z = z0; z < z1; z++)
""")
s = sub(s, "t->epoch = g_track_epoch; t->cx0 = t->cz0 = t->cx1 = t->cz1 = 0; }", "t->epoch = g_track_epoch; t->cx0 = t->cz0 = t->cx1 = t->cz1 = 0; t->n = 0; }")
open(out + "/rx_d3d.c", "w", encoding="utf-8", newline="").write(s)
