/* ---- drawing, for the Vita: rectangles in runs of one picture and one colour, clipped here (masks are boxes, two fade at their sides) ---- */
typedef struct { SceGxmTexture t; float su, sv; unsigned grey; uint8_t* data; const store_entry* e; } picture;
static picture g_pic[512]; static int g_npic = 1; /* 0: none */
static unsigned picture_add(const store_entry* e, const uint8_t* bytes) {
    if (g_npic == 512) return 0;
    picture* p = &g_pic[g_npic]; p->data = gfx_memory(e->bytes); if (!p->data) return 0; memcpy(p->data, bytes, e->bytes); p->e = e; p->su = (float)e->w / e->pw; p->sv = (float)e->h / e->ph;
    const int r = e->kind == STORE_RGBA ? sceGxmTextureInitLinear(&p->t, p->data, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, e->pw, e->ph, 1)
                                        : sceGxmTextureInitSwizzled(&p->t, p->data, e->kind == STORE_DXT1 ? SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR : SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR, e->pw, e->ph, 1);
    if (r < 0) { say("menu picture %s: %#x", e->name, r); return 0; }
    sceGxmTextureSetMinFilter(&p->t, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(&p->t, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(&p->t, SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetVAddrMode(&p->t, SCE_GXM_TEXTURE_ADDR_CLAMP); return g_npic++;
}
static unsigned lum565(unsigned c) { const unsigned y = ((c >> 11) * 255 / 31 * 77 + (c >> 5 & 63) * 255 / 63 * 150 + (c & 31) * 255 / 31 * 29) >> 8; return y >> 3 << 11 | y >> 2 << 5 | y >> 3; }
/* the grey one of a picture (DesaturationLevel 255): a copy, made once */
static unsigned grey_of(unsigned tex) {
    picture* p = &g_pic[tex]; if (p->grey) return p->grey; uint8_t* c = malloc(p->e->bytes); if (!c) return tex; memcpy(c, p->data, p->e->bytes);
    if (p->e->kind == STORE_RGBA) for (uint32_t i = 0; i < p->e->bytes; i += 4) c[i] = c[i + 1] = c[i + 2] = (c[i] * 77 + c[i + 1] * 150 + c[i + 2] * 29) >> 8;
    else { const int size = p->e->kind == STORE_DXT1 ? 8 : 16; for (uint32_t i = size - 8; i < p->e->bytes; i += size) {
        uint16_t e[2]; uint32_t x; memcpy(e, c + i, 4); memcpy(&x, c + i + 4, 4); unsigned a = lum565(e[0]), b = lum565(e[1]);
        if (size == 8 && e[0] > e[1]) { if (a < b) { const unsigned t = a; a = b; b = t; x ^= 0x55555555u; } else if (a == b) x = 0; } /* the order of the two says how the block is coded */
        else if (size == 8 && a > b) { const unsigned t = a; a = b; b = t; x ^= ~(x >> 1) & 0x55555555u; }
        e[0] = a; e[1] = b; memcpy(c + i, e, 4); memcpy(c + i + 4, &x, 4); } }
    p->grey = picture_add(p->e, c); free(c); if (!p->grey) p->grey = tex; return p->grey;
}

static float g_desat, g_clock; static int g_masked; static float g_box[4]; static const uint8_t* g_fade; static int g_width, g_height;
static unsigned g_bound; static float g_colour[4]; static pack_vert* g_run; static int g_nrun;
static void flush(void) { if (g_nrun) gfx_quads(&g_pic[g_bound].t, g_run, g_nrun, g_colour); g_nrun = 0; g_run = NULL; }
typedef struct { float a, b, c, d, x, y; } xform; /* screen = (a c; b d) local + (x, y) */
static void corners(unsigned tex, const float p[4][2], const float uv[4][2], const float c[4]) {
    if (tex != g_bound || memcmp(c, g_colour, 16)) { flush(); g_bound = tex; memcpy(g_colour, c, 16); }
    pack_vert* v = gfx_room(1); if (!v) return; if (!g_nrun) g_run = v; const picture* q = &g_pic[tex];
    for (int i = 0; i < 4; i++) { const pack_vert o = {{p[i][0], p[i][1], 0}, {uv[i][0] * q->su, uv[i][1] * q->sv}, 0xffffffff}; v[i] = o; } g_nrun++;
}
static void upright(unsigned tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const float c[4]) {
    const float p[4][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}, uv[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}}; corners(tex, p, uv, c);
}
static void quad(const xform* m, unsigned tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const float c[4]) {
    if (g_desat > 0.5f) tex = grey_of(tex);
    if (m->b != 0 || m->c != 0) { const float l[4][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}, uv[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}}; float p[4][2]; for (int i = 0; i < 4; i++) p[i][0] = m->a * l[i][0] + m->c * l[i][1] + m->x, p[i][1] = m->b * l[i][0] + m->d * l[i][1] + m->y; corners(tex, p, uv, c); return; }
    x0 = m->a * x0 + m->x; x1 = m->a * x1 + m->x; y0 = m->d * y0 + m->y; y1 = m->d * y1 + m->y; float t;
    if (x1 < x0) t = x0, x0 = x1, x1 = t, t = u0, u0 = u1, u1 = t; if (y1 < y0) t = y0, y0 = y1, y1 = t, t = v0, v0 = v1, v1 = t;
    const float b[4] = {g_masked ? fmaxf(g_box[0], 0) : 0, g_masked ? fmaxf(g_box[1], 0) : 0, g_masked ? fminf(g_box[2], 1280) : 1280, g_masked ? fminf(g_box[3], 720) : 720};
    if (x1 <= b[0] || y1 <= b[1] || x0 >= b[2] || y0 >= b[3]) return; /* nothing of it shows */
    const float du = (u1 - u0) / (x1 - x0), dv = (v1 - v0) / (y1 - y0);
    if (x0 < b[0]) u0 += du * (b[0] - x0), x0 = b[0]; if (x1 > b[2]) u1 -= du * (x1 - b[2]), x1 = b[2]; if (y0 < b[1]) v0 += dv * (b[1] - y0), y0 = b[1]; if (y1 > b[3]) v1 -= dv * (y1 - b[3]), y1 = b[3];
    if (!g_masked || !g_fade) { upright(tex, x0, y0, x1, y1, u0, v0, u1, v1, c); return; }
    const float w = (g_box[2] - g_box[0]) / 64; int i = (int)((x0 - g_box[0]) / w); /* a fading mask: upright strips, neighbours as strong as each other in one */
    for (float x = x0; x < x1 - 0.01f && i < 64;) {
        int j = i + 1; while (j < 64 && abs(g_fade[j] - g_fade[i]) < 4) j++; float e = g_box[0] + j * w; if (e > x1 || j >= 64) e = x1;
        if (g_fade[i] > 3) { const float k[4] = {c[0], c[1], c[2], c[3] * g_fade[i] / 255}; upright(tex, x, y0, e, y1, u0 + du * (x - x0), v0, u0 + du * (e - x0), v1, k); } x = e; i = j;
    }
}
static void triangles(const xform* m, const float* t, int nv, const float c[4]) { /* x, y, r, g, b, a a corner */
    flush(); pack_vert* v = gfx_room((nv + 3) / 4); if (!v) return;
    for (int i = 0; i < nv; i++, t += 6) {
        float x = m->a * t[0] + m->c * t[1] + m->x, y = m->b * t[0] + m->d * t[1] + m->y; if (g_masked) x = fminf(fmaxf(x, g_box[0]), g_box[2]), y = fminf(fmaxf(y, g_box[1]), g_box[3]);
        uint32_t k = 0; for (int j = 0; j < 4; j++) k |= (uint32_t)(fminf(fmaxf(c[j] * t[2 + j], 0), 1) * 255 + 0.5f) << 8 * j; const pack_vert o = {{x, y, 0}, {0, 0}, k}; v[i] = o;
    }
    gfx_triangles(v, nv / 3);
}
