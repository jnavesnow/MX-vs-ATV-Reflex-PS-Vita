/* The level's ground with the game's own material, after ps_hft_lod0 as ReflexTerrain.shader has it:
 *   detail = base -> red -> green -> blue by the mask's rgb (tiled by usr_detail_tile; in ruts toward the red layer)
 *   adj    = (detail + 0.25 cl) * sat(2 cl.a) + sat(cl.a - 0.5)          cl: chrominance / luminance map
 *   albedo = lerp(top-down map, adj, 1 - sat((distance - 384) / 128))
 *   colour = albedo * (sun * slm.a * shadow + slm.rgb), then the level's distance fog
 * The light is worked out per vertex here (the grid has one vertex a height texel near the camera). Not ported: the
 * specular / reflection term, the rendered bump of ruts and tracks, tyre-track decals and the HDR tonemap. */
#define _GNU_SOURCE
#include <GLES2/gl2.h>
#include <android/log.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "exposure.h"
#include "fmt_scene.h"
#include "fmt_terrain.h"
#include "ground.h"
#include "models.h"
#include "settings.h"

#define say(...) __android_log_print(ANDROID_LOG_INFO, "rxview", __VA_ARGS__)

static struct { GLuint prog; GLint m, eye, map, tile, off, sun, fog, fc0, fc1; } g_p[2]; /* near, far */
static GLuint g_tex[7]; /* top-down, base, red, green, blue, mask, cl */
static float g_tile[4] = {32, 32, 32, 32}, g_sun[3] = {1, 1, 1}, g_sundir[3] = {0, 1, 0};
static float g_fog[4] = {1e9f, 2e9f, 0, 0}, g_fc0[3], g_fc1[3];
static uint8_t* g_slm; /* RGBA */
static int g_slm_w, g_slm_h;
static uint8_t* g_vis; /* sun visibility of each height sample */
static int g_vis_n;
static float g_mapv[4]; /* min x, max z, 1 / extent */

static const char* VS =
    "attribute vec3 p; attribute vec4 c; uniform mat4 m; uniform vec3 eye; uniform vec4 map; uniform vec4 tile; uniform vec4 off;"
    "uniform vec3 sun; uniform vec4 fog; uniform vec3 fc0; uniform vec3 fc1;"
    "varying vec2 uv; varying vec2 t0; varying vec2 t1; varying vec2 t2; varying vec2 t3;"
    "varying lowp vec4 lit; varying lowp vec4 haze; varying lowp float fade;"
    "void main() {"
    "  gl_Position = m * vec4(p, 1.0);"
    "  uv = vec2(p.x - map.x, map.y - p.z) * map.z;"
    /* whole repeats are taken off per chunk, so the fragment stage's short coordinates stay exact */
    "  t0 = uv * tile.x - floor(off.xy * tile.x); t1 = uv * tile.y - floor(off.xy * tile.y);"
    "  t2 = uv * tile.z - floor(off.xy * tile.z); t3 = uv * tile.w - floor(off.xy * tile.w);"
    "  lit = c;"
    "  vec3 d = eye - p; float dist = length(d); d /= max(dist, 0.001);"
    "  fade = 1.0 - clamp((dist - 384.0) / 128.0, 0.0, 1.0);"
    "  float f = clamp((dist - fog.x) / max(fog.y - fog.x, 1.0), 0.0, 1.0);"
    "  vec3 s = normalize(vec3(sun.x, (d.y + sun.y) * 0.5, sun.z));"
    "  float k = clamp(dot(s, d) * 0.5 + 0.5, 0.0, 1.0); k = clamp(k + k, 0.0, 1.0);"
    "  haze = vec4(mix(fc0, fc1, k), clamp(f * (fog.w - fog.z) + fog.z, 0.0, 1.0));"
    "}";
static const char* FS_NEAR =
    "precision mediump float;"
    "uniform sampler2D top, d0, d1, d2, d3, msk, clm;"
    "varying vec2 uv; varying vec2 t0; varying vec2 t1; varying vec2 t2; varying vec2 t3;"
    "varying lowp vec4 lit; varying lowp vec4 haze; varying lowp float fade;"
    "void main() {"
    "  lowp float rut = lit.a;" /* 1: untouched */
    "  lowp vec3 w = texture2D(msk, uv).rgb * rut;"
    "  lowp vec3 red = texture2D(d1, t1, -0.67).rgb;"
    "  lowp vec3 det = mix(texture2D(d0, t0, -0.67).rgb, red, w.r);"
    "  det = mix(det, texture2D(d2, t2, -0.67).rgb, w.g);"
    "  det = mix(det, texture2D(d3, t3, -0.67).rgb, w.b);"
    "  det = mix(red, det, rut);"
    "  lowp vec4 cl = texture2D(clm, uv);"
    "  lowp vec3 adj = (det + 0.25 * cl.rgb) * clamp(2.0 * cl.a, 0.0, 1.0) + clamp(cl.a - 0.5, 0.0, 1.0);"
    "  vec3 col = mix(texture2D(top, uv).rgb, adj, fade) * lit.rgb * 2.0;"
    "  gl_FragColor = vec4(mix(col, haze.rgb, haze.a), 1.0);"
    "}";
static const char* FS_FAR = /* beyond the detail's fade: the top-down map alone */
    "precision mediump float; uniform sampler2D top; varying vec2 uv; varying lowp vec4 lit; varying lowp vec4 haze;"
    "void main() { vec3 col = texture2D(top, uv).rgb * lit.rgb * 2.0; gl_FragColor = vec4(mix(col, haze.rgb, haze.a), 1.0); }";

static int build(int which, const char* fs) {
    const char* text[2] = {VS, fs};
    GLuint p = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        GLint ok = 0;
        exposure_source(s, text[i]);
        glCompileShader(s);
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512]; glGetShaderInfoLog(s, sizeof log, NULL, log); say("ground shader %d/%d: %s", which, i, log); }
        glAttachShader(p, s);
    }
    glBindAttribLocation(p, 0, "p");
    glBindAttribLocation(p, 1, "c");
    glLinkProgram(p);
    exposure_program(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { say("ground program %d did not link", which); return 0; }
    g_p[which].prog = p;
    g_p[which].m = glGetUniformLocation(p, "m");
    g_p[which].eye = glGetUniformLocation(p, "eye");
    g_p[which].map = glGetUniformLocation(p, "map");
    g_p[which].tile = glGetUniformLocation(p, "tile");
    g_p[which].off = glGetUniformLocation(p, "off");
    g_p[which].sun = glGetUniformLocation(p, "sun");
    g_p[which].fog = glGetUniformLocation(p, "fog");
    g_p[which].fc0 = glGetUniformLocation(p, "fc0");
    g_p[which].fc1 = glGetUniformLocation(p, "fc1");
    static const char* names[7] = {"top", "d0", "d1", "d2", "d3", "msk", "clm"};
    glUseProgram(p);
    for (int i = 0; i < 7; i++) glUniform1i(glGetUniformLocation(p, names[i]), i);
    return 1;
}

static float half_float(uint16_t h) {
    const int e = (h >> 10) & 31, f = h & 1023;
    const float v = e == 0 ? ldexpf((float)f, -24) : ldexpf((float)(f | 1024), e - 25);
    return h & 0x8000 ? -v : v;
}
static void slm_load(fmt_level* lv, const char* name) {
    fmt_buf b = {0};
    fmt_texture t;
    if (fmt_level_read_asset(lv, name, "texture", &b) || fmt_texture_parse(b.data, b.size, &t)) { say("light map %s: %s", name, fmt_error()); fmt_buf_free(&b); return; }
    g_slm_w = t.width;
    g_slm_h = t.height;
    g_slm = malloc((size_t)t.width * t.height * 4);
    if (t.format == FMT_TEX_A16B16G16R16F) {
        const uint16_t* s = (const uint16_t*)(t.data + t.mips[0].offset);
        for (int i = 0; i < t.width * t.height * 4; i++) { float v = half_float(s[i]); g_slm[i] = (uint8_t)(v < 0 ? 0 : v > 1 ? 255 : v * 255 + 0.5f); }
    } else if (fmt_texture_decode_rgba8(&t, 0, 0, g_slm)) { free(g_slm); g_slm = NULL; }
    say("light map %s: %d x %d %s", name, t.width, t.height, fmt_texture_format_name(t.format));
    fmt_buf_free(&b);
}

/* sat(500 * (height + 0.002 - shadow)) per height sample, from the level's volume shadow map */
static void shadow_load(fmt_level* lv, const fmt_terrain* t, const char* name) {
    fmt_buf b = {0};
    fmt_texture x;
    if (!name || fmt_level_read_asset(lv, name, "texture", &b) || fmt_texture_parse(b.data, b.size, &x) || x.format != FMT_TEX_R32F) { say("no static shadow map"); fmt_buf_free(&b); return; }
    float* s = malloc((size_t)x.width * x.height * sizeof *s);
    if (fmt_texture_read_r32f(&x, 0, s) == 0) {
        g_vis_n = t->size;
        g_vis = malloc((size_t)t->size * t->size);
        for (int r = 0; r < t->size; r++)
            for (int c = 0; c < t->size; c++) {
                const float sh = s[(r * x.height / t->size) * x.width + c * x.width / t->size];
                float v = 500.0f * (t->heights[r * t->size + c] + 0.002f - sh);
                g_vis[r * t->size + c] = (uint8_t)(v < 0 ? 0 : v > 1 ? 255 : v * 255 + 0.5f);
            }
    }
    free(s);
    fmt_buf_free(&b);
}

static const fmt_entity* entity(fmt_scene* sc, const char* type) {
    for (int sub = 0; sub < fmt_scene_subscene_count(sc); sub++) {
        const char* n = fmt_scene_subscene_name(sc, sub);
        const size_t len = strlen(n);
        if (len < 4 || strcasecmp(n + len - 4, "Base")) continue;
        int count = 0;
        fmt_scene_entities(sc, sub, &count);
        const fmt_entity* e = fmt_scene_find_type(sc, sub, type, 0);
        if (e) return e;
    }
    return NULL;
}
static void colour(const fmt_entity* e, const char* name, float scale, float out[3]) {
    float v[4] = {0, 0, 0, 0};
    fmt_entity_floats(e, name, v, 4);
    for (int k = 0; k < 3; k++) out[k] = v[k] * scale;
}

void ground_reset(void) {
    g_slm = NULL, g_vis = NULL, g_vis_n = g_slm_w = g_slm_h = 0;
    for (int k = 0; k < 4; k++) g_tile[k] = 32;
    for (int k = 0; k < 3; k++) g_sun[k] = 1, g_sundir[k] = k == 1, g_fc0[k] = g_fc1[k] = 0;
    g_fog[0] = 1e9f, g_fog[1] = 2e9f, g_fog[2] = g_fog[3] = 0;
}

/* a track's ground is in its base layer, which fmt_terrain_load reads; the practice lot's (UI_Compound) is in its free-ride
 * layer. The same fields are filled here; no coarse bounds (the drawing does not use them). */
static fmt_terrain* lot_terrain(fmt_level* lv) {
    fmt_scene* sc = fmt_level_scene(lv);
    const char* own = sc ? fmt_level_activity_subscene(lv, "FreeRide") : NULL;
    const int sub = own ? fmt_scene_find_subscene(sc, own) : -1;
    fmt_terrain* t = calloc(1, sizeof *t);
    fmt_buf raw = {0};
    fmt_texture tex;
    if (sub < 0 || !t || fmt_terrain_params_read(lv, sub, &t->params) || fmt_level_read_asset(lv, t->params.height_map, "texture", &raw) < 0
        || fmt_texture_parse(raw.data, raw.size, &tex) < 0 || tex.format != FMT_TEX_R32F || tex.width != tex.height) goto failed;
    t->size = tex.width;
    t->heights = malloc((size_t)t->size * t->size * sizeof(float));
    if (!t->heights || fmt_texture_read_r32f(&tex, 0, t->heights) < 0) goto failed;
    fmt_buf_free(&raw);
    t->world = (float)((t->size - 1) * t->params.spacing);
    t->half = t->world / 2;
    return t;
failed:
    fmt_buf_free(&raw);
    free(t);
    return NULL;
}

int ground_load(const char* level) {
    fmt_level* lv = fmt_level_open(models_install(), level);
    if (!lv) { say("ground: level %s: %s", level, fmt_error()); return 0; }
    fmt_terrain* t = fmt_terrain_load(lv);
    if (!t) t = lot_terrain(lv);
    fmt_material* mat = t ? fmt_terrain_load_material(lv, &t->params) : NULL;
    if (!mat || mat->ntextures < 7) { say("ground: no terrain material: %s", fmt_error()); return 0; }
    say("ground: %s, shader %s", t->params.material, mat->shader ? mat->shader : "?");
    for (int i = 0; i < 7; i++) {
        const fmt_asset* a = fmt_level_find_asset(lv, mat->textures[i].name, "texture");
        g_tex[i] = a ? models_texture(a) : 0;
        if (!g_tex[i]) { say("ground: texture %s missing", mat->textures[i].name); return 0; }
        glBindTexture(GL_TEXTURE_2D, g_tex[i]);
        if (g_settings.sharp_ground) { /* GL_TEXTURE_MAX_ANISOTROPY_EXT; ignored where the driver has none */
            glTexParameteri(GL_TEXTURE_2D, 0x84FE, 8);
            GLint min = 0;
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &min);
            if (min == GL_LINEAR_MIPMAP_NEAREST) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glGetError();
        }
        const GLint wrap = i >= 1 && i <= 4 ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    }
    const fmt_material_param* tile = fmt_material_param_find(mat, "usr_detail_tile");
    if (tile) memcpy(g_tile, tile->value, sizeof g_tile);

    const char* slm = mat->ntextures > 7 ? mat->textures[7].name : NULL;
    fmt_scene* sc = fmt_level_scene(lv);
    const fmt_entity* sunlight = sc ? entity(sc, "AmbientDirectionalLightRSData") : NULL;
    if (sunlight) {
        float m[16];
        if (fmt_entity_matrix(sunlight, m) == 0) for (int k = 0; k < 3; k++) g_sundir[k] = -m[8 + k];
        /* the terrain draws with the sun colour times 1.25 (FUN_007cd000) */
        colour(sunlight, "SunLightColor", 1.25f * fmt_entity_float(sunlight, "SunLightColorIntensity", 1), g_sun);
        const char* own = fmt_entity_string(sunlight, "SphericalLightMap");
        if (own && own[0] && fmt_entity_bool(sunlight, "AutoSphericalLightMap", 0) && fmt_level_find_asset(lv, own, "texture")) slm = own;
    } else say("ground: no sun in the scene");
    const fmt_entity* fog = sc ? entity(sc, "DistanceFogRSData") : NULL;
    if (fog) {
        g_fog[0] = fmt_entity_float(fog, "DistanceStart", 1e9f);
        g_fog[1] = fmt_entity_float(fog, "DistanceEnd", 2e9f);
        g_fog[2] = fmt_entity_float(fog, "AmountStart", 0);
        g_fog[3] = fmt_entity_float(fog, "AmountEnd", 0);
        colour(fog, "ColorStart", 1, g_fc0);
        colour(fog, "ColorEnd", 1, g_fc1);
    }
    if (slm) slm_load(lv, slm);
    shadow_load(lv, t, t->params.volume_shadow_map);
    g_mapv[0] = -t->half;
    g_mapv[1] = t->half;
    g_mapv[2] = 1.0f / t->world;
    say("ground: tile %.0f %.0f %.0f %.0f, sun %.2f %.2f %.2f, fog %.0f..%.0f amount %.2f..%.2f", g_tile[0], g_tile[1], g_tile[2], g_tile[3],
        g_sun[0], g_sun[1], g_sun[2], g_fog[0], g_fog[1], g_fog[2], g_fog[3]);
    fmt_material_free(mat);
    fmt_terrain_free(t);
    fmt_level_free(lv);
    return build(0, FS_NEAR) && build(1, FS_FAR);
}

/* slopes: east-west and north-south height differences over two samples */
void ground_vertex(int column, int row, float dx, float dz, float spacing, float deform, uint8_t out[4]) {
    /* the game's per-pixel normal takes the heights at three times the geometry's scale */
    float n[3] = {3 * dx, 2 * spacing, 3 * dz};
    const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    float light[4] = {0.4f, 0.4f, 0.4f, 0.7f};
    if (g_slm) {
        const int u = (int)((0.5f + 0.5f * n[0] / len) * (g_slm_w - 1) + 0.5f), v = (int)((0.5f - 0.5f * n[2] / len) * (g_slm_h - 1) + 0.5f);
        for (int k = 0; k < 4; k++) light[k] = g_slm[(v * g_slm_w + u) * 4 + k] / 255.0f;
    }
    const float vis = g_vis && column < g_vis_n && row < g_vis_n ? g_vis[row * g_vis_n + column] / 255.0f : 1;
    for (int k = 0; k < 3; k++) {
        const float q = (g_sun[k] * light[3] * vis + light[k]) * 127.5f;
        out[k] = (uint8_t)(q > 255 ? 255 : q < 0 ? 0 : q);
    }
    const float rut = 1 - fminf(fabsf(deform - 0.5f) * 8, 1);
    out[3] = (uint8_t)(rut * 255 + 0.5f);
}

void ground_begin(int far, const float vp[16], const float eye[3]) {
    glUseProgram(g_p[far].prog);
    glUniformMatrix4fv(g_p[far].m, 1, GL_FALSE, vp);
    glUniform3fv(g_p[far].eye, 1, eye);
    glUniform4fv(g_p[far].map, 1, g_mapv);
    glUniform4fv(g_p[far].tile, 1, g_tile);
    glUniform3fv(g_p[far].sun, 1, g_sundir);
    glUniform4fv(g_p[far].fog, 1, g_fog);
    glUniform3fv(g_p[far].fc0, 1, g_fc0);
    glUniform3fv(g_p[far].fc1, 1, g_fc1);
    for (int i = far ? 0 : 6; i >= 0; i--) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, g_tex[i]);
    }
    glActiveTexture(GL_TEXTURE0);
}
void ground_chunk(int far, float x, float z) { /* the chunk's low corner in u and v */
    glUniform4f(g_p[far].off, (x - g_mapv[0]) * g_mapv[2], (g_mapv[1] - z) * g_mapv[2], 0, 0);
}

void ground_light(const float normal[3], uint8_t out[4]) {
    const float len = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
    float light[4] = {0.4f, 0.4f, 0.4f, 0.7f};
    if (g_slm && len > 0) {
        const int u = (int)((0.5f + 0.5f * normal[0] / len) * (g_slm_w - 1) + 0.5f), v = (int)((0.5f - 0.5f * normal[2] / len) * (g_slm_h - 1) + 0.5f);
        for (int k = 0; k < 4; k++) light[k] = g_slm[(v * g_slm_w + u) * 4 + k] / 255.0f;
    }
    for (int k = 0; k < 3; k++) {
        const float q = (g_sun[k] / 1.25f * light[3] + light[k]) * 127.5f; /* the 1.25 is the terrain's alone */
        out[k] = (uint8_t)(q > 255 ? 255 : q < 0 ? 0 : q);
    }
    out[3] = 255;
}
void ground_haze(int sun, int fog, int colour0, int colour1) {
    glUniform3fv(sun, 1, g_sundir);
    glUniform4fv(fog, 1, g_fog);
    glUniform3fv(colour0, 1, g_fc0);
    glUniform3fv(colour1, 1, g_fc1);
}
