/* ---- the practice lot ----
 * While an event loads, the original lets you ride a floodlit lot (its UI_Compound), then says "Begin Event"; Start begins it. A second core (names with
 * L_: compat/rx_vita_lot.c) rides it on the Vita's third processor while the first loads the event on the second and this one draws. The lot has
 * its own art and memory; all of it is given back before the race is set up. Online it says so once everyone has loaded, and whoever
 * presses Start begins it for all. */
#include <psp2/io/stat.h>
#include "../sound/race.h"
#include "../compat/rx_vita_lot.h"
#include "../compat/rx_vita_big.h"
#define L_CORE(f) extern __typeof__(f) L_##f
L_CORE(rx_session_create); L_CORE(rx_session_destroy); L_CORE(rx_session_advance_dt); L_CORE(rx_session_get_state); L_CORE(rx_session_set_input); L_CORE(rx_session_bike); L_CORE(rx_session_camera); L_CORE(rx_session_last_error);
L_CORE(rx_session_solids); L_CORE(rx_session_body); L_CORE(rx_session_solid_body); L_CORE(rx_session_solid_like); L_CORE(rx_session_solid_hit); L_CORE(rx_session_set_vehicle); L_CORE(rx_session_profile_import); L_CORE(rx_session_bike_pose); L_CORE(rx_session_rider_pose); L_CORE(rx_session_onboard_state); L_CORE(rx_vita_terrain); L_CORE(rx_session_terrain_heights);
extern float L_rx_vita_aside; L_CORE(rx_session_vehicle_audio); L_CORE(rx_session_sound); L_CORE(rx_session_vehicle_audio_finished); L_CORE(rx_session_first_person_view);
extern int L_rx_session_test_drive_start(struct rx_session* s, void* options), L_rx_trim, L_rx_trim_early; extern uint32_t L_rx_vita_stray_bytes(void);
extern __typeof__(lot_borrow) L_lot_borrow; extern __typeof__(lot_settle) L_lot_settle; int rx_mem_init(void); uint8_t* rx_vita_range(uint32_t at); extern void (*rx_vita_leaving)(void);
static struct { volatile int on, begun, settled, riding, set, failed, gone, no_event, quit, loaded, go, art_done, art_ok, late; pool pictures; SceUID room; uint8_t* at; uint32_t left, size; track_art* track; } g_lot = {.room = -1, .pictures = {0, 0, SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 0, 1}};
#define LOT_SET(x, v) __atomic_store_n(&g_lot.x, v, __ATOMIC_RELEASE)
#define LOT_GET(x) __atomic_load_n(&g_lot.x, __ATOMIC_ACQUIRE)

static char g_lot_error[96];
#define LOT_BAD(...) (snprintf(g_lot_error, sizeof g_lot_error, __VA_ARGS__), say("lot: %s", g_lot_error))
/* the 26 MB that lie apart from the game's memory: the race's sounds get them after the lot */
static int lot_room(void) {
    void* b = NULL; int mb = 26; /* where something else holds a little of it, the heap gives the rest */
    for (; mb >= 20; mb--) if ((g_lot.room = sceKernelAllocMemBlock("lot", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, mb << 20, NULL)) >= 0) break;
    if (g_lot.room < 0 || sceKernelGetMemBlockBase(g_lot.room, &b) < 0) { say("no practice lot: its memory is taken (%#x)", (unsigned)g_lot.room); g_lot_why = "Practice lot: its memory is in use"; return 0; }
    if (mb < 26) say("lot: %d of its 26 MB lie apart", mb); g_lot.size = mb << 20;
    g_lot.at = b; g_lot.left = g_lot.size; sound_in_heap = 1; return 1;
}
static void lot_room_free(void) { if (g_lot.room >= 0) sceKernelFreeMemBlock(g_lot.room); g_lot.room = -1; g_lot.left = 0; sound_in_heap = 0; }
static void* lot_take(uint32_t n) { n = (n + 63) & ~63u; if (n <= g_lot.left) { void* p = g_lot.at; g_lot.at += n; g_lot.left -= n; return p; } return memalign(64, n); }
static void lot_drop(void* p) { void* b = NULL; sceKernelGetMemBlockBase(g_lot.room, &b); if ((uint8_t*)p < (uint8_t*)b || (uint8_t*)p >= (uint8_t*)b + g_lot.size) free(p); }
/* its art; the program brings one too */
static int lot_pack(track_art* a) {
    if (pack_open(DIR "lot.pack", a, &g_lot.pictures, &g_lot.pictures, 0)) return 1; pool_free(&g_lot.pictures); if (pack_open("app0:lot.pack", a, &g_lot.pictures, &g_lot.pictures, 0)) return 1;
    say("no practice lot: lot.pack cannot be read"); g_lot_why = "Practice lot: lot.pack cannot be read"; pool_free(&g_lot.pictures); return 0;
}
static int lot_art(void) {
    if (g_pre.on) { art_use(&g_pre.a); g_here = &g_lot.pictures; return 1; }
    track_art a; if (!lot_pack(&a)) { lot_room_free(); return 0; }
    if (!rx_mem_init() || heap_free() < g_lot_least) { say("no practice lot: only %u KB of the heap free", (unsigned)(heap_free() >> 10)); g_lot_why = "Practice lot: not enough memory"; art_free(&a); pool_free(&g_lot.pictures); lot_room_free(); return 0; }
    art_use(&a); g_here = &g_lot.pictures; g_lot.on = 1; return 1;
}

/* the event's thread: started up, as far as the lot's core has to be too; and loaded */
static void lot_event_begun(void) { if (!g_lot.on || g_lot.begun) return; LOT_SET(begun, 1); while (!LOT_GET(settled) && !LOT_GET(failed)) sceKernelDelayThread(1000); }
/* the event's core could not start and gives its memory back, part of which the lot's is starting up in: the lot's goes first */
static void lot_no_event(void) { LOT_SET(no_event, 1); while (!LOT_GET(gone)) sceKernelDelayThread(1000); }
static void lot_event_loaded(void) { if (!g_lot.on) return; LOT_SET(loaded, 1); while (!LOT_GET(go) && !g_quit) sceKernelDelayThread(2000); }

static int lot_first_person(struct rx_session* s) { return L_rx_session_first_person_view(s); }
static void lot_hand_over(struct rx_session* s, int* mine, float dt) {
    shot* o = &g_shot[*mine]; o->state = L_rx_session_get_state(s); o->nb = L_rx_session_bike_pose(s, o->bike[0], 96); o->nr = L_rx_session_rider_pose(s, o->rider[0], 96); o->nl = 0; L_rx_session_camera(s, &o->cam); L_rx_session_bike(s, &o->b);
    if (g_online && o->nb > 0 && o->nr > 0) { static double told; if (now_ms() - told > 95) { told = now_ms(); net_lot_state(o->bike, o->rider); } }
    rx_onboard_state on; memset(&on, 0, sizeof on); o->roost = !L_rx_session_onboard_state(s, &on) && on.valid && !on.wrecked && on.contacts_valid && on.rear_grounded ? fminf(fmaxf(o->b.inputs[0], 0), 1) * fminf(fmaxf(o->b.speed / 20.0f, 0.35f), 1) : 0; o->wrecked = on.valid && on.wrecked;
    sound_race(s, dt, &o->cam, o->nr ? o->rider[0] + 12 : NULL); *mine = __atomic_exchange_n(&g_wait, *mine | 4, __ATOMIC_ACQ_REL) & 3;
}
/* the others of a multiplayer race who are on the lot too: loaded once the track's art is in, which goes first; the race has them then */
static void lot_others(uint32_t tick, const float vp[16]) {
    static double tried; SceKernelFreeMemorySizeInfo m = {sizeof m}; if (A.n < g_online - 1 && LOT_GET(art_done) && now_ms() - tried > 500 && sceKernelGetFreeMemorySize(&m) >= 0) { /* blocks of 2 MB; the end of one may be too small for a picture */
        tried = now_ms(); const uint32_t have = g_vram.left + (m.size_cdram & ~((2u << 20) - 1)), waste = 384u << 10; online_load(1, have > waste ? have - waste : 0); }
    for (int i = 0; i < A.n; i++) {
        rival* v = &A.v[i]; const ai_rider* r = &A.r[i]; float t, q[4], p[3]; v->shown = 0; if (!net_lot_between(N.who[i], &N.a, &N.b, &t)) { v->bike[13] = 1e9f; continue; } /* nothing to touch */
        for (uint32_t n = 0; n < r->nb + r->nr; n++) {
            const int part = n >= r->nb; const int16_t *x = N.a.q + 7 * n, *y = N.b.q + 7 * n; float d = 0; for (int j = 0; j < 4; j++) d += (float)x[j] * y[j]; const float u = d < 0 ? -t : t; for (int j = 0; j < 4; j++) q[j] = x[j] * (1 - t) + y[j] * u;
            for (int j = 0; j < 3; j++) { const float s = N.a.at[part][j] + x[4 + j] / 128.0f; p[j] = s + (N.b.at[part][j] + y[4 + j] / 128.0f - s) * t; } ai_matrix(q, p, part ? v->mr[r->node[1][n - r->nb]] : v->mb[r->node[0][n]]);
            if (!n) { memcpy(v->bike, v->mb[r->node[0][0]], 64); const float *b = v->bike, lo[3] = {b[12] - 6, b[13] - 5, b[14] - 6}, hi[3] = {b[12] + 6, b[13] + 8, b[14] + 6}, dx = b[12] - g_eye[0], dz = b[14] - g_eye[2]; if (outside(vp, lo, hi)) break; v->shown = dx * dx + dz * dz < 70 * 70 ? 1 : 2; }
        }
        { static double said[RIVALS]; const double now = now_ms(); if (now - said[i] > 5000) { said[i] = now; const float* w = v->mb[r->node[0][0]]; say("lot: rider %d at %.0f %.0f %.0f, %.0f ft from our camera%s", i, w[12], w[13], w[14], sqrtf((w[12] - g_eye[0]) * (w[12] - g_eye[0]) + (w[14] - g_eye[2]) * (w[14] - g_eye[2])), v->shown ? ", drawn" : ", out of view"); } }
        static int seen; if (v->shown && !(seen >> i & 1)) seen |= 1 << i, say("lot: rider %d is here, at %.0f %.0f %.0f", i, v->bike[12], v->bike[13], v->bike[14]);
    }
}
/* the race counts from nothing again, and nobody has touched anybody yet */
static void lot_contact_over(void) { net_on_lot(0); g_bump.due = 0; A.safe = 0; for (int i = 0; i < A.n; i++) { A.v[i].cool = 0; memset(A.v[i].push, 0, sizeof A.v[i].push); memset(A.v[i].vel, 0, sizeof A.v[i].vel); } }
static uint32_t g_lot_steps, g_lot_us, g_lot_worst;
/* The core gives up by abort(). The lot's own: only the lot ends. The event's, while it loads: the race is started again with less (guard_loading) */
extern _Noreturn void __real_abort(void);
_Noreturn void __wrap_abort(void) {
    if (g_lotter) { LOT_BAD("out of memory"); g_lotter_id = 0; LOT_SET(failed, 1); LOT_SET(settled, 1); LOT_SET(gone, 1); pthread_exit(NULL); }
    if (g_loader) { say("the event's loading was given up: out of memory"); g_failed = 1; pthread_exit(NULL); }
    __real_abort();
}
static void* lot_run(void* unused) {
    g_lotter_id = sceKernelGetThreadId();
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_2); __asm__ volatile("vmsr fpscr, %0" ::"r"(g_fpscr)); const ev_choice* c = &g_choice.ev; int mine = 0;
    L_lot_borrow(rx_vita_range(0x10000000u + (160u << 20)), rx_vita_range, lot_take, lot_drop); pre_behind(); struct rx_session* s = L_rx_session_create(DIR "game");
    if (!s) { say("lot: no session: %s", L_rx_session_last_error(NULL)); LOT_SET(failed, 1); return NULL; }
    while (!LOT_GET(begun) && !LOT_GET(no_event) && !g_failed) sceKernelDelayThread(1000);
    if (LOT_GET(no_event) || g_failed) { LOT_BAD("the event could not start"); L_rx_session_destroy(s); LOT_SET(failed, 1); return NULL; }
    const double t = now_ms(); lot_facts f; const int ok = L_lot_settle(&f); say("lot: started up after %.1f s; %.1f MB of its own in %d runs, %d pieces unlike, %.0f ms", now_ms() / 1000, f.bytes / 1048576.0, f.runs, f.unlike, now_ms() - t);
    if (!ok) { LOT_BAD("no memory"); LOT_SET(failed, 1); L_rx_session_destroy(s); return NULL; } LOT_SET(settled, 1);
    pre_wait();
    if (g_choice.ncells) L_rx_session_profile_import(s, g_cells, g_choice.ncells); if (c->equip) L_rx_session_set_vehicle(s, c->vehicle_owner, c->vehicle_id);
    if (g_online) { static const float aside[] = {-4, 4, -12, 12}; L_rx_vita_aside = aside[net_slot() & 3]; } /* side by side at the start place: the lot's other three are up to 700 ft away, and nobody saw anybody */ if (L_rx_session_test_drive_start(s, NULL)) { LOT_BAD("%s", L_rx_session_last_error(s)); goto out; } L_rx_trim = 21; L_rx_trim_early = 17 | 32; rx_camera cam;
    for (int i = 0; i < 400 && !(L_rx_session_get_state(s) == RX_SESSION_RACING && !L_rx_session_camera(s, &cam)); i++) if (L_rx_session_advance_dt(s, 1 / 60.0f)) { LOT_BAD("%s", L_rx_session_last_error(s)); goto out; }
    g_terrain = L_rx_vita_terrain; g_heights = L_rx_session_terrain_heights; if (!heights_setup(s)) goto out;
    static const core_calls calls = {L_rx_session_vehicle_audio, L_rx_session_sound, L_rx_session_vehicle_audio_finished, lot_first_person}; sound_lot_open(s, &calls);
    static const solid_core solids = {L_rx_session_solids, L_rx_session_body, L_rx_session_solid_body, L_rx_session_solid_like, L_rx_session_solid_hit, L_rx_session_bike_pose};
    lot_hand_over(s, &mine, 1 / 60.0f); LOT_SET(riding, 1); double last = now_ms(), owed = 0; const double one = 1000 / 60.0; rx_pad pad[4]; memset(pad, 0, sizeof pad);
    for (int tick = 0; !LOT_GET(quit); tick++) {
        double t0 = now_ms(); owed += t0 - last; last = t0; if (owed > 4 * one) owed = 4 * one; if (owed < one) { sceKernelDelayThread((SceUInt)((one - owed) * 1000) + 50); tick--; continue; }
        const double dt = owed > 1.25 * one ? owed : one; owed -= dt; read_pad(&pad[0]); if (g_script_gas) pad[0].right_trigger = 200, pad[0].lx = (int16_t)(12000 * sinf(tick * 6.2831853f / 240));
        if (g_script_gas && g_chase && A.n && A.v[0].bike[13] < 1e8f) { const float *at = g_shot[mine].bike[0], *b = A.v[0].bike; if (tick) { static float m[16]; rx_bike_state me; if (!L_rx_session_bike(s, &me)) { memcpy(m, at, 64); memcpy(m + 12, me.position[0], 12); } const float dx = b[12] - m[12], dz = b[14] - m[14], turn = atan2f(dx * m[0] + dz * m[2], dx * m[8] + dz * m[10]), x = turn * 45000; pad[0].lx = x > 32000 ? 32000 : x < -32000 ? -32000 : x; pad[0].right_trigger = fabsf(turn) < 0.4f ? 200 : 45; } } /* testing: at the other player */
        solids_step(&solids, s, 1, tick); L_rx_session_set_input(s, NULL, pad, 1); if (L_rx_session_advance_dt(s, (float)(dt / 1000))) { say("lot: step %d: %s", tick, L_rx_session_last_error(s)); break; } slower(t0); lot_hand_over(s, &mine, dt / 1000);
        if (!(tick % 300)) say("lot: step %d, at %.0f %.0f %.0f, %.0f fast, worst %.1f ms", tick, g_shot[mine].b.position[0][0], g_shot[mine].b.position[0][1], g_shot[mine].b.position[0][2], g_shot[mine].b.speed, g_lot_worst / 1000.0);
        const uint32_t us = (uint32_t)((now_ms() - t0) * 1000); g_lot_steps++; g_lot_us += us; if (us > g_lot_worst) g_lot_worst = us;
    }
    L_rx_session_destroy(s); return NULL;
out: LOT_SET(failed, 1); if (!LOT_GET(settled)) LOT_SET(settled, 1); L_rx_session_destroy(s); return NULL;
}
static void* lot_game(void* unused) { lot_run(NULL); LOT_SET(gone, 1); return NULL; }
/* The track's art, into pools that can be given back: a few tracks' does not fit beside the lot's, and is read once the lot is gone. */
static void lot_art_read(void) {
    SceIoStat st; SceKernelFreeMemorySizeInfo m; memset(&m, 0, sizeof m); m.size = sizeof m; const int known = sceIoGetstat(track_path(), &st) >= 0 && sceKernelGetFreeMemorySize(&m) >= 0;
    /* too large to lie beside the lot whole: the race would have made its pictures smaller anyway, so that is done now, and nothing is left to read once the event begins */
    const int whole = !known || (uint64_t)(m.size_cdram + m.size_user) >= (uint64_t)st.st_size; if (!whole) { g_art_more = g_lot.pictures.total - (6u << 20); /* some to spare for the others on the lot */ say("lot: the track's art is made smaller beside it (%u KB, %u free, %u more later)", (unsigned)(st.st_size >> 10), (unsigned)((m.size_cdram + m.size_user) >> 10), (unsigned)(g_art_more >> 10)); }
    const int in = pack_open(track_path(), g_lot.track, &g_track_pool, &g_track_pool, whole ? 0 : 2); g_art_more = 0;
    if (in) { /* what is left of its last blocks is for the race */
        if (g_track_pool.left > g_vram.left) g_vram.at = g_track_pool.at, g_vram.left = g_track_pool.left; if (g_track_spill.left > g_spill.left) g_spill.at = g_track_spill.at, g_spill.left = g_track_spill.left; g_lot.art_ok = 1; return;
    } else { say("lot: the track's art comes after it: no room beside it"); pool_free(&g_track_pool); pool_free(&g_track_spill); }
    g_lot.late = g_lot.art_ok = 1;
}
/* the track's art, beside the lot: waits for the card and copies, on the event's processor */
static void* lot_track(void* unused) {
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_1); sceKernelChangeThreadPriority(sceKernelGetThreadId(), 0x100000a0 - 0x10000000 - 1); while (!LOT_GET(set)) sceKernelDelayThread(5000); /* the lot takes its memory first: the track's art can do with main memory for the rest */
    lot_art_read(); LOT_SET(art_done, 1); return NULL;
}

/* how far the event is, as on the loading page: the event's own part, and the track's art. Loaded here and not yet everywhere: the original's words for that */
static float g_lot_bar; static void lot_bar(int ready) {
    if (ready) { if (g_online) ui_lot_wait(); return; } const float event = LOT_GET(loaded) ? 1 : g_bar == 0.35f ? 0.35f + 0.25f * fminf((g_reads - g_reads_from) / 1200.0f, 1) : g_bar, art = LOT_GET(art_done) ? 1 : g_art_part, to = 0.6f * event + 0.4f * art; if (to > g_lot_bar) g_lot_bar = fminf(to, g_lot_bar + 0.01f);
    vita2d_draw_rectangle(280, 520, 400, 4, 0xff303030); vita2d_draw_rectangle(280, 520, 400 * g_lot_bar, 4, 0xffffffff);
}
/* after the event's thread has started. Draws the lot until the event begins; 0: the track's art is not there */
static int lot_ride(track_art* track) {
    g_lot.track = track; pthread_t lot, art; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 512 << 10); const double began = now_ms(); double ready_at = 0;
    __atomic_store_n(&g_lot_up, 1, __ATOMIC_RELEASE); /* from its first request on the reserve is there for it */
    if (g_pre.on) lot = g_pre.lot; else if (pthread_create(&lot, &at, lot_game, NULL)) { LOT_SET(failed, 1); LOT_SET(gone, 1); lot = 0; } pthread_attr_setstacksize(&at, 256 << 10); if (pthread_create(&art, &at, lot_track, NULL)) { art = 0; if (!pack_open(track_path(), track, &g_vram, &g_ram, 1)) return 0; g_lot.art_ok = 1; LOT_SET(art_done, 1); }
    while (!LOT_GET(riding) && !LOT_GET(failed) && !g_failed && !g_lot_go) { bar(g_bar); sceKernelDelayThread(50000); }
    if (g_lot_go && !LOT_GET(riding)) say("lot: not begun, the event was refused memory (%u KB)", (unsigned)(g_short[0].n >> 10)), g_lot_why = "Practice lot: closed, the race needs its memory";
    if (LOT_GET(failed) && !g_lot_why) { static char t[128]; snprintf(t, sizeof t, "Practice lot: it could not start (%.80s)", g_lot_error[0] ? g_lot_error : "no thread, or no heights"); g_lot_why = t; say("%s", t); }
    if (LOT_GET(riding) && !g_failed && !g_lot_go) {
        if (!ground_setup()) { say("lot: no memory for the ground"); LOT_SET(failed, 1); } ui_lot_open(&g_choice); net_on_lot(1); LOT_SET(set, 1); vita2d_set_clear_color(0xff000000); int mine = 2, pictures = 0, told = 0; double worst = 0, cpu = 0, shown = now_ms(); const double first = shown; double last = 0;
        const struct mallinfo mi = mallinfo(); say("lot: riding after %.1f s; art %u KB, heap free %u KB", first / 1000, (unsigned)(g_lot.pictures.total >> 10), (unsigned)(((unsigned)_newlib_heap_size_user - mi.uordblks) >> 10));
        for (;;) {
            for (int k = 0; k < 100 && !(__atomic_load_n(&g_wait, __ATOMIC_ACQUIRE) & 4) && !LOT_GET(failed); k++) sceKernelDelayThread(500);
            if (__atomic_load_n(&g_wait, __ATOMIC_ACQUIRE) & 4) mine = __atomic_exchange_n(&g_wait, mine, __ATOMIC_ACQ_REL) & 3;
            const int ready = LOT_GET(loaded) && LOT_GET(art_done); if (ready && !told++) { loading_mark(0); /* closed from here on, nothing went wrong */ g_script_ready = 1; ready_at = now_ms(); struct mallinfo m = mallinfo(); SceKernelFreeMemorySizeInfo f = {sizeof f}; sceKernelGetFreeMemorySize(&f); say("lot: event ready after %.1f s; video %u KB free, main %u, heap %u", ready_at / 1000, (unsigned)((f.size_cdram + g_vram.left) >> 10), (unsigned)(f.size_user >> 10), (unsigned)(((unsigned)_newlib_heap_size_user - m.uordblks) >> 10)); }
            if (g_lot_go) { say("lot: put away early, the event was refused memory (%u KB; %u of %u KB used)", (unsigned)(g_short[0].n >> 10), (unsigned)(g_short[0].used >> 10), (unsigned)(_newlib_heap_size_user >> 10)); g_lot_why = "Practice lot: closed, the race needs its memory"; break; }
            if (!ready && !g_held && !(pictures % 8) && (unsigned)_newlib_heap_size_user - mallinfo().uordblks < 1000u << 10) { say("lot: put away early, the event needs its memory"); g_lot_why = "Practice lot: closed, the race needs its memory"; break; }
            if (g_starve) net_starve = now_ms() - first < g_starve * 1000.0; const unsigned keys = menu_keys(); if (ready && g_online) net_lot_loaded(); const int begin = !ready ? 0 : g_online ? net_lot() : 1; if (begin && keys & UI_START && g_online) net_lot_begin();
            if (g_failed || LOT_GET(failed) || (LOT_GET(art_done) && !g_lot.art_ok) || (begin && (g_online ? begin == 2 : keys & UI_START))) break;
            const double t1 = now_ms(); shot* o = &g_shot[mine]; memcpy(g_eye, o->cam.position, 12); float vp[16]; view_projection(&o->cam, vp); begin_picture(); ground_draw(vp, g_eye); body_draw(&g_me, o->bike, o->nb, o->rider, o->nr, vp); if (g_online) lot_others((uint32_t)((t1 - first) * 0.06), vp), riders_contact(o, (uint32_t)((t1 - first) * 0.06)), riders_draw(vp); scenery_draw(NULL, 0, vp);
            for (uint32_t i = 0; i < g_art.boards; i++) { /* the board's picture is 720 x 376, from its upper left */
                const float (*b)[3] = g_art.board[i]; float m[16] = {0}, mvp[16]; for (int k = 0; k < 3; k++) { m[k] = (b[2][k] - b[3][k]) / 720; m[4 + k] = (b[0][k] - b[3][k]) / 376; m[12 + k] = b[3][k]; } m[10] = 0; m[15] = 1; if (outside(vp, b[0], b[2]) && outside(vp, b[2], b[0])) continue; mul(m, vp, mvp); ui_lot_board(mvp);
            }
            if (o->nb) extras_draw(o->bike[0], o->b.velocity, o->roost, fminf(last ? (t1 - last) / 1000 : 0, 0.1f), vp); last = t1; if (g_online) riders_shade(vp); see_through_draw(); if (begin) ui_lot_draw(); else lot_bar(ready);
            slower(t1); vita2d_end_drawing(); cpu += now_ms() - t1; vita2d_swap_buffers(); g_frame++; pictures++; const double t2 = now_ms(); if (t2 - shown > worst) worst = t2 - shown; shown = t2;
        }
        say("lot: %d pictures in %.1f s (%.0f a second, worst %.0f ms, %.1f ms each to draw); a step %.1f ms, worst %.1f; %u stray", pictures, (now_ms() - first) / 1000, pictures * 1000.0 / (now_ms() - first + 1), worst, cpu / (pictures + 1), g_lot_steps ? g_lot_us / 1000.0 / g_lot_steps : 0, g_lot_worst / 1000.0, (unsigned)L_rx_vita_stray_bytes());
    }
    loading_mark(g_fell + 1); LOT_SET(set, 1); LOT_SET(quit, 1); net_starve = 0; if (lot) pthread_join(lot, NULL); lot_contact_over(); while (!LOT_GET(art_done)) { bar(g_bar); sceKernelDelayThread(50000); } if (art) pthread_join(art, NULL);
    /* everything of the lot's goes before the race is set up */
    memory_say("with the lot");
    vita2d_wait_rendering_done(); for (int i = 0; i < A.n; i++) memset(A.v[i].bike, 0, sizeof A.v[i].bike), A.v[i].shown = 0; ground_forget(); free(over); over = NULL; art_free(&g_art); pool_free(&g_lot.pictures); lot_room_free(); g_here = &g_ram; g_terrain = rx_vita_terrain; g_heights = rx_session_terrain_heights; g_wait = 1; memset(g_shot, 0, sizeof g_shot); guard_again(); __atomic_store_n(&g_lot_up, 0, __ATOMIC_RELEASE);
    memory_say("once the lot is gone");
    if (g_lot.late) g_lot.art_ok = pack_open(track_path(), track, &g_vram, &g_ram, 1);
    if (!g_lot.art_ok) { g_quit = 1; return 0; } art_use(track); LOT_SET(go, 1); { const struct mallinfo m = mallinfo(); say("lot: put away after %.0f ms; largest read not lent %u KB; heap free %u KB, at the least %u", now_ms() - began, rx_vita_unlent >> 10, (unsigned)(((unsigned)_newlib_heap_size_user - m.uordblks) >> 10), (unsigned)(((unsigned)_newlib_heap_size_user - m.arena) >> 10)); } return 1;
}
