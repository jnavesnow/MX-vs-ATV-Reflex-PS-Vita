/* included by replay.inc */
#include "../ui/sfx.h"
/* ---- A replay's controls and its way back. The race itself only runs forwards, so the poses of what has played are kept ten times a second; going back shows those (in between them it blends),
 * and forward past what has played the race runs as fast as it goes. The rivals follow the race's clock and need nothing kept. Not put back: ruts, knocked over things, the sound. ---- */
#define TAPE_HUD offsetof(ui_hud, mode)
typedef struct { float t, clock; int along; rx_camera cam; int8_t nb, nr, state, inside; float at[2][3]; uint8_t hud[TAPE_HUD]; int16_t q[][7]; } tape_frame;
static int tape_waits(void) { return RP.done || (T.time >= T.want && (T.pause || T.back)); }
static tape_frame* tape_at(uint32_t i) { return (tape_frame*)(T.mem + i * T.stride); }
static float tape_first(void) { return T.n ? tape_at(0)->t : T.time; }
/* the whole length: the steps' own, one after another */
static float replay_length(void) {
    float dt = 0, sum = 0; for (uint32_t at = 0; at < RP.size;) { const uint8_t f = RP.in[at++]; if (f & RP_DT && at + 4 <= RP.size) memcpy(&dt, RP.in + at, 4); at += (f & RP_DT ? 4 : 0) + (f & RP_PAD ? sizeof(rx_pad) : 0) + (f & RP_BUMP ? 16 : 0) + (f & RP_LEFT ? 8 : 0) + (f & RP_CAMERA ? 4 : 0) + (f & RP_CHECK ? 12 : 0); sum += dt; } return sum;
}
static void tape_pack(const float* m, const float* base, int16_t* o) {
    float q[4]; const float tr = m[0] + m[5] + m[10]; int k = 3; if (tr <= 0) k = m[0] >= m[5] && m[0] >= m[10] ? 0 : m[5] >= m[10] ? 1 : 2;
    if (k == 3) q[3] = 1 + tr, q[0] = m[6] - m[9], q[1] = m[8] - m[2], q[2] = m[1] - m[4];
    else if (k == 0) q[0] = 1 + m[0] - m[5] - m[10], q[3] = m[6] - m[9], q[1] = m[1] + m[4], q[2] = m[8] + m[2];
    else if (k == 1) q[1] = 1 - m[0] + m[5] - m[10], q[3] = m[8] - m[2], q[0] = m[1] + m[4], q[2] = m[6] + m[9];
    else q[2] = 1 - m[0] - m[5] + m[10], q[3] = m[1] - m[4], q[0] = m[8] + m[2], q[1] = m[6] + m[9];
    const float l = 32767 / sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3] + 1e-12f); o[0] = (int16_t)(q[3] * l); for (int i = 0; i < 3; i++) o[1 + i] = (int16_t)(q[i] * l); /* w first, as ai_matrix has it */ for (int i = 0; i < 3; i++) o[4 + i] = (int16_t)fminf(fmaxf((m[12 + i] - base[i]) * 128, -32767), 32767);
}
/* the game's thread, with every step played */
static void tape_put(const shot* o) {
    if (o->intro || !o->hud.valid || o->hud.state < 1 || o->nb <= 0 || o->nr <= 0 || T.time < T.next) return;
    if (!T.stride) {
        T.stride = (sizeof(tape_frame) + (o->nb + o->nr) * 14 + 7) & ~7u; const uint32_t have = heap_free(); uint32_t room = have > 20u << 20 ? 6u << 20 : have > 9u << 20 ? (have - (8u << 20)) / 2 : 0;
        if (room && !(T.mem = malloc(room))) room = 0; T.cap = room / T.stride; T.every = 0.1f; say("replay: %u KB for the way back, %u bytes a picture, %.0f s at first", (unsigned)(room >> 10), (unsigned)T.stride, T.cap * T.every);
    }
    if (T.cap < 8 || sizeof(tape_frame) + (o->nb + o->nr) * 14 > T.stride) return; pthread_mutex_lock(&T.lock);
    if (T.n == T.cap) { for (uint32_t i = 1; i * 2 < T.n; i++) memcpy(tape_at(i), tape_at(i * 2), T.stride); T.n = (T.n + 1) / 2; T.every *= 2; say("replay: the way back is full, now every %.1f s", T.every); }
    tape_frame* f = tape_at(T.n); f->t = T.time; f->clock = o->clock; f->along = A.me; f->cam = o->cam; f->nb = o->nb; f->nr = o->nr; f->state = o->state; f->inside = o->inside; memcpy(f->at[0], o->bike[0] + 12, 12); memcpy(f->at[1], o->rider[0] + 12, 12); memcpy(f->hud, &o->hud, TAPE_HUD);
    for (int i = 0; i < o->nb; i++) tape_pack(o->bike[i], f->at[0], f->q[i]); for (int i = 0; i < o->nr; i++) tape_pack(o->rider[i], f->at[1], f->q[o->nb + i]);
    T.n++; T.next = T.time + T.every; pthread_mutex_unlock(&T.lock);
}
static void tape_get(shot* o) {
    pthread_mutex_lock(&T.lock); if (T.n) {
        uint32_t lo = 0, hi = T.n - 1; while (lo < hi) { const uint32_t m = (lo + hi + 1) / 2; if (tape_at(m)->t <= T.view) lo = m; else hi = m - 1; }
        const tape_frame *a = tape_at(lo), *b = lo + 1 < T.n ? tape_at(lo + 1) : a; float u = b->t > a->t ? fminf(fmaxf((T.view - a->t) / (b->t - a->t), 0), 1) : 0;
        { float d = 0; for (int j = 0; j < 3; j++) d += (b->at[0][j] - a->at[0][j]) * (b->at[0][j] - a->at[0][j]); if (b->nb != a->nb || b->nr != a->nr || d > 60 * 60 * fmaxf(T.every * T.every * 25, 1)) b = a, u = 0; } /* set back onto the track: a jump, not a flight */
        o->nb = a->nb; o->nr = a->nr; o->state = a->state; o->inside = a->inside; o->clock = a->clock + (b->clock - a->clock) * u; A.me = a->along; o->roost = 0; o->intro = 0; o->wrecked = 0; memset(o->fade, 0, sizeof o->fade); memcpy(&o->hud, a->hud, TAPE_HUD); o->hud.lap_time += (b->clock - a->clock) * u / 60; o->hud.race_time += (b->clock - a->clock) * u / 60;
        const float *x = (const float*)&a->cam, *y = (const float*)&b->cam; float* z = (float*)&o->cam; for (unsigned i = 0; i < sizeof(rx_camera) / 4; i++) z[i] = x[i] + (y[i] - x[i]) * u; for (int i = 1; i < 4; i++) { float* v = z + 3 * i; const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 0.1f) v[0] /= l, v[1] /= l, v[2] /= l; } if (a->inside != b->inside) o->cam = a->cam;
        for (int i = 0; i < a->nb + a->nr; i++) { const int part = i >= a->nb; const int16_t *g = a->q[i], *h = b->q[i]; float q[4], p[3], d = 0; for (int j = 0; j < 4; j++) d += (float)g[j] * h[j]; const float w = d < 0 ? -u : u; for (int j = 0; j < 4; j++) q[j] = g[j] * (1 - u) + h[j] * w; for (int j = 0; j < 3; j++) { const float s = a->at[part][j] + g[4 + j] / 128.0f; p[j] = s + (b->at[part][j] + h[4 + j] / 128.0f - s) * u; } ai_matrix(q, p, part ? o->rider[i - a->nb] : o->bike[i]); }
    }
    pthread_mutex_unlock(&T.lock);
}
/* The original's four driving cameras, from where they stand on the average (measured with tools/replay.c, CAMS=1): the core's own cannot be changed in a replay, the race would go another way */
static void tape_camera(shot* o, int which, float dt) {
    typedef struct { float back, up, pitch, fov; } view; static const view BIKE[4] = {{11.7f, 2.9f, 0.09f, 0.97f}, {13.1f, 4.0f, 0.15f, 1.01f}, {12.8f, 4.8f, 0.16f, 1}, {-0.4f, 3.35f, 0.18f, 1.05f}}, ATV[4] = {{12.3f, 2.5f, 0.09f, 0.96f}, {13.2f, 4.0f, 0.15f, 1.1f}, {12.7f, 4.3f, 0.16f, 1.1f}, {-0.1f, 2.8f, 0.2f, 1.05f}},
        UTV[4] = {{14.3f, 3.6f, 0.16f, 0.95f}, {14.5f, 4.3f, 0.16f, 0.99f}, {14.6f, 4.8f, 0.14f, 1.01f}, {-6.5f, 3.2f, 0.09f, 1.12f}}, BUGGY[4] = {{18.2f, 3.6f, 0.16f, 0.96f}, {18.6f, 5.3f, 0.16f, 1.03f}, {18.4f, 5.2f, 0.16f, 0.98f}, {-7, 2.3f, 0.03f, 1.12f}}, TRUCK[4] = {{14.5f, 3.6f, 0.15f, 0.96f}, {15.3f, 4.8f, 0.16f, 1.04f}, {14.8f, 5.0f, 0.15f, 1}, {-5, 2.1f, 0.05f, 1.12f}};
    const view* V = T.kind == 1 ? ATV : T.kind == 7 ? UTV : T.kind == 5 ? BUGGY : T.kind == 3 ? TRUCK : BIKE;
    static float way[2], was[3]; const float* m = o->bike[0]; rx_camera* c = &o->cam; const float cp = cosf(V[which].pitch), sp = sinf(V[which].pitch); o->inside = which == 3; c->fov = V[which].fov; c->near_plane = which == 3 ? 0.5f : 2;
    if (which == 3) { for (int j = 0; j < 3; j++) { c->position[j] = m[12 + j] + m[4 + j] * V[3].up - m[8 + j] * V[3].back; c->right[j] = m[j]; c->forward[j] = m[8 + j] * cp - m[4 + j] * sp; c->up[j] = m[4 + j] * cp + m[8 + j] * sp; } return; }
    const float l = sqrtf(m[8] * m[8] + m[10] * m[10]), dx = m[12] - was[0], dy = m[13] - was[1], dz = m[14] - was[2]; memcpy(was, m + 12, 12); if (l > 0.3f) { const float k = dx * dx + dy * dy + dz * dz > 400 || (!way[0] && !way[1]) ? 1 : 1 - expf(-5 * dt); way[0] += (m[8] / l - way[0]) * k; way[1] += (m[10] / l - way[1]) * k; }
    const float n = sqrtf(way[0] * way[0] + way[1] * way[1]); const float zx = n > 0.01f ? way[0] / n : 0, zz = n > 0.01f ? way[1] / n : 1;
    c->position[0] = m[12] - zx * V[which].back; c->position[2] = m[14] - zz * V[which].back; c->position[1] = fmaxf(m[13] + V[which].up, ground_at(c->position[0], c->position[2]) + 1.5f);
    c->right[0] = zz; c->right[1] = 0; c->right[2] = -zx; c->forward[0] = zx * cp; c->forward[1] = -sp; c->forward[2] = zz * cp; c->up[0] = zx * sp; c->up[1] = cp; c->up[2] = zz * sp;
}
/* the drawing side: what is to be seen instead of the newest */
static shot* tape_show(shot* o) {
    static shot s; static double last; const double now = now_ms(); const float dt = fminf(last ? (now - last) / 1000 : 0, 0.1f); last = now; static int was, me; if (!T.back) { if (was) A.me = me; me = A.me; } was = T.back; const int own = T.cam && o->nb > 0 && !o->intro && o->state >= 1 && o->state <= 3; if (!T.back && !own) return o;
    memcpy(&s, o, offsetof(shot, live)); memcpy(s.live, o->live, o->nl * sizeof *o->live); memcpy(&s.cam, &o->cam, sizeof s - offsetof(shot, cam)); if (T.back) tape_get(&s); if (T.cam) tape_camera(&s, T.cam - 1, dt); return &s;
}
static void tape_move(float by) {
    float to = (T.back ? T.view : fmaxf(T.time, T.want)) + by; const float first = tape_first(); if (to > T.total) to = T.total;
    if (to < T.time && T.n) { T.view = fmaxf(to, first); T.want = 0; T.back = 1; } else if (to >= T.time) { T.back = 0; if (!RP.done) T.want = to; }
}
static void tape_text(int x, int y, float size, uint32_t color, const char* t) { ui_say(t, 34 * size, x * (4 / 3.0f), (y - 19 * size) * (4 / 3.0f), color); gfx_flat(); depth(SCE_GXM_DEPTH_FUNC_ALWAYS, 1); }
static void tape_time(char* o, size_t n, float t) { t = fmaxf(t - tape_first(), 0); snprintf(o, n, "%d:%04.1f", (int)(t / 60), t - 60 * (int)(t / 60)); }
static int replay_leave(const char* why) {
    if (RP.wrong) { const uint32_t one = 1; FILE* f = fopen(RP.path, "r+b"); if (f) { fseek(f, offsetof(replay_head, bad), SEEK_SET); fwrite(&one, 4, 1, f); fclose(f); } }
    say("replay over: %s after %u of %u steps", why, (unsigned)RP.note_room, (unsigned)RP.h.steps); FILE* f = fopen(DIR "at_replays", "w"); if (f) fclose(f); return 2;
}
/* the picture while one plays; 2: back to the list. Any button brings the controls up, and only their Exit leaves */
static int replay_ui(const shot* o, unsigned keys, float dt) {
    static int select_was = 1; SceCtrlData c; memset(&c, 0, sizeof c); c.lx = 128; sceCtrlPeekBufferPositive(0, &c, 1); const int fast = (c.buttons & SCE_CTRL_RTRIGGER) != 0, fine = (c.buttons & SCE_CTRL_LTRIGGER) != 0, select = (c.buttons & SCE_CTRL_SELECT) != 0; RP.fast = fast || g_script_fast;
    if (RP.wrong) return replay_leave("not the same");
    float dir = c.buttons & SCE_CTRL_RIGHT ? 1 : c.buttons & SCE_CTRL_LEFT ? -1 : (c.lx - 128) / 127.0f; if (fabsf(dir) < 0.3f) dir = 0; T.still += dt; T.idle += dt; T.told += dt;
    if (keys & UI_MISC) { T.cam = (T.cam + 1) % 5; T.told = 0; sfx_ui("Accept"); }
    const unsigned any = (keys & ~(unsigned)UI_MISC) | (select && !select_was ? 1u << 31 : 0); select_was = select; if (any || dir) T.idle = 0;
    if (!T.open) { if (any) { T.open = 1; T.row = 0; T.held = 0; sfx_ui("Accept"); } }
    else {
        if (keys & (UI_UP | UI_DOWN)) { T.row ^= 1; sfx_ui("UpDownDirectional"); }
        if ((keys & UI_ACCEPT && T.row) ) { sfx_ui("Accept"); return replay_leave(T.ended ? "the end, and left" : "left"); }
        if (keys & (UI_ACCEPT | UI_START)) { T.pause ^= 1; if (RP.done && !T.back) T.pause = 0, T.view = tape_first(), T.back = T.n > 0; sfx_ui("Accept"); } /* at the end: from the start again */
        if (keys & UI_BACK) { T.open = 0; sfx_ui("Back"); }
        float by = 0; if (keys & (UI_LEFT | UI_RIGHT)) by = (keys & UI_RIGHT ? 1 : -1) * (fine ? 0.2f : 2), T.held = 0; else if (dir) { T.held += dt; if (T.held > 0.3f) by = dir * dt * (fine ? 1.5f : T.held < 2 ? 12 : 30); } else T.held = 0;
        if (by) { tape_move(by); T.still = 0; }
    }
    if (T.back && !T.pause && T.still > 0.25f) { T.view += dt * (fast ? 4 : 1); if (T.view >= T.time) T.back = 0; }
    if (RP.done && !T.back && !T.ended) { T.ended = 1; T.open = 1; T.idle = 0; T.row = 0; say("replay: the end after %u of %u steps", (unsigned)RP.note_room, (unsigned)RP.h.steps); } const int stopped = T.pause || (RP.done && !T.back);
    if (T.open && !stopped && T.idle > 5) T.open = 0;
    if (!g_set.hud && (!o->hud.valid || (o->hud.state >= 1 && o->hud.state < 4))) ui_hud_draw(&o->hud, stopped ? 0 : dt); if (o->intro) ui_intro_draw(dt); else ui_intro_hide();
    static float shown; shown += dt; gfx_flat(); depth(SCE_GXM_DEPTH_FUNC_ALWAYS, 1); const uint32_t white = 0xffffffff, grey = 0xffa0a0a0, gold = 0xff4ac0f0; char a[24], b[24];
    static const char* const VIEW[5] = {"Camera: as ridden", "Camera: Visual", "Camera: Gameplay", "Camera: User", "Camera: First Person"}; if (T.told < 2.5f && shown > 2.6f) { vita2d_draw_rectangle(340, 6, 280, 34, 0xa0000000); tape_text(356, 30, 1, white, VIEW[T.cam]); }
    if (!T.open) { if (shown < 6) { vita2d_draw_rectangle(0, 512, 960, 32, 0xa0000000); tape_text(24, 535, 0.9f, white, "Replay      Any button: controls      Triangle: camera"); } return 0; }
    const float at = T.back ? T.view : T.time, first = tape_first(), all = fmaxf(T.total - first, 0.1f); 
    #define TAPE_X(t) (560 * fminf(fmaxf(((t) - first) / all, 0), 1))
    vita2d_draw_rectangle(0, 440, 960, 104, 0xb0000000); tape_text(48, 478, 1.1f, T.row ? grey : gold, stopped ? "Play" : "Pause"); tape_text(48, 512, 1.1f, T.row ? gold : grey, "Exit");
    vita2d_draw_rectangle(200, 470, 560, 6, 0xff303030); vita2d_draw_rectangle(200, 470, TAPE_X(T.time), 6, 0xff707070); vita2d_draw_rectangle(200, 470, TAPE_X(at), 6, gold); vita2d_draw_rectangle(198 + TAPE_X(at), 464, 4, 18, white); if (T.want > T.time) vita2d_draw_rectangle(198 + TAPE_X(T.want), 464, 4, 18, gold);
    tape_time(a, sizeof a, at); tape_time(b, sizeof b, T.total); tape_text(130, 480, 0.9f, white, a); tape_text(776, 480, 0.9f, white, b); if (T.want > T.time) tape_text(848, 480, 0.8f, gold, "going there");
    tape_text(200, 508, 0.8f, grey, "Left / Right: move      hold L: finer      hold R: faster"); tape_text(200, 532, 0.8f, grey, "Cross: choose      Circle: hide      Triangle: camera"); return 0;
}
