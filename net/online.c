/* see online.h */
#include "online.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#ifdef __vita__
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
static double secs(void) { return sceKernelGetProcessTimeWide() * 1e-6; }
static void nap(int us) { sceKernelDelayThread(us); }
static void place(void) { sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_2); sceKernelChangeThreadPriority(sceKernelGetThreadId(), 165); }
static void (*say)(const char* f, ...); extern char wake_said[128]; /* wake.c */
static void wake(void) { net_wake(); int s = -1; const int e = sceNetCtlInetGetState(&s); if (say) say("%s; connection %d (%#x)", wake_said, s, (unsigned)e); } /* 3: there is an address */
#else
static double secs(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec * 1e-6; }
static void nap(int us) { usleep(us); }
static void place(void) {}
static void wake(void) {} void net_wake(void) {}
#endif
#define VERSION "reflex-vita-4" /* only the same version meets */
#define DELAY 0.14f /* seconds behind what they last said: the next message is there by then */
enum { M_EVENT = 1, M_READY, M_BEGIN, M_HELLO, M_STATE, M_GO, M_FINISH, M_LOADED, M_LOT, M_HIT, M_LOT_STATE /* as M_STATE, from the practice lot */ };
typedef struct { float dv[3]; uint8_t slot, crash, pad[2]; } hit_msg; /* slot: who was hit */
#define FILE_MAGIC 0x3154454eu
typedef struct { uint32_t magic; char room[48], region[16], name[32]; int32_t host, players, slot; } race_file;
typedef struct { char race[48]; int32_t players, id[NET_RIDERS]; } begin_msg; /* id: by gate */
typedef struct { uint8_t nb, nr, slot, node[2][96]; body_choice look; net_parts parts; } hello_msg;
typedef struct __attribute__((packed)) { float clock, at[2][3]; uint16_t laps, along; uint8_t nb, nr, party; /* 1: a party_me follows, 2: the referee's party_state too */ struct __attribute__((packed)) { uint32_t turn; int16_t p[3]; } n[]; } state_msg; /* turn: the largest of the four left out (2 bits), the others 10 bits each */
#define KEEP 8
typedef struct { net_pose pose[KEEP]; int n; double heard; float ahead; } way; /* ahead: their clock less our seconds * 60 */
typedef struct { net_rider r; way w[2]; /* the race; the practice lot */ int loaded, known, lot; party_me me; float from[3]; hit_msg hit; int hits; } peer;

static pthread_mutex_t M = PTHREAD_MUTEX_INITIALIZER; static pthread_t thread; static volatile int running, quit; static void (*say)(const char* f, ...); /* (twice: the Vita's part above needs it) */
static net_view V; static char meet[16], id[64], name[32], region[16], server[64], dir[160], race_room[48], join_room[48]; static int in_race, players, slot, host_race, ready, ready_sent, event_sent; static double race_from;
static enum { DO_NONE, DO_HOST, DO_JOIN, DO_LEAVE, DO_BEGIN } todo; static int suffix, joined, go, told_loaded, loaded, hello_to, finish_to, lot, lot_all, lot_go, lot_ask, told_lot; static double retry, lot_from; /* the practice lot: ours has loaded, everyone's has, begun, Start was pressed here */
static peer P[NET_RIDERS - 1]; static hello_msg mine; static uint32_t fin_ticks; static float fin_best;
#define STATE_MOST (sizeof(state_msg) + 192 * 12 + sizeof(party_me) + sizeof(party_state))
_Static_assert(STATE_MOST <= PH_MAX, "every vehicle has to fit into a message"); static struct { int n, code; uint8_t d[STATE_MOST]; } outbox; static hit_msg hit_out[4]; static int nhit_out;
static struct { int mode, referee; party_me me; party_state s; } G; /* a mini game */

static peer* peer_of(int from) { for (int i = 0; i < NET_RIDERS - 1; i++) if (P[i].r.id == from) return &P[i]; for (int i = 0; i < NET_RIDERS - 1; i++) if (!P[i].r.id) { P[i].r.id = from; return &P[i]; } return NULL; }
static void clean(char* s) { for (; *s; s++) if ((unsigned char)*s < 32 || (unsigned char)*s > 126) *s = '?'; }
static uint32_t pack_turn(const float* q) {
    int k = 0; for (int i = 1; i < 4; i++) if (fabsf(q[i]) > fabsf(q[k])) k = i; uint32_t o = k; const float s = q[k] < 0 ? -1 : 1;
    for (int i = 0; i < 4; i++) if (i != k) { int v = (int)lrintf(q[i] * s * (511 / 0.70711f)) + 512; v = v < 0 ? 0 : v > 1023 ? 1023 : v; o = o << 10 | v; } return o;
}
static void unpack_turn(uint32_t o, int16_t* q) {
    const int k = o >> 30; float f[4], d = 1; int at = 20; for (int i = 0; i < 4; i++) if (i != k) { f[i] = ((int)(o >> at & 1023) - 512) * (0.70711f / 511); d -= f[i] * f[i]; at -= 10; } f[k] = sqrtf(d > 0 ? d : 0); for (int i = 0; i < 4; i++) q[i] = (int16_t)lrintf(f[i] * 2047);
}
static void turn_of(const float* m, float* q) { /* of a matrix, which may be scaled */
    float r[9]; for (int c = 0; c < 3; c++) { const float* v = m + 4 * c, s = 1 / sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + 1e-12f); for (int j = 0; j < 3; j++) r[3 * c + j] = v[j] * s; }
    const float t = r[0] + r[4] + r[8]; float s;
    if (t > 0) s = sqrtf(t + 1) * 2, q[0] = s / 4, q[1] = (r[5] - r[7]) / s, q[2] = (r[6] - r[2]) / s, q[3] = (r[1] - r[3]) / s;
    else if (r[0] > r[4] && r[0] > r[8]) s = sqrtf(fmaxf(1 + r[0] - r[4] - r[8], 1e-9f)) * 2, q[0] = (r[5] - r[7]) / s, q[1] = s / 4, q[2] = (r[3] + r[1]) / s, q[3] = (r[6] + r[2]) / s;
    else if (r[4] > r[8]) s = sqrtf(fmaxf(1 + r[4] - r[0] - r[8], 1e-9f)) * 2, q[0] = (r[6] - r[2]) / s, q[1] = (r[3] + r[1]) / s, q[2] = s / 4, q[3] = (r[7] + r[5]) / s;
    else s = sqrtf(fmaxf(1 + r[8] - r[0] - r[4], 1e-9f)) * 2, q[0] = (r[1] - r[3]) / s, q[1] = (r[6] + r[2]) / s, q[2] = (r[7] + r[5]) / s, q[3] = s / 4;
}

/* ---- what the others say (the network's thread, M held). Nothing in it is trusted: sizes, numbers and names are checked ---- */
static int fine(float v, float most) { return v > -most && v < most; } /* false for NaN too */
static int lowest(void) { int k = slot; for (int i = 0; i < NET_RIDERS - 1; i++) if (P[i].known && !P[i].r.gone && P[i].r.slot < k) k = P[i].r.slot; return k; }
static void party_heard(peer* p, const uint8_t* d, int referee) {
    party_me m; memcpy(&m, d, sizeof m); for (int j = 0; j < 3; j++) if (!fine(m.at[j], 1e5f) || !fine(m.push[j], 1e6f)) return; if (!fine(m.reach, 1e4f)) return; memcpy(p->from, p->me.playing ? p->me.at : m.at, 12); p->me = m;
    if (referee && p->r.slot == lowest()) { party_state s; memcpy(&s, d + sizeof m, sizeof s); if (party_sane(&s, G.mode)) G.s = s; }
}
static void got(int from, int code, const uint8_t* d, int n) {
    if (!in_race) {
        const int by_host = from == ph_host_id();
        if (code == M_EVENT && by_host && n == sizeof V.ev) { memcpy(&V.ev, d, n); V.has_event = 1; }
        else if (code == M_READY && n == 1) { for (int i = 0; i < V.n; i++) if (V.who[i].id == from) V.who[i].ready = d[0] != 0; }
        else if (code == M_BEGIN && by_host && n == sizeof(begin_msg)) { begin_msg b; memcpy(&b, d, n); b.race[47] = 0; clean(b.race); if (b.players < 2 || b.players > NET_RIDERS) return; snprintf(race_room, sizeof race_room, "%s", b.race); players = b.players; host_race = 0; slot = 0; for (int i = 1; i < NET_RIDERS; i++) if (b.id[i] == ph.me) slot = i; V.begun = 1; }
        return;
    }
    if (code == M_GO) { if (from == ph_host_id()) go = NET_GO; return; } peer* p = peer_of(from); if (!p) return;
    if (code == M_HELLO && n == sizeof(hello_msg)) {
        hello_msg h; memcpy(&h, d, n); if (h.nb > 96 || h.nr > 96 || !h.nb || h.look.ngear > 12 || h.parts.n < 0 || h.parts.n > 32 || h.slot >= NET_RIDERS || h.slot == slot) return; for (int k = 0; k < 2; k++) for (int i = 0; i < 96; i++) if (h.node[k][i] >= 96) h.node[k][i] = 0;
        if (p->known) return; p->r.slot = h.slot; p->r.nb = h.nb; p->r.nr = h.nr; p->r.look = h.look; p->r.parts = h.parts; memcpy(p->r.node, h.node, sizeof h.node); p->known = 1;
    } else if (code == M_LOADED) p->loaded = 1;
    else if (code == M_LOT && n == 1) { p->lot = 1; if (d[0] == 2 && !lot_go) { lot_go = 1; race_from = secs(); say("online: %s begins the event", p->r.name); } }
    else if (code == M_HIT && n == sizeof(hit_msg)) { hit_msg h; memcpy(&h, d, n); if (h.slot == slot && fine(h.dv[0], 60) && fine(h.dv[1], 60) && fine(h.dv[2], 60)) p->hit = h, p->hits = 1; }
    else if (code == M_FINISH && n == 8) { uint32_t t; float b; memcpy(&t, d, 4); memcpy(&b, d + 4, 4); if (t && t < 60 * 60 * 60 && fine(b, 36000)) { p->r.best = b; p->r.finish = t; } }
    else if ((code == M_STATE || code == M_LOT_STATE) && p->known && n >= (int)sizeof(state_msg)) {
        static union { state_msg s; uint8_t b[STATE_MOST]; } u; if (n > (int)sizeof u) return; memcpy(&u, d, n); const state_msg* s = &u.s; const int c = s->nb + s->nr; if (s->nb != p->r.nb || s->nr != p->r.nr || n != (int)(sizeof *s + c * sizeof s->n[0] + (s->party ? sizeof(party_me) : 0) + (s->party & 2 ? sizeof(party_state) : 0)) || !fine(s->clock, 1e7f)) return;
        for (int k = 0; k < 2; k++) for (int j = 0; j < 3; j++) if (!fine(s->at[k][j], 1e5f)) return;
        way* w = &p->w[code == M_LOT_STATE]; if (w->n && s->clock <= w->pose[(w->n - 1) % KEEP].clock) return; net_pose* o = &w->pose[w->n++ % KEEP]; o->clock = s->clock; memcpy(o->at, s->at, sizeof o->at);
        for (int i = 0; i < c; i++) { unpack_turn(s->n[i].turn, o->q + 7 * i); memcpy(o->q + 7 * i + 4, s->n[i].p, 6); }
        const float a = s->clock - (float)((secs() - (code == M_STATE ? race_from : lot_from)) * 60); if (w->n == 1 || fabsf(a - w->ahead) > 60) w->ahead = a; else w->ahead += (a - w->ahead) * (a > w->ahead ? 0.25f : 0.02f); /* the quickest messages tell best */
        w->heard = secs(); if (code == M_LOT_STATE) return; p->r.laps = s->laps; p->r.along = s->along; if (s->party && G.mode) party_heard(p, (const uint8_t*)&s->n[c], s->party & 2);
    }
}

/* ---- the network's thread ---- */
static void lobby(void) {
    if (ph.state == PH_FAILED && !ph.refused) { const double t = secs(); if (!retry) retry = t + 4; else if (t > retry) { retry = 0; char was[96]; snprintf(was, sizeof was, "%s", ph.error); ph_start(id, VERSION, name, region, server[0] ? server : NULL); snprintf(ph.error, sizeof ph.error, "%s", was); } } /* the page keeps saying what went wrong until we are in */
    if (ph.state == PH_LOBBY && V.state != PH_LOBBY && V.state != PH_ENTERING) ph.error[0] = V.error[0] = 0;
    V.state = ph.state; V.me = ph.me; memcpy(V.meet, meet, sizeof V.meet); V.host = ph_host_id(); snprintf(V.room, sizeof V.room, "%s", ph.room); if (ph.error[0]) snprintf(V.error, sizeof V.error, "%s", ph.error);
    V.nrooms = ph.nrooms; memcpy(V.rooms, ph.rooms, sizeof V.rooms); for (int i = 0; i < V.nrooms; i++) clean(V.rooms[i].name);
    net_player now[NET_RIDERS]; int n = 0, fresh = 0; for (int i = 0; i < ph.nplayers && n < NET_RIDERS; i++) { net_player* q = &now[n++]; q->id = ph.players[i].id; q->ready = 0; snprintf(q->name, sizeof q->name, "%s", ph.players[i].name); clean(q->name); int k = 0; while (k < V.n && V.who[k].id != q->id) k++; if (k < V.n) q->ready = V.who[k].ready; else fresh = 1; if (q->id == ph.me) q->ready = ready; }
    for (int i = 1; i < n; i++) for (int j = i; j && now[j].id < now[j - 1].id; j--) { const net_player t = now[j]; now[j] = now[j - 1]; now[j - 1] = t; } memcpy(V.who, now, sizeof now); V.n = n;
    if (ph.state == PH_ROOM) { joined = 1; if (fresh) event_sent = ready_sent = 0; if (V.host == ph.me && V.has_event && !event_sent) { ph_send(M_EVENT, &V.ev, sizeof V.ev); event_sent = 1; } if (ready_sent != ready + 1) { const uint8_t r = ready; ph_send(M_READY, &r, 1); ready_sent = ready + 1; } }
    if (ph.state == PH_LOBBY) {
        if (todo == DO_HOST) {
            char s[48]; if (suffix) snprintf(s, sizeof s, "%.40s %d", name, suffix + 1); else snprintf(s, sizeof s, "%s", name); for (int i = 0; i < ph.nrooms; i++) if (!strcmp(ph.rooms[i].name, s)) { suffix++; return; }
            V.error[0] = 0; ph_host(s, NET_RIDERS, 0); todo = DO_NONE; joined = 0;
        } else if (todo == DO_JOIN) { V.error[0] = 0; ph_join(join_room); todo = DO_NONE; joined = 0; }
    }
    if (todo == DO_LEAVE) { ph_leave(); V.has_event = 0; todo = DO_NONE; }
    if (todo == DO_BEGIN && ph.state == PH_ROOM && V.host == ph.me && V.n > 1) {
        begin_msg b; memset(&b, 0, sizeof b); snprintf(b.race, sizeof b.race, "%.30s #%08x", name, (unsigned)(uint64_t)(secs() * 1e6) * 2654435761u); b.players = V.n; b.id[0] = ph.me; for (int i = 0, k = 1; i < V.n; i++) if (V.who[i].id != ph.me && k < NET_RIDERS) b.id[k++] = V.who[i].id; slot = 0; ph_close_room(); ph_send(M_BEGIN, &b, sizeof b); snprintf(race_room, sizeof race_room, "%s", b.race); players = b.players; host_race = 1; V.begun = 1; todo = DO_NONE;
    }
}
static void race(void) {
    if (go == NET_ALONE) return; const double now = secs();
    if (ph.state == PH_FAILED) { if (go == NET_WAIT) { if (now - race_from > 60) { go = NET_ALONE; return; } if (now > retry) { retry = now + 3; ph_start(id, VERSION, name, region, server[0] ? server : NULL); } } else for (int i = 0; i < NET_RIDERS - 1; i++) P[i].r.gone = 1; return; }
    if (ph.state == PH_LOBBY && now > retry) { retry = now + 1; if (host_race) ph_host(race_room, NET_RIDERS, 1); else ph_join(race_room); return; } /* the others may be there before the host is */
    if (ph.state != PH_ROOM) { if (go == NET_WAIT && now - race_from > 90) go = NET_ALONE; return; }
    for (int i = 0; i < ph.nplayers; i++) if (ph.players[i].id != ph.me) { peer* p = peer_of(ph.players[i].id); if (p) { snprintf(p->r.name, sizeof p->r.name, "%s", ph.players[i].name); clean(p->r.name); } }
    int here = 1, up = loaded; for (int i = 0; i < NET_RIDERS - 1; i++) if (P[i].r.id) { int k = 0; while (k < ph.nplayers && ph.players[k].id != P[i].r.id) k++; P[i].r.gone = k == ph.nplayers; if (!P[i].r.gone) here++, up += P[i].loaded; }
    if (hello_to != ph.nplayers) { ph_send(M_HELLO, &mine, sizeof mine); told_loaded = told_lot = 0; hello_to = ph.nplayers; finish_to = 0; }
    if (loaded && !told_loaded) { const uint8_t b = 1; ph_send(M_LOADED, &b, 1); told_loaded = 1; }
    if (lot && !lot_go) { /* "Begin Event" once everyone who came can: 120 s for those who never came, 15 minutes for those who are there and still load (a real Vita may take minutes); whoever presses Start begins it for all */
        race_from = now; int came = 1, can = 1; for (int i = 0; i < NET_RIDERS - 1; i++) if (P[i].r.id) { came++; if (!P[i].r.gone) can += P[i].lot || P[i].loaded; }
        const int all = (came >= players || now - lot_from > 120) && (can == here || now - lot_from > 900); if (all && !lot_all) say("online: %d of %d have loaded, begin event", can, players); lot_all = all; if (lot_ask && all) lot_go = 1, say("online: we begin the event");
    }
    if (lot && told_lot != 1 + lot_go) { const uint8_t b = 1 + lot_go; ph_send(M_LOT, &b, 1); told_lot = b; }
    if (go == NET_WAIT && loaded && ph_host_id() == ph.me && (((here >= players || now - race_from > 120) && up == here) || now - race_from > 900)) { const uint8_t b = 1; ph_close_room(); ph_send(M_GO, &b, 1); go = here > 1 ? NET_GO : NET_ALONE; say("online: %d of %d at the gate, go", here, players); }
    for (int i = 0; i < nhit_out; i++) ph_send(M_HIT, &hit_out[i], sizeof hit_out[i]); nhit_out = 0;
    if (outbox.n && ph_waiting() > 3000) outbox.n = 0; /* a slow line: the next one is newer */
    if (outbox.n) { ph_send(outbox.code, outbox.d, outbox.n); outbox.n = 0; }
    if (fin_ticks && finish_to != ph.nplayers) { uint8_t b[8]; memcpy(b, &fin_ticks, 4); memcpy(b + 4, &fin_best, 4); ph_send(M_FINISH, b, 8); finish_to = ph.nplayers; }
}
static void* work(void* unused) {
    (void)unused; place(); wake(); ph_start(id, VERSION, name, region, server[0] ? server : NULL);
    /* ph_update may take seconds to reach a server, so M is only held for messages (in got) and between */
    while (!quit) { ph_update(); pthread_mutex_lock(&M); if (in_race) race(); else lobby(); pthread_mutex_unlock(&M); nap(8000); }
    ph_update(); ph_stop(); return NULL;
}
static void got_locked(int from, int code, const uint8_t* d, int n) { pthread_mutex_lock(&M); got(from, code, d, n); pthread_mutex_unlock(&M); }

static int line_in(const char* path, char* o, int max) { FILE* f = fopen(path, "r"); if (!f) return 0; char l[128] = ""; const int k = fgets(l, sizeof l, f) != NULL; fclose(f); char* s = l; while (*s == ' ' || (unsigned char)*s > 126) s++; s[strcspn(s, " \r\n\t")] = 0; snprintf(o, max, "%s", s); return k && s[0]; }
static int set_up(const char* d, const char* other, const char* srv, void (*log)(const char* f, ...)) {
    say = log; snprintf(dir, sizeof dir, "%s", d); char p[200]; snprintf(p, sizeof p, "%sappid.txt", d); const int own = line_in(p, id, sizeof id); if (!own && !(other && line_in(other, id, sizeof id))) return 0;
    name[0] = region[0] = 0; snprintf(p, sizeof p, "%sonline.txt", d); FILE* f = fopen(p, "r");
    if (f) { char l[128]; while (fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; if (!strncmp(l, "name=", 5)) snprintf(name, sizeof name, "%s", l + 5); else if (!strncmp(l, "photon_region=", 14)) snprintf(region, sizeof region, "%s", l + 14); } fclose(f); }
    if (!name[0]) { snprintf(name, sizeof name, "Player%d", 100 + (int)((unsigned)(time(NULL) * 2654435761u) % 900)); if ((f = fopen(p, "w"))) { fprintf(f, "name=%s\n", name); fclose(f); } } clean(name);
    /* "region=" is not read: test 16 and older wrote "region=us" there at the first start but went to usw that once, so that two Vitas could end up in different ones */
    uint32_t h = 2166136261u; for (const char* q = id; *q; q++) h = (h ^ (uint8_t)(*q | 32)) * 16777619u; for (const char* q = VERSION; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u; h ^= h >> 16;
    snprintf(meet, sizeof meet, "%.6s-%04X", region[0] ? region : PH_REGION, (unsigned)(h & 0xffff)); say("online: we meet those with the code %s; App ID from %s", meet, own ? "reflex/appid.txt" : "Granny's folder");
    snprintf(server, sizeof server, "%s", srv ? srv : ""); if (!srv) { snprintf(p, sizeof p, "%sserver.txt", d); line_in(p, server, sizeof server); } /* testing: net/standin.py */
    ph.got = got_locked; ph.log = log; return 1;
}
static int run(void) { quit = 0; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 64 << 10); running = !pthread_create(&thread, &a, work, NULL); return running; }
int net_start(const char* d, const char* other, const char* srv, void (*log)(const char* f, ...)) { if (running) return 1; memset(&V, 0, sizeof V); in_race = 0; ready = suffix = 0; retry = 0; todo = DO_NONE; if (!set_up(d, other, srv, log)) return 0; V.state = PH_LOGIN; return run(); }
void net_look(net_view* v) { pthread_mutex_lock(&M); *v = V; pthread_mutex_unlock(&M); }
static void ask(int what) { pthread_mutex_lock(&M); todo = what; V.error[0] = 0; ph.error[0] = 0; pthread_mutex_unlock(&M); }
void net_host(const net_event* e) { pthread_mutex_lock(&M); V.ev = *e; V.has_event = 1; event_sent = 0; ready = 0; suffix = 0; pthread_mutex_unlock(&M); ask(DO_HOST); }
void net_join(const char* room) { pthread_mutex_lock(&M); snprintf(join_room, sizeof join_room, "%s", room); V.has_event = 0; ready = 0; pthread_mutex_unlock(&M); ask(DO_JOIN); }
void net_leave(void) { pthread_mutex_lock(&M); ready = 0; pthread_mutex_unlock(&M); ask(DO_LEAVE); }
void net_ready(int on) { pthread_mutex_lock(&M); ready = on; pthread_mutex_unlock(&M); }
void net_begin(void) { ask(DO_BEGIN); }
void net_stop(void) {
    if (!running) return; if (!in_race) { net_view v; net_look(&v); if (v.begun) { nap(400000); char p[200]; snprintf(p, sizeof p, "%srace.net", dir); race_file r; memset(&r, 0, sizeof r); r.magic = FILE_MAGIC; snprintf(r.room, sizeof r.room, "%s", race_room); snprintf(r.region, sizeof r.region, "%s", ph.region); snprintf(r.name, sizeof r.name, "%s", name); r.host = host_race; r.players = players; r.slot = slot; FILE* f = fopen(p, "wb"); if (f) { fwrite(&r, sizeof r, 1, f); fclose(f); } } } /* the pause: the last message is on its way */
    quit = 1; ph_hurry(); pthread_join(thread, NULL); running = 0;
}

int net_race(const char* d, const char* other, const char* srv, const body_choice* look, const net_parts* parts, const uint8_t* nodes[2], const int n[2], void (*log)(const char* f, ...)) {
    char p[200]; snprintf(p, sizeof p, "%srace.net", d); FILE* f = fopen(p, "rb"); if (!f) return 0; race_file r; const int k = fread(&r, sizeof r, 1, f) == 1 && r.magic == FILE_MAGIC; fclose(f); remove(p); if (!k || !set_up(d, other, srv, log)) return 0;
    r.room[47] = r.region[15] = r.name[31] = 0; snprintf(race_room, sizeof race_room, "%s", r.room); snprintf(region, sizeof region, "%s", r.region); snprintf(name, sizeof name, "%s", r.name); host_race = r.host; players = r.players; slot = r.slot & (NET_RIDERS - 1); in_race = 1; race_from = lot_from = secs(); lot = lot_all = lot_go = lot_ask = told_lot = 0; memset(P, 0, sizeof P); go = NET_WAIT;
    memset(&mine, 0, sizeof mine); mine.slot = slot; mine.nb = n[0]; mine.nr = n[1]; memcpy(mine.node[0], nodes[0], n[0]); memcpy(mine.node[1], nodes[1], n[1]); mine.look = *look; if (parts) mine.parts = *parts; return run() ? players : 0;
}
void net_loaded(void) { pthread_mutex_lock(&M); loaded = 1; pthread_mutex_unlock(&M); }
int net_go(void) { return go; }
void net_lot_loaded(void) { pthread_mutex_lock(&M); lot = 1; pthread_mutex_unlock(&M); }
int net_lot(void) { return lot_go || go != NET_WAIT ? 2 : lot_all; }
void net_lot_begin(void) { pthread_mutex_lock(&M); lot_ask = 1; pthread_mutex_unlock(&M); }
int net_slot(void) { return slot; }
const char* net_name(void) { return name; }
int net_rider_at(int i, net_rider* r) { pthread_mutex_lock(&M); const int k = P[i].known; if (k) *r = P[i].r; pthread_mutex_unlock(&M); return k; }
static int between(int i, int lot, net_pose* a, net_pose* b, float* t) {
    pthread_mutex_lock(&M); const peer* p = &P[i]; const way* w = &p->w[lot]; int ok = 0; const int n = w->n, first = n > KEEP ? n - KEEP : 0; const double now = secs();
    if (n > 1 && !p->r.gone && now - w->heard < 3) {
        const float at = (float)((now - (lot ? lot_from : race_from)) * 60) + w->ahead - DELAY * 60; int k = n - 2; while (k > first && w->pose[k % KEEP].clock > at) k--; *a = w->pose[k % KEEP]; *b = w->pose[(k + 1) % KEEP]; const float d = b->clock - a->clock; *t = d > 0 ? (at - a->clock) / d : 1; const float most = d > 0 ? 1 + 9 / d : 1; *t = *t < 0 ? 0 : *t > most ? most : *t; ok = 1; /* beyond the last one: 0.15 s at most */
    }
    pthread_mutex_unlock(&M); return ok;
}
int net_between(int i, net_pose* a, net_pose* b, float* t) { return between(i, 0, a, b, t); }
int net_lot_between(int i, net_pose* a, net_pose* b, float* t) { return between(i, 1, a, b, t); }
static void state(int in_lot, int laps, int along, const float (*bike)[16], const float (*rider)[16]) {
    static union { state_msg s; uint8_t b[STATE_MOST]; } u; state_msg* s = &u.s; memset(s, 0, sizeof *s); s->clock = (float)((secs() - (in_lot ? lot_from : race_from)) * 60); s->laps = laps; s->along = along; s->nb = mine.nb; s->nr = mine.nr; int k = 0;
    for (int part = 0; part < 2; part++) { const float (*m)[16] = part ? rider : bike; for (int j = 0; j < 3; j++) s->at[part][j] = m[mine.node[part][0]][12 + j]; for (int i = 0; i < (part ? mine.nr : mine.nb); i++, k++) { const float* w = m[mine.node[part][i]]; float q[4]; turn_of(w, q); s->n[k].turn = pack_turn(q); for (int j = 0; j < 3; j++) { const float v = (w[12 + j] - s->at[part][j]) * 128; s->n[k].p[j] = (int16_t)lrintf(v < -32767 ? -32767 : v > 32767 ? 32767 : v); } } }
    pthread_mutex_lock(&M); outbox.n = sizeof *s + k * sizeof s->n[0]; outbox.code = in_lot ? M_LOT_STATE : M_STATE; if (G.mode && !in_lot) { s->party = 1 | (G.referee ? 2 : 0); memcpy(u.b + outbox.n, &G.me, sizeof G.me); outbox.n += sizeof G.me; if (G.referee) memcpy(u.b + outbox.n, &G.s, sizeof G.s), outbox.n += sizeof G.s; } memcpy(outbox.d, u.b, outbox.n); pthread_mutex_unlock(&M);
}
void net_state(int laps, int along, const float (*bike)[16], const float (*rider)[16]) { state(0, laps, along, bike, rider); }
void net_lot_state(const float (*bike)[16], const float (*rider)[16]) { state(1, 0, 0, bike, rider); }
void net_hit(int i, const float dv[3], int crash) { pthread_mutex_lock(&M); if (P[i].known && !P[i].r.gone && nhit_out < 4) { hit_msg* h = &hit_out[nhit_out++]; memset(h, 0, sizeof *h); memcpy(h->dv, dv, 12); h->slot = P[i].r.slot; h->crash = crash != 0; } pthread_mutex_unlock(&M); }
int net_was_hit(int i, float dv[3], int* crash) { pthread_mutex_lock(&M); const int k = P[i].hits; P[i].hits = 0; if (k) memcpy(dv, P[i].hit.dv, 12), *crash = P[i].hit.crash; pthread_mutex_unlock(&M); return k; }
void net_finish(uint32_t ticks, float best) { pthread_mutex_lock(&M); fin_ticks = ticks; fin_best = best; finish_to = 0; pthread_mutex_unlock(&M); }
void net_party(int mode, int target) { pthread_mutex_lock(&M); memset(&G, 0, sizeof G); G.mode = mode; party_begin(&G.s, mode, target); pthread_mutex_unlock(&M); }
int net_party_step(const party_me* me, const float ball[3], float dt, party_state* out) {
    party_in in[PARTY_RIDERS]; memset(in, 0, sizeof in); pthread_mutex_lock(&M); memcpy(in[slot].from, G.me.playing ? G.me.at : me->at, 12); G.me = *me; in[slot].here = 1; in[slot].me = *me;
    for (int i = 0; i < NET_RIDERS - 1; i++) if (P[i].known && !P[i].r.gone && P[i].r.slot != slot) { party_in* o = &in[P[i].r.slot]; o->here = 1; o->me = P[i].me; memcpy(o->from, P[i].from, 12); }
    const int was = G.referee; G.referee = lowest() == slot; if (G.referee) { if (!was && G.s.ended + G.s.judged) say("online: we are the referee now"); party_step(&G.s, in, slot, ball, dt); } *out = G.s; const int r = G.referee; pthread_mutex_unlock(&M); return r;
}
void net_party_look(party_state* out) { pthread_mutex_lock(&M); *out = G.s; pthread_mutex_unlock(&M); }
