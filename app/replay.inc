/* ---- Replays: a race is kept as what went into the game's core: the length of every step, the pad, and what the drawing side gave it (bumps, who is out). The same put in
 * again makes the same race (tools/replay.c), so all of it comes back: the ruts, the falls, the display, the sound. On the way the bike's place is compared with the kept one. ---- */
int rx_vita_seed(uint32_t seed); extern int rx_vita_forest;

static int replay_can(void) { const ev_choice* e = &g_choice.ev; return !g_online && !party() && strcmp(e->activity, "FreeRide") && !e->challenge[0] && !g_secs; }
static void rp_put(const void* d, uint32_t n) {
    if (g_drop_replay && RP.on == 1) { RP.on = 0; say("replay: given up for its memory after %u steps", (unsigned)RP.h.steps); for (unsigned i = 0; i < RP_MOST / RP_BLOCK; i++) free(RP.block[i]), RP.block[i] = NULL; return; }
    const uint8_t* s = d; while (n && RP.on == 1) {
        const uint32_t b = RP.size / RP_BLOCK, o = RP.size % RP_BLOCK, k = n < RP_BLOCK - o ? n : RP_BLOCK - o;
        if (b >= RP_MOST / RP_BLOCK || (!RP.block[b] && !(RP.block[b] = malloc(RP_BLOCK)))) { RP.on = 0; say("replay: no more room after %u steps", (unsigned)RP.h.steps); for (unsigned i = 0; i < RP_MOST / RP_BLOCK; i++) free(RP.block[i]), RP.block[i] = NULL; return; }
        memcpy(RP.block[b] + o, s, k); RP.size += k; s += k; n -= k;
    }
}
static float replay_length(void);
/* before the riders are read: what is to be played, if anything (the menus have left its name) */
static void replay_open(void) {
    char name[64] = ""; FILE* f = fopen(DIR "replay", "r"); if (f) { if (fscanf(f, "%63s", name) != 1) name[0] = 0; fclose(f); sceIoRemove(DIR "replay"); }
    RP.choice = g_choice;
    if (!name[0]) { if (replay_can()) { SceKernelSysClock c; sceKernelGetProcessTime(&c); RP.h.seed = (uint32_t)(c ^ c >> 20) ^ (uint32_t)sceKernelGetSystemTimeWide(); RP.h.riders = g_set.riders; RP.on = 1; } return; }
    snprintf(RP.path, sizeof RP.path, DIR "replays/%s", name); f = fopen(RP.path, "rb"); if (!f || fread(&RP.h, sizeof RP.h, 1, f) != 1 || RP.h.magic != REPLAY_MAGIC) { say("replay %s cannot be read", name); if (f) fclose(f); return; }
    uint8_t* z = malloc(RP.h.packed + 1); RP.all = malloc(RP.h.raw + 1); uLongf got = RP.h.raw; const uint32_t before = sizeof(choice_file) + g_choice.ncells * sizeof(rx_profile_cell);
    if (z && RP.all && fread(z, 1, RP.h.packed, f) == RP.h.packed && uncompress(RP.all, &got, z, RP.h.packed) == Z_OK && got == RP.h.raw && before + RP.h.stream + RP.h.notes * sizeof(rp_note) == got) {
        RP.in = RP.all + before; RP.size = RP.h.stream; RP.note = malloc(RP.h.notes * sizeof(rp_note) + 1); RP.nnotes = RP.h.notes; if (RP.note) { memcpy(RP.note, RP.in + RP.size, RP.nnotes * sizeof(rp_note)); RP.on = 2; g_set.riders = RP.h.riders; T.total = replay_length(); }
    }
    if (RP.on == 2 && RP.h.build < 11) rx_vita_forest = 1; /* the trees were solid then */
    free(z); fclose(f); say(RP.on == 2 ? "replay: %s, %u steps, %u bytes" : "replay: %s is damaged", name, (unsigned)RP.h.steps, (unsigned)RP.size);
}
/* the game's thread, before a step. at: the bike */
static void replay_keep(float dt, const rx_pad* pad, int skip, int bumped, int left, const float* at) {
    if (RP.on != 1) return; if (g_after) { __atomic_store_n(&RP.on, 3, __ATOMIC_RELEASE); return; }
    uint8_t f = 0; const int check = !(RP.h.steps & 63); if (dt != RP.dt) f |= RP_DT; if (memcmp(pad, &RP.pad, sizeof *pad)) f |= RP_PAD; if (skip) f |= RP_SKIP; if (bumped) f |= RP_BUMP; if (left) f |= RP_LEFT; if (RP.camera) f |= RP_CAMERA; if (check) f |= RP_CHECK;
    rp_put(&f, 1); if (f & RP_DT) rp_put(&dt, 4); if (f & RP_PAD) rp_put(pad, sizeof *pad); if (f & RP_BUMP) rp_put(g_bump.dv, 12), rp_put(&g_bump.crash, 4); if (f & RP_LEFT) rp_put(&g_left.left, 4), rp_put(&g_left.out, 4); if (f & RP_CAMERA) rp_put(&RP.camera, 4); if (f & RP_CHECK) rp_put(at, 12);
    RP.dt = dt; RP.pad = *pad; RP.camera = 0; RP.h.steps++;
}
static void rp_get(void* d, uint32_t n) { if (RP.at + n > RP.size) { memset(d, 0, n); RP.at = RP.size; return; } memcpy(d, RP.in + RP.at, n); RP.at += n; }
/* the next step as it was; 0: that was all. *skip: the intro was left there */
static int replay_next(struct rx_session* s, float* dt, rx_pad* pad, int* skip, const float* at) {
    if (RP.at >= RP.size) return 0; uint8_t f; rp_get(&f, 1); if (f & RP_DT) rp_get(&RP.dt, 4); if (f & RP_PAD) rp_get(&RP.pad, sizeof RP.pad); *skip = !!(f & RP_SKIP); *dt = RP.dt; *pad = RP.pad;
    if (f & RP_BUMP) { float dv[3]; int crash; rp_get(dv, 12); rp_get(&crash, 4); rx_session_bump(s, dv, crash); }
    if (f & RP_LEFT) { int32_t v[2]; rp_get(v, 8); rx_vita_left(s, v[0], v[1]); }
    if (f & RP_CAMERA) { int c; rp_get(&c, 4); rx_session_set_driving_camera(s, c - 1); }
    if (f & RP_CHECK) { float p[3]; rp_get(p, 12); if (at && memcmp(p, at, 12) && !RP.wrong) { RP.wrong = 1; say("replay: step %u: %.4f %.4f %.4f, was %.4f %.4f %.4f", (unsigned)RP.note_room, at[0], at[1], at[2], p[0], p[1], p[2]); } }
    RP.note_room++; return 1; /* here the steps played */
}
/* the drawing side: what became of a rival we touched, and the same again */
static void replay_note(uint32_t tick, int rider, int down, const float* fall, float px, float pz) {
    if (RP.on != 1) return; if (RP.nnotes == RP.note_room) { const uint32_t n = RP.note_room ? RP.note_room * 2 : 64; rp_note* p = n <= 8192 ? realloc(RP.note, n * sizeof *p) : NULL; if (!p) return; RP.note = p; RP.note_room = n; }
    rp_note* n = &RP.note[RP.nnotes++]; n->tick = tick; n->rider = rider; n->down = down; memcpy(n->fall, fall, 12); n->push[0] = px; n->push[1] = pz;
}
static void replay_notes(uint32_t tick) {
    for (; RP.note_at < RP.nnotes && RP.note[RP.note_at].tick <= tick; RP.note_at++) { const rp_note* n = &RP.note[RP.note_at]; if (n->rider < 0 || n->rider >= A.n) continue; rival* v = &A.v[n->rider]; if (n->down) v->down = 1, memcpy(v->fall, n->fall, 12); v->push[0] += n->push[0]; v->push[2] += n->push[1]; }
}
/* how it ended, for the list */
static void replay_result(const ui_results* r) {
    RP.h.place = 0; RP.h.of = r->rows; for (int i = 0; i < r->rows; i++) if (r->row[i].local) { RP.h.place = i + 1; const char* c = r->row[i].cell[0]; snprintf(RP.h.result, sizeof RP.h.result, "%s", strncmp(c, "STR_", 4) ? c : ""); }
}
static int rp_pack(z_stream* z, FILE* f, const void* d, uint32_t n, int end) {
    static uint8_t out[16384]; z->next_in = (void*)d; z->avail_in = n; int r;
    do { z->next_out = out; z->avail_out = sizeof out; r = deflate(z, end ? Z_FINISH : Z_NO_FLUSH); if (r == Z_STREAM_ERROR) return 0; const size_t k = sizeof out - z->avail_out; if (k && fwrite(out, 1, k, f) != k) return 0; } while (z->avail_out == 0 || (end && r != Z_STREAM_END)); return 1;
}
/* 1: written */
static int replay_save(void) {
    for (int i = 0; i < 100 && RP.on == 1; i++) sceKernelDelayThread(5000); if (RP.on != 3) return 0;
    sceIoMkdir(DIR "replays", 0777); int n = 1; char path[96]; for (;; n++) { snprintf(path, sizeof path, DIR "replays/%04d.rpl", n); SceIoStat st; if (sceIoGetstat(path, &st) < 0) break; if (n > 9998) return 0; }
    replay_head* h = &RP.h; h->magic = REPLAY_MAGIC; h->build = REPLAY_BUILD; h->bad = 0; h->stream = RP.size; h->notes = RP.nnotes; SceDateTime d; memset(&d, 0, sizeof d); sceRtcGetCurrentClockLocalTime(&d); h->year = d.year; h->month = d.month; h->day = d.day; h->hour = d.hour; h->minute = d.minute;
    snprintf(h->title, sizeof h->title, "%s", RP.choice.title); snprintf(h->place_name, sizeof h->place_name, "%s", RP.choice.place); snprintf(h->activity, sizeof h->activity, "%s", RP.choice.ev.activity); snprintf(h->level, sizeof h->level, "%s", RP.choice.ev.level); RP.choice.go = 0;
    FILE* f = fopen(path, "wb"); if (!f) return 0; z_stream z; memset(&z, 0, sizeof z); int ok = fwrite(h, sizeof *h, 1, f) == 1 && deflateInit2(&z, 6, Z_DEFLATED, 13, 6, Z_DEFAULT_STRATEGY) == Z_OK;
    if (ok) { ok = rp_pack(&z, f, &RP.choice, sizeof RP.choice, 0) && rp_pack(&z, f, g_cells, g_choice.ncells * sizeof *g_cells, 0); for (uint32_t at = 0; ok && at < RP.size; at += RP_BLOCK) ok = rp_pack(&z, f, RP.block[at / RP_BLOCK], RP.size - at < RP_BLOCK ? RP.size - at : RP_BLOCK, 0); ok = ok && rp_pack(&z, f, RP.note, RP.nnotes * sizeof(rp_note), 1); h->raw = z.total_in; h->packed = z.total_out; deflateEnd(&z); }
    ok = ok && !fseek(f, 0, SEEK_SET) && fwrite(h, sizeof *h, 1, f) == 1; if (fclose(f)) ok = 0; if (!ok) sceIoRemove(path); say(ok ? "replay kept: %s, %u steps, %u bytes, %u packed" : "replay not written: %s", path, (unsigned)h->steps, (unsigned)h->stream, (unsigned)h->packed); return ok;
}
#include "replay_tape.inc"
/* the menus: the race as it was chosen then, and its name for the race's process */
static int replay_choose(const char* name) {
    char path[96]; snprintf(path, sizeof path, DIR "replays/%s", name); FILE* f = fopen(path, "rb"); replay_head h; if (!f) return 0; uint8_t *z = NULL, *all = NULL; uLongf got = 0;
    int ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == REPLAY_MAGIC && (z = malloc(h.packed + 1)) && (all = malloc(h.raw + 1)) && fread(z, 1, h.packed, f) == h.packed && (got = h.raw, uncompress(all, &got, z, h.packed) == Z_OK) && got >= sizeof g_choice; fclose(f); free(z);
    if (ok) { memcpy(&g_choice, all, sizeof g_choice); ok = g_choice.magic == CHOICE_MAGIC && sizeof g_choice + g_choice.ncells * sizeof *g_cells <= got; g_cells = (void*)(all + sizeof g_choice); }
    if (ok && (ok = (f = fopen(DIR "replay", "w")) != NULL)) fprintf(f, "%s", name), fclose(f); if (!ok) say("replay %s cannot be read", name); return ok;
}
