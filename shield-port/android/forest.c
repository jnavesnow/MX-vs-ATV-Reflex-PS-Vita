#include <GLES2/gl2.h>
#include <android/log.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "exposure.h"
#include "fmt_bxml.h"
#include "fmt_common.h"
#include "fmt_db.h"
#include "forest.h"
#include "ground.h"
#include "models.h"
#include "settings.h"

#define say(...) __android_log_print(ANDROID_LOG_INFO, "rxview", __VA_ARGS__)

/* formats and frame choice as OpenReflex's ReflexForest.cs and ReflexTreeBillboard.shader */
typedef struct {
    float p[3], wh[2], uv[2], step, count, turn, from;
} tvert;
typedef struct {
    GLuint vbo;
    int ntrees;
    float c[3], radius;
} cell;

static struct { GLuint prog, ibo, atlas; GLint near3, vp, eye, right, yaw, sun, fog, fc0, fc1, light; cell* cells; int ncells; } g;

#define TREES_PER_DRAW 16000

static int child(const fmt_bxml* d, int n, const char* tag) { return fmt_bxml_find_child(d, n, tag); }
/* a number or a short vector, whether stored as an attribute or a child node's value */
static int floats(const fmt_bxml* d, int n, const char* name, float* out, int want) {
    fmt_bxml_value v;
    const int a = fmt_bxml_find_attr(d, n, name), c = a < 0 ? child(d, n, name) : -1;
    if (a >= 0 ? fmt_bxml_attr_value(d, a, &v) : c >= 0 ? fmt_bxml_node_value(d, c, &v) : -1) return 0;
    const int wide = fmt_bxml_elem_size(v.kind) / 4;
    int k = 0;
    for (uint32_t i = 0; v.data && i < v.count && k < want; i++)
        for (int j = 0; j < wide && k < want; j++, k++)
            out[k] = v.kind == FMT_BX_INT || v.kind == FMT_BX_UINT || v.kind == FMT_BX_BOOL ? (float)fmt_bx_i32(&v, i) : fmt_bx_f32(&v, i, j);
    return k;
}
static float number(const fmt_bxml* d, int n, const char* name, float def) {
    float x = def;
    return floats(d, n, name, &x, 1) ? x : def;
}

/* ---- the near trees: the game's own SpeedTree meshes ('EERT' v1, as ReflexForest.cs ParseTree / DecodeBlock) ---- */
typedef struct { float p[3], uv[2], corner[3]; } mvert;
typedef struct { GLuint vbo, ibo, light, tex; int nv, lods, start[10], count[10]; } block;
typedef struct { block b[3]; float near, far, start; } treetype; /* branches, fronds, leaf cards; start: where the cut-out takes over */
typedef struct { float p[3], scale, turn; int q; } tree;
static struct { treetype type[24]; tree* t; int n, cap, of[25]; GLuint prog; GLint vp, at, rot, right, up, fwd, light, sun, fog, fc0, fc1, eye; } n3;

static float half_of(const uint8_t* p) {
    const unsigned h = p[0] | p[1] << 8;
    const int e = h >> 10 & 31, m = h & 1023;
    const float v = e == 0 ? ldexpf((float)m, -24) : ldexpf((float)(m + 1024), e - 25);
    return h & 0x8000 ? -v : v;
}

static void load_block(const uint8_t* file, const uint8_t* h, const uint8_t* vb, size_t vbytes, const uint8_t* ib, size_t ibytes, int leaves, block* o) {
    (void)file;
    uint16_t stride, lods;
    memcpy(&stride, h + 0xc, 2);
    memcpy(&lods, h + 0xe, 2);
    const int nv = (int)(vbytes / stride);
    if (nv <= 0 || nv > 65535 || lods > 10) return;
    mvert* v = calloc((size_t)nv, sizeof *v);
    float* nrm = calloc((size_t)nv, 3 * sizeof *nrm);
    for (int e = 0; e < 16; e++) {
        const uint8_t* d = h + 0x38 + e * 8;
        const int stream = d[0] | d[1] << 8, off = d[2] | d[3] << 8, type = d[4], usage = d[6], index = d[7];
        if (stream == 0xff) break;
        if (stream || !(type <= 3 || type == 15 || type == 16)) continue;
        const int comps = type == 15 ? 2 : type == 16 ? 4 : type + 1, half = type >= 15;
        if (off + comps * (half ? 2 : 4) > stride) continue;
        for (int i = 0; i < nv; i++) {
            float x[4] = {0, 0, 0, 1};
            for (int c = 0; c < comps; c++) {
                const uint8_t* at = vb + (size_t)i * stride + off + c * (half ? 2 : 4);
                if (half) x[c] = half_of(at);
                else memcpy(&x[c], at, 4);
            }
            if (usage == 0) memcpy(v[i].p, x, 12);
            else if (usage == 3) memcpy(nrm + 3 * i, x, 12);
            else if (usage == 5 && index == 0) memcpy(v[i].uv, x, 8);
            else if (usage == 5 && index == 4) memcpy(v[i].corner, x, 12);
        }
    }
    /* every LOD as a plain triangle list: leaves are stored so, branches and fronds as strips */
    uint16_t* out = NULL;
    int total = 0, cap = 0;
    for (int l = 0; l < lods; l++) {
        uint16_t start, count;
        memcpy(&start, h + 0x10 + l * 2, 2);
        memcpy(&count, h + 0x24 + l * 2, 2);
        o->start[l] = total;
        if (cap < total + 3 * count) out = realloc(out, (size_t)(cap = total + 3 * count) * sizeof *out);
        if (leaves) {
            for (int i = 0; i + 2 < count; i += 3)
                if (start + i + 2 < nv)
                    for (int k = 0; k < 3; k++) out[total++] = (uint16_t)(start + i + k);
        } else if (ib && (size_t)(start + count) * 2 <= ibytes) {
            for (int i = 0; i + 2 < count; i++) {
                uint16_t a, b, c;
                memcpy(&a, ib + (start + i) * 2, 2);
                memcpy(&b, ib + (start + i + 1) * 2, 2);
                memcpy(&c, ib + (start + i + 2) * 2, 2);
                if (a == b || a == c || b == c || a >= nv || b >= nv || c >= nv) continue;
                out[total++] = i & 1 ? b : a;
                out[total++] = i & 1 ? a : b;
                out[total++] = c;
            }
        }
        o->count[l] = total - o->start[l];
    }
    if (total) {
        o->nv = nv;
        o->lods = lods;
        glGenBuffers(1, &o->vbo);
        glBindBuffer(GL_ARRAY_BUFFER, o->vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)nv * sizeof *v, v, GL_STATIC_DRAW);
        glGenBuffers(1, &o->ibo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, o->ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)total * sizeof *out, out, GL_STATIC_DRAW);
        /* the light at each vertex for each of the eight turns a tree can have */
        uint8_t* lit = malloc((size_t)nv * 8 * 4);
        for (int q = 0; q < 8; q++) {
            const float sn = sinf(q * 0.7853982f), cs = cosf(q * 0.7853982f);
            for (int i = 0; i < nv; i++) {
                const float* m = nrm + 3 * i;
                float w[3] = {cs * m[0] + sn * m[2], m[1], -sn * m[0] + cs * m[2]};
                const float len = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
                if (len > 0)
                    for (int k = 0; k < 3; k++) w[k] /= len;
                ground_light(w, lit + 4 * ((size_t)q * nv + i));
            }
        }
        glGenBuffers(1, &o->light);
        glBindBuffer(GL_ARRAY_BUFFER, o->light);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)nv * 8 * 4, lit, GL_STATIC_DRAW);
        free(lit);
    }
    free(out);
    free(nrm);
    free(v);
}

static void load_tree(struct fmt_level* lv, const char* name, const char* materials[3], treetype* o) {
    fmt_buf b = {0};
    if (!name || fmt_level_read_asset(lv, name, "tree", &b) || b.size < 0x2ec || memcmp(b.data, "EERT", 4)) { say("forest: tree %s not read", name ? name : "?"); fmt_buf_free(&b); return; }
    const uint8_t* d = (const uint8_t*)b.data;
    int32_t xml;
    memcpy(&xml, d + 8, 4);
    fmt_bxml* x = xml > 0 && 0x2ec + (size_t)xml <= b.size ? fmt_bxml_parse(d + 0x2ec, (size_t)xml) : NULL;
    if (!x) { fmt_buf_free(&b); return; }
    const int lods = child(x, 0, "Lods");
    o->near = number(x, lods, "near", 0);
    o->far = number(x, lods, "far", 0);
    const float ltf = number(x, lods, "leafTransitionFactor", 0), radius = number(x, lods, "leafLodTransitionRadius", 0);
    o->start = o->far - (o->far - o->near) * (1 - ltf) * radius * 2;
    size_t p = 0x2ec + (size_t)xml;
    for (int k = 0; k < 4; k++) {
        const uint8_t* h = d + 0xc + k * 0xb8;
        int32_t ib, vb;
        uint16_t stride, nl;
        memcpy(&ib, h, 4);
        memcpy(&vb, h + 4, 4);
        memcpy(&stride, h + 0xc, 2);
        memcpy(&nl, h + 0xe, 2);
        if (!nl || vb <= 0 || !stride) continue;
        if (ib < 0 || p + (size_t)vb > b.size) break;
        const uint8_t* verts = d + p;
        p += (size_t)vb;
        const uint8_t* index = NULL;
        if (k == 1 || k == 3 || (k == 0 && ib)) {
            if (p + (size_t)ib > b.size) break;
            index = d + p;
            p += (size_t)ib;
        }
        if (k == 3) continue;
        const fmt_asset* m = materials[k] ? fmt_level_find_asset(lv, materials[k], "material") : NULL;
        o->b[k].tex = m ? models_material_texture(m, 0) : 0;
        if (o->b[k].tex) load_block(d, h, verts, (size_t)vb, index, (size_t)ib, k == 2, &o->b[k]);
        else say("forest: tree %s: no picture for %s", name, materials[k] ? materials[k] : "?"), o->start = 0; /* keeps its cut-out */
    }
    say("forest: tree %s: 3D up to %.0f (near %.0f far %.0f), triangles %d/%d/%d", name, o->start, o->near, o->far, o->b[0].count[0] / 3, o->b[1].count[0] / 3, o->b[2].count[0] / 3);
    fmt_bxml_free(x);
    fmt_buf_free(&b);
}

static GLuint link_program(const char* vs, const char* fs, const char* const* attr, int nattr) {
    const GLuint p = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        GLint ok = 0;
        exposure_source(s, i ? fs : vs);
        glCompileShader(s);
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) say("forest program failed");
        glAttachShader(p, s);
    }
    for (int i = 0; i < nattr; i++) glBindAttribLocation(p, (GLuint)i, attr[i]);
    glLinkProgram(p);
    exposure_program(p);
    return p;
}

#define HAZE_VS \
    "  vec3 d = eye - w; float dist = length(d); d /= max(dist, 0.001);" \
    "  float a = clamp((dist - fog.x) / max(fog.y - fog.x, 1.0), 0.0, 1.0);" \
    "  vec3 s = normalize(vec3(sun.x, (d.y + sun.y) * 0.5, sun.z));" \
    "  float k = clamp(dot(s, d) * 0.5 + 0.5, 0.0, 1.0); k = clamp(k + k, 0.0, 1.0);" \
    "  haze = vec4(mix(fc0, fc1, k), clamp(a * (fog.w - fog.z) + fog.z, 0.0, 1.0)); }"

static void near_program(void) {
    static const char* attr[] = {"p", "t", "corner", "c"};
    n3.prog = link_program(
        "attribute vec3 p; attribute vec2 t; attribute vec3 corner; attribute vec4 c;"
        "uniform mat4 vp; uniform vec4 at; uniform vec2 rot; uniform vec3 right; uniform vec3 up; uniform vec3 fwd;"
        "uniform vec3 eye; uniform vec3 sun; uniform vec4 fog; uniform vec3 fc0; uniform vec3 fc1;"
        "varying mediump vec2 uv; varying lowp vec3 lit; varying lowp vec4 haze;"
        "void main() { vec3 w = at.xyz + at.w * (vec3(rot.y * p.x + rot.x * p.z, p.y, rot.y * p.z - rot.x * p.x)"
        "  + corner.x * right + corner.y * up + corner.z * fwd); gl_Position = vp * vec4(w, 1.0); uv = t; lit = c.rgb;"
        HAZE_VS,
        "precision mediump float; uniform sampler2D s; varying mediump vec2 uv; varying lowp vec3 lit; varying lowp vec4 haze;"
        "void main() { vec4 c = texture2D(s, uv); if (c.a < 0.33) discard; gl_FragColor = vec4(mix(c.rgb * lit * 2.0, haze.rgb, haze.a), 1.0); }",
        attr, 4);
#define U(n) n3.n = glGetUniformLocation(n3.prog, #n)
    U(vp); U(at); U(rot); U(right); U(up); U(fwd); U(eye); U(sun); U(fog); U(fc0); U(fc1);
#undef U
}

static const char* text_of(const fmt_bxml* d, int node, const char* name) {
    const char* s = fmt_bxml_attr_str(d, node, name);
    fmt_bxml_value v;
    const int c = s ? -1 : child(d, node, name);
    return s ? s : c >= 0 && !fmt_bxml_node_value(d, c, &v) ? v.str : NULL;
}

static int program(void) {
    static const char* text[2] = {
        "attribute vec3 p; attribute vec2 wh; attribute vec2 t; attribute vec4 f;" /* f: atlas step, frames, the tree's turn, 3D up to */
        "uniform float near3;"
        "uniform mat4 vp; uniform vec3 eye; uniform vec3 right; uniform float yaw; uniform vec3 sun; uniform vec4 fog; uniform vec3 fc0; uniform vec3 fc1;"
        "varying mediump vec2 uv; varying lowp vec4 haze;"
        "void main() { vec3 w = p + right * wh.x + vec3(0.0, wh.y, 0.0); gl_Position = vp * vec4(w, 1.0);"
        "  float frame = floor(fract((yaw + f.z) * 0.15915494) * f.y); uv = t + vec2(frame * f.x, 0.0);"
        "  vec3 d = eye - w; float dist = length(d); d /= max(dist, 0.001);"
        "  float a = clamp((dist - fog.x) / max(fog.y - fog.x, 1.0), 0.0, 1.0);"
        "  vec3 s = normalize(vec3(sun.x, (d.y + sun.y) * 0.5, sun.z));"
        "  float k = clamp(dot(s, d) * 0.5 + 0.5, 0.0, 1.0); k = clamp(k + k, 0.0, 1.0);"
        "  haze = vec4(mix(fc0, fc1, k), clamp(a * (fog.w - fog.z) + fog.z, 0.0, 1.0));"
        "  if (length(eye - p) < f.w * near3) gl_Position = vec4(0.0, 0.0, 2.0, 1.0); }",
        "precision mediump float; uniform sampler2D s; uniform vec3 light; varying mediump vec2 uv; varying lowp vec4 haze;"
        "void main() { vec4 c = texture2D(s, uv); if (c.a < 0.33) discard; gl_FragColor = vec4(mix(c.rgb * light, haze.rgb, haze.a), 1.0); }"};
    static const char* attr[] = {"p", "wh", "t", "f"};
    g.prog = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        GLint ok = 0;
        exposure_source(s, text[i]);
        glCompileShader(s);
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) say("forest program failed");
        glAttachShader(g.prog, s);
    }
    for (int i = 0; i < 4; i++) glBindAttribLocation(g.prog, (GLuint)i, attr[i]);
    glLinkProgram(g.prog);
    exposure_program(g.prog);
    g.near3 = glGetUniformLocation(g.prog, "near3");
    g.vp = glGetUniformLocation(g.prog, "vp");
    g.eye = glGetUniformLocation(g.prog, "eye");
    g.right = glGetUniformLocation(g.prog, "right");
    g.yaw = glGetUniformLocation(g.prog, "yaw");
    g.sun = glGetUniformLocation(g.prog, "sun");
    g.fog = glGetUniformLocation(g.prog, "fog");
    g.fc0 = glGetUniformLocation(g.prog, "fc0");
    g.fc1 = glGetUniformLocation(g.prog, "fc1");
    g.light = glGetUniformLocation(g.prog, "light");
    uint16_t* idx = malloc(TREES_PER_DRAW * 6 * sizeof *idx);
    for (int i = 0; i < TREES_PER_DRAW; i++) {
        static const int q[6] = {0, 1, 2, 2, 3, 0};
        for (int k = 0; k < 6; k++) idx[i * 6 + k] = (uint16_t)(i * 4 + q[k]);
    }
    glGenBuffers(1, &g.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, TREES_PER_DRAW * 6 * sizeof *idx, idx, GL_STATIC_DRAW);
    free(idx);
    return 1;
}

void forest_reset(void) {
    g.cells = NULL, g.ncells = 0;
    memset(&n3, 0, sizeof n3);
}

void forest_load(struct fmt_level* lv, const char* asset) {
    if (!g_settings.forest || g.ncells || !asset || !asset[0]) return;
    fmt_buf b = {0};
    fmt_bxml* d = NULL;
    if (fmt_level_read_asset(lv, asset, "forest", &b) || !(d = fmt_bxml_parse(b.data, b.size))) { say("forest %s: %s", asset, fmt_error()); fmt_buf_free(&b); return; }
    struct { float w, h, u, v, us, vs, step, count; } type[24] = {{0}};
    int ntypes = 0, total = 0;
    const int atlas = child(d, 0, "BillboardAtlas"), types = child(d, 0, "TreeTypes"), clusters = child(d, 0, "Clusters");
    const char* picture = atlas >= 0 ? text_of(d, atlas, "diffuse") : NULL;
    const fmt_asset* a = picture ? fmt_level_find_asset(lv, picture, "texture") : NULL;
    g.atlas = a ? models_texture(a) : 0;
    for (int k = 0; types >= 0 && k < fmt_bxml_child_count(d, types) && ntypes < 24; k++) {
        const int t = fmt_bxml_child(d, types, k);
        if (strcmp(fmt_bxml_tag(d, t), "Type")) continue;
        const int bb = child(d, t, "Billboard");
        type[ntypes].w = number(d, bb, "width", 0);
        type[ntypes].h = number(d, bb, "height", 0);
        type[ntypes].u = number(d, bb, "uStartOffset", 0);
        type[ntypes].v = number(d, bb, "vStartOffset", 0);
        type[ntypes].us = number(d, bb, "uScale", 0);
        type[ntypes].vs = number(d, bb, "vScale", 0);
        type[ntypes].step = number(d, bb, "uStep", type[ntypes].us);
        type[ntypes].count = number(d, bb, "count", 1);
        if (g_settings.forest > 2) {
            static const char* key[3] = {"BranchMaterial", "FrondMaterial", "LeafMaterial"};
            const char* m[3];
            for (int q = 0; q < 3; q++) m[q] = text_of(d, t, key[q]);
            load_tree(lv, text_of(d, t, "TreeAsset"), m, &n3.type[ntypes]);
        }
        ntypes++;
    }
    if (!g.atlas || !ntypes || clusters < 0 || !program()) { say("forest %s: atlas %s, %d types: nothing to draw", asset, picture ? picture : "none", ntypes); goto out; }
    g.cells = calloc((size_t)fmt_bxml_child_count(d, clusters), sizeof *g.cells);
    for (int k = 0; k < fmt_bxml_child_count(d, clusters); k++) {
        const int cl = fmt_bxml_child(d, clusters, k);
        float c[3] = {0}, half[3] = {0};
        if (strcmp(fmt_bxml_tag(d, cl), "Cluster") || floats(d, cl, "boundingBoxCenter", c, 3) < 3) continue;
        floats(d, cl, "boundingBoxHalf", half, 3);
        tvert* v = NULL;
        int n = 0;
        for (int j = 0; j < fmt_bxml_child_count(d, cl); j++) {
            const int of = fmt_bxml_child(d, cl, j);
            if (strcmp(fmt_bxml_tag(d, of), "TreesOfType")) continue;
            const int ty = (int)number(d, of, "type", -1);
            int nt = (int)number(d, of, "numTrees", 0);
            if (ty < 0 || ty >= ntypes || nt <= 0 || nt > 100000) continue;
            float* pos = malloc((size_t)nt * 6 * sizeof *pos);
            float *rot = pos + 3 * nt, *scl = pos + 4 * nt;
            if (floats(d, of, "Positions", pos, 3 * nt) == 3 * nt && floats(d, of, "Rotations", rot, nt) == nt && floats(d, of, "Scales", scl, 2 * nt) == 2 * nt) {
                if (n + nt > TREES_PER_DRAW) nt = TREES_PER_DRAW - n;
                v = realloc(v, (size_t)(n + nt) * 4 * sizeof *v);
                for (int i = 0; i < nt; i++, n++) {
                    static const float corner[4][4] = {{0.5f, 1, 1, 0}, {0.5f, 0, 1, 1}, {-0.5f, 0, 0, 1}, {-0.5f, 1, 0, 0}};
                    const float s = scl[2 * i + 1];
                    float turn = rot[i] * 1.2732395f; /* the game keeps a tree's turn in eighths */
                    while (turn < 0) turn += 8;
                    const int eighth = (int)turn & 7;
                    turn = eighth * 0.7853982f;
                    if (g_settings.forest > 2 && n3.type[ty].start > 0) {
                        if (n3.n >= n3.cap) n3.t = realloc(n3.t, (size_t)(n3.cap = n3.cap ? 2 * n3.cap : 4096) * sizeof *n3.t);
                        tree* o = &n3.t[n3.n++];
                        memcpy(o->p, pos + 3 * i, 12);
                        o->scale = s;
                        o->turn = (float)ty;
                        o->q = eighth;
                    }
                    for (int q = 0; q < 4; q++) {
                        tvert* o = &v[n * 4 + q];
                        memcpy(o->p, pos + 3 * i, 12);
                        o->wh[0] = corner[q][0] * type[ty].w * s;
                        o->wh[1] = corner[q][1] * type[ty].h * s;
                        o->uv[0] = corner[q][2] * type[ty].us + type[ty].u;
                        o->uv[1] = corner[q][3] * type[ty].vs + type[ty].v;
                        o->step = type[ty].step;
                        o->count = type[ty].count;
                        o->turn = turn;
                        o->from = g_settings.forest > 2 ? n3.type[ty].start : 0;
                    }
                }
            }
            free(pos);
        }
        if (n) {
            cell* o = &g.cells[g.ncells++];
            memcpy(o->c, c, 12);
            o->radius = sqrtf(half[0] * half[0] + half[1] * half[1] + half[2] * half[2]) + 20;
            o->ntrees = n;
            glGenBuffers(1, &o->vbo);
            glBindBuffer(GL_ARRAY_BUFFER, o->vbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)n * 4 * sizeof *v, v, GL_STATIC_DRAW);
            total += n;
        }
        free(v);
    }
    if (n3.n) {
        /* kept by type, so that each picture and mesh is bound once */
        tree* by = malloc((size_t)n3.n * sizeof *by);
        int at = 0;
        for (int ty = 0; ty < 24; ty++) {
            n3.of[ty] = at;
            for (int i = 0; i < n3.n; i++)
                if ((int)n3.t[i].turn == ty) by[at++] = n3.t[i];
        }
        n3.of[24] = at;
        free(n3.t);
        n3.t = by;
        near_program();
    }
    say("forest %s: %d trees, %d types, %d cells", asset, total, ntypes, g.ncells);
out:
    fmt_bxml_free(d);
    fmt_buf_free(&b);
}

/* the trees close enough to be drawn in 3D: the detail level steps down from `near` to `far` as the game's thresholds do
 * (without its cross-fades) */
static int near_draw(const float vp[16], const float eye[3], const float right[3], const float fwd[3]) {
    if (!n3.n) return 0;
    float up[3] = {vp[1], vp[5], vp[9]};
    const float ul = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
    for (int k = 0; k < 3; k++) up[k] /= ul > 1e-6f ? ul : 1;
    glUseProgram(n3.prog);
    glUniformMatrix4fv(n3.vp, 1, GL_FALSE, vp);
    glUniform3fv(n3.eye, 1, eye);
    glUniform3fv(n3.right, 1, right);
    glUniform3fv(n3.up, 1, up);
    glUniform3fv(n3.fwd, 1, fwd);
    ground_haze(n3.sun, n3.fog, n3.fc0, n3.fc1);
    int tris = 0;
    for (int ty = 0; ty < 24; ty++) {
        const treetype* t = &n3.type[ty];
        for (int k = 0; k < 3; k++) {
            const block* b = &t->b[k];
            if (!b->lods) continue;
            int bound = 0;
            for (int i = n3.of[ty]; i < n3.of[ty + 1]; i++) {
                const tree* o = &n3.t[i];
                const float d[3] = {o->p[0] - eye[0], o->p[1] - eye[1], o->p[2] - eye[2]};
                const float d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
                if (d2 >= t->start * t->start) continue;
                if (d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2] < -30 * o->scale) continue;
                float frac = t->far > t->near ? (sqrtf(d2) - t->near) / (t->far - t->near) : 0;
                int lod = (int)((frac < 0 ? 0 : frac) * b->lods);
                if (lod >= b->lods) lod = b->lods - 1;
                if (!b->count[lod]) continue;
                if (!bound++) {
                    glBindTexture(GL_TEXTURE_2D, b->tex);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b->ibo);
                    glBindBuffer(GL_ARRAY_BUFFER, b->vbo);
                    const mvert* v = 0;
                    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(mvert), v->p);
                    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(mvert), v->uv);
                    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(mvert), v->corner);
                    glBindBuffer(GL_ARRAY_BUFFER, b->light);
                }
                glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4, (const void*)((size_t)o->q * b->nv * 4));
                glUniform4f(n3.at, o->p[0], o->p[1], o->p[2], o->scale);
                glUniform2f(n3.rot, sinf(o->q * 0.7853982f), cosf(o->q * 0.7853982f));
                glDrawElements(GL_TRIANGLES, b->count[lod], GL_UNSIGNED_SHORT, (const void*)((size_t)b->start[lod] * 2));
                tris += b->count[lod] / 3;
            }
        }
    }
    return tris;
}

int forest_draw(const float vp[16], const float eye[3]) {
    if (!g.ncells) return 0;
    float right[3] = {vp[0], vp[4], vp[8]}, fwd[3] = {vp[3], vp[7], vp[11]};
    const float rl = sqrtf(right[0] * right[0] + right[2] * right[2]), fl = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    if (rl < 1e-6f || fl < 1e-6f) return 0;
    for (int k = 0; k < 3; k++) fwd[k] /= fl;
    glUseProgram(g.prog);
    glUniformMatrix4fv(g.vp, 1, GL_FALSE, vp);
    glUniform3fv(g.eye, 1, eye);
    glUniform3f(g.right, right[0] / rl, 0, right[2] / rl);
    glUniform1f(g.yaw, atan2f(fwd[0], fwd[2]));
    glUniform1f(g.near3, n3.n ? 1.0f : 0.0f);
    ground_haze(g.sun, g.fog, g.fc0, g.fc1);
    const float up[3] = {-fwd[0] * 0.5f, 1, -fwd[2] * 0.5f};
    uint8_t lit[4];
    ground_light(up, lit);
    glUniform3f(g.light, lit[0] * 2 / 255.0f, lit[1] * 2 / 255.0f, lit[2] * 2 / 255.0f);
    const GLboolean cull = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    glBindTexture(GL_TEXTURE_2D, g.atlas);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
    for (int a = 0; a < 4; a++) glEnableVertexAttribArray((GLuint)a);
    const float reach = g_settings.forest > 1 ? 1e9f : 700;
    int tris = 0;
    for (int i = 0; i < g.ncells; i++) {
        const cell* c = &g.cells[i];
        const float d[3] = {c->c[0] - eye[0], c->c[1] - eye[1], c->c[2] - eye[2]};
        const float ahead = d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2];
        if (ahead < -c->radius || d[0] * d[0] + d[2] * d[2] > (reach + c->radius) * (reach + c->radius)) continue;
        glBindBuffer(GL_ARRAY_BUFFER, c->vbo);
        const tvert* v = 0;
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(tvert), v->p);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(tvert), v->wh);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(tvert), v->uv);
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(tvert), &v->step);
        glDrawElements(GL_TRIANGLES, c->ntrees * 6, GL_UNSIGNED_SHORT, 0);
        tris += c->ntrees * 2;
    }
    const float unit[3] = {right[0] / rl, 0, right[2] / rl};
    tris += near_draw(vp, eye, unit, fwd);
    if (cull) glEnable(GL_CULL_FACE);
    return tris;
}
