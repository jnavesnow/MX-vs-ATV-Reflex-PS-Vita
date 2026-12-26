/* see photon.h. The steps and numbers are PUN 1.66's (NetworkingPeer.cs, LoadbalancingPeer.cs); the bytes are Photon's binary protocol 1.6 over TCP */
#include "photon.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
ph_client ph;
enum { NAME, MASTER, GAME };
static int fd = -1, server, asked, creating, room_max, room_hidden; static char app[64], ver[32], nick[32], master[80], game[80], token[1024]; static double heard, pinged;
static uint8_t in[65536], out[4096], line[32768]; static int nin, nout, nline; /* line: what still has to go out */
static char next_at[96], next_what[16]; static int next_to, next_port, reached; static volatile int resolver = -1, stopping; static double phase;
#define SAY(...) do { if (ph.log) ph.log(__VA_ARGS__); } while (0)

/* ---- the socket. It never waits: connecting goes on in the background and what is sent queues up, as the user's GTA3 co-op client does it, which is known to work on real Vitas ---- */
static int sock_err; /* the last real error, for the page and the log */
#ifdef __vita__
#define E_OF(e) ((e) & 0xff)
static int later(int e) { e = E_OF(e); return e == SCE_NET_EAGAIN || e == SCE_NET_EINPROGRESS || e == SCE_NET_EALREADY || e == SCE_NET_ENOTCONN || e == SCE_NET_EINTR; }
static int sock_name(const char* host, uint32_t* ip) {
    SceNetInAddr a; if (sceNetInetPton(SCE_NET_AF_INET, host, &a) == 1) { *ip = a.s_addr; return 1; }
    const int id = sceNetResolverCreate("photon", NULL, 0); if (id < 0) { sock_err = id; return 0; } resolver = id; const int e = stopping ? -1 : sceNetResolverStartNtoa(id, host, &a, 3000000, 1, 0); resolver = -1; sceNetResolverDestroy(id); if (e < 0) { sock_err = e; return 0; } *ip = a.s_addr; return 1;
}
static int sock_open(uint32_t ip, int port) {
    const int f = sceNetSocket("photon", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0); if (f < 0) { sock_err = f; return -1; } const int one = 1; sceNetSetsockopt(f, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof one); sceNetSetsockopt(f, SCE_NET_IPPROTO_TCP, SCE_NET_TCP_NODELAY, &one, sizeof one);
    SceNetSockaddrIn a; memset(&a, 0, sizeof a); a.sin_len = sizeof a; a.sin_family = SCE_NET_AF_INET; a.sin_port = sceNetHtons((uint16_t)port); a.sin_addr.s_addr = ip; const int e = sceNetConnect(f, (SceNetSockaddr*)&a, sizeof a); if (e < 0 && !later(e)) sock_err = e; return f;
}
static void sock_close(int f) { sceNetSocketClose(f); }
static int sock_send(int f, const void* p, int n) { const int k = sceNetSend(f, p, n, 0); if (k < 0 && !later(k)) sock_err = k; return k > 0 ? k : 0; }
static int sock_recv(int f, void* p, int n) { const int k = sceNetRecv(f, p, n, 0); if (k > 0) return k; if (k < 0 && !later(k)) sock_err = k; return k ? 0 : -1; } /* -1: closed by them; an error shows as silence */
#else
static int later(int e) { return e == EAGAIN || e == EWOULDBLOCK || e == EINPROGRESS || e == EALREADY || e == ENOTCONN || e == EINTR; }
static int sock_name(const char* host, uint32_t* ip) { struct addrinfo w, *l = NULL; memset(&w, 0, sizeof w); w.ai_family = AF_INET; w.ai_socktype = SOCK_STREAM; const int e = getaddrinfo(host, NULL, &w, &l); if (e || !l) { sock_err = e; return 0; } *ip = ((struct sockaddr_in*)(void*)l->ai_addr)->sin_addr.s_addr; freeaddrinfo(l); return 1; }
static int sock_open(uint32_t ip, int port) {
    const int f = socket(AF_INET, SOCK_STREAM, 0); if (f < 0) { sock_err = errno; return -1; } const int one = 1; setsockopt(f, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); fcntl(f, F_SETFL, fcntl(f, F_GETFL, 0) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
    setsockopt(f, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = ip; if (connect(f, (struct sockaddr*)&a, sizeof a) && !later(errno)) sock_err = errno; return f;
}
static void sock_close(int f) { close(f); }
static int sock_send(int f, const void* p, int n) { const int k = (int)send(f, p, n, 0); if (k < 0 && !later(errno)) sock_err = errno; return k > 0 ? k : 0; }
static int sock_recv(int f, void* p, int n) { const int k = (int)recv(f, p, n, 0); if (k > 0) return k; if (k < 0 && !later(errno)) sock_err = errno; return k ? 0 : -1; }
#endif
/* ---- when nobody answers: what this side looks like, for the log ---- */
static uint32_t at_ip; static int at_port, wifi = 3; static char hint[48];
static const char* dotted(uint32_t ip) { static char t[20]; const uint8_t* b = (const uint8_t*)&ip; snprintf(t, sizeof t, "%d.%d.%d.%d", b[0], b[1], b[2], b[3]); return t; }
static void wait_ms(int n) {
#ifdef __vita__
    sceKernelDelayThread(n * 1000);
#else
    usleep(n * 1000);
#endif
}
static void this_side(void) {
#ifdef __vita__
    int s = -1; sceNetCtlInetGetState(&s); wifi = s; SAY("photon: Wi-Fi state %d (3 is connected)", s);
    static const struct { int code; const char* what; } of[] = {{SCE_NETCTL_INFO_GET_IP_ADDRESS, "address"}, {SCE_NETCTL_INFO_GET_NETMASK, "mask"}, {SCE_NETCTL_INFO_GET_DEFAULT_ROUTE, "router"}, {SCE_NETCTL_INFO_GET_PRIMARY_DNS, "DNS"}, {SCE_NETCTL_INFO_GET_SECONDARY_DNS, "second DNS"}};
    for (int i = 0; i < 5; i++) { SceNetCtlInfo o; memset(&o, 0, sizeof o); const int e = sceNetCtlInetGetInfo(of[i].code, &o); SAY("photon:   %s %.15s (%#x)", of[i].what, (const char*)&o, (unsigned)e); }
    SceNetCtlInfo o; memset(&o, 0, sizeof o); if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_RSSI_PERCENTAGE, &o) >= 0) SAY("photon:   signal %u%%", o.rssi_percentage); memset(&o, 0, sizeof o); if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_MTU, &o) >= 0) SAY("photon:   mtu %u", o.mtu);
#endif
}
static int answers(uint32_t ip, int port) { /* does anything come back from there within two seconds? */
    static const char ask[] = "HEAD / HTTP/1.0\r\n\r\n"; const int keep = sock_err; sock_err = 0; const int f = sock_open(ip, port); int out_ = 0, got = 0; uint8_t b[16];
    for (int i = 0; f >= 0 && i < 100 && !stopping && !got; i++) { if (!out_) out_ = sock_send(f, ask, sizeof ask - 1); if (out_ && (got = sock_recv(f, b, sizeof b))) break; wait_ms(20); }
    if (f >= 0) sock_close(f); SAY("photon:   %s port %d: %s (%#x)", dotted(ip), port, got ? "answers" : out_ ? "connects, then nothing" : "nothing", (unsigned)sock_err); sock_err = keep; return got || out_;
}
static void why_not(void) { static int told; hint[0] = 0; if (told++ < 3) { SAY("photon: nothing from %s port %d", dotted(at_ip), at_port); this_side(); if (at_ip && wifi == 3) answers(at_ip, 80); } snprintf(hint, sizeof hint, "%s", wifi != 3 ? "; Wi-Fi is not connected" : ""); }
static void shut(void) { if (fd >= 0) sock_close(fd); fd = -1; nin = nline = 0; }
static double secs(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec * 1e-6; }
static void fail(const char* why) { snprintf(ph.error, sizeof ph.error, "%s", why); SAY("photon: %s", why); shut(); next_at[0] = 0; ph.state = PH_FAILED; ph.nplayers = 0; }

/* ---- writing ---- */
static void b1(int v) { if (nout < (int)sizeof out) out[nout++] = v; }
static void b2(int v) { b1(v >> 8); b1(v); }
static void b4(uint32_t v) { b2(v >> 16); b2(v & 0xffff); }
static void bytes(const void* p, int n) { for (int i = 0; i < n; i++) b1(((const uint8_t*)p)[i]); }
static void str(const char* s) { const int n = strlen(s); b1('s'); b2(n); bytes(s, n); }
static void byte_key(int k) { b1('b'); b1(k); }
static void yes(int v) { b1('o'); b1(v); }
static void begin(int op, int params) { nout = 7; b1(0xf3); b1(2); b1(op); b2(params); }
static int put(const void* p, int n) { if (nline + n > (int)sizeof line) { fail("the connection was lost (nothing goes out)"); return 0; } memcpy(line + nline, p, n); nline += n; return 1; }
static void end(void) { if (fd < 0) return; if (nout >= (int)sizeof out) { SAY("photon: message too long"); return; } const int n = nout; nout = 0; b1(0xfb); b4(n); b1(0); b1(1); put(out, n); }

/* ---- reading: every value is its type's letter, then the bytes ---- */
typedef struct { const uint8_t *p, *e; int bad; } rd;
static int r1(rd* r) { if (r->p >= r->e) { r->bad = 1; return 0; } return *r->p++; }
static int r2(rd* r) { const int a = r1(r); return (int16_t)(a << 8 | r1(r)); }
static int32_t r4(rd* r) { const uint32_t a = r2(r) & 0xffff; return (int32_t)(a << 16 | (r2(r) & 0xffff)); }
static const uint8_t* rn(rd* r, int n) { if (n < 0 || r->e - r->p < n) { r->bad = 1; r->p = r->e; return NULL; } const uint8_t* p = r->p; r->p += n; return p; }
static void skip_of(rd* r, int t, int depth);
static void skip(rd* r, int depth) { skip_of(r, r1(r), depth); }
static void skip_of(rd* r, int t, int depth) {
    if (depth > 8) { r->bad = 1; return; } int n;
    switch (t) {
    case '*': case 0: break; case 'b': case 'o': r1(r); break; case 'k': r2(r); break; case 'i': case 'f': r4(r); break; case 'l': case 'd': rn(r, 8); break;
    case 's': rn(r, r2(r) & 0xffff); break; case 'x': rn(r, r4(r)); break; case 'n': n = r4(r); if (n < 0 || n > 65536) r->bad = 1; else rn(r, n * 4); break; case 'a': n = r2(r); while (n-- > 0 && !r->bad) rn(r, r2(r) & 0xffff); break;
    case 'h': n = r2(r); while (n-- > 0 && !r->bad) { skip(r, depth + 1); skip(r, depth + 1); } break; case 'z': n = r2(r); while (n-- > 0 && !r->bad) skip(r, depth + 1); break;
    case 'y': n = r2(r); t = r1(r); while (n-- > 0 && !r->bad) skip_of(r, t, depth + 1); break; case 'c': r1(r); rn(r, r2(r)); break;
    case 'D': { const int k = r1(r), v = r1(r); n = r2(r); while (n-- > 0 && !r->bad) { if (k && k != '*') skip_of(r, k, depth + 1); else skip(r, depth + 1); if (v && v != '*') skip_of(r, v, depth + 1); else skip(r, depth + 1); } break; }
    default: r->bad = 1;
    }
}
static int text(rd* r, char* o, int max) { /* a string value; anything else is skipped */
    if (r->p < r->e && *r->p != 's') { skip(r, 0); o[0] = 0; return 0; } r1(r); const int n = r2(r) & 0xffff; const uint8_t* p = rn(r, n); if (!p) { o[0] = 0; return 0; } const int k = n < max - 1 ? n : max - 1; memcpy(o, p, k); o[k] = 0; return n < max;
}
static int number(rd* r, int other) { const int t = r->p < r->e ? *r->p : 0; if (t == 'i') { r1(r); return r4(r); } if (t == 'b' || t == 'o') { r1(r); return r1(r); } if (t == 'k') { r1(r); return r2(r); } skip(r, 0); return other; }
static int find(rd* r, int params, int key) { rd q = *r; while (params-- > 0 && !q.bad) { if (r1(&q) == key) { *r = q; return !q.bad; } skip(&q, 0); } return 0; }
static void param_text(rd r, int n, int key, char* o, int max) { o[0] = 0; if (find(&r, n, key)) text(&r, o, max); }

/* ---- connecting ---- */
static const char* const PLACE[3] = {"Photon", "Photon's lobby", "Photon's race server"};
static const char* const NAMES[2] = {"ns.photonengine.io", "ns.exitgames.com"}; /* the same service; the first is what the GTA3 client uses */
#define NS_FALLBACK "216.120.180.53" /* ns.exitgames.com on 2026-12-26: for when neither name is found, or what is found stays silent */
#define NS_FALLBACK_2 "216.120.180.23" /* ns.photonengine.io, the same day */
static void go(int to, const char* where, int port, const char* what) { shut(); snprintf(next_at, sizeof next_at, "%s", where); snprintf(next_what, sizeof next_what, "%s", what); next_to = to; next_port = port; } /* ph_update does it: asking for an address can take seconds, and the caller may hold the game up */
static void go_now(void) {
    char host[96]; snprintf(host, sizeof host, "%s", next_at); next_at[0] = 0; char* s = strstr(host, "://"); if (s) memmove(host, s + 3, strlen(s + 3) + 1); char* c = strrchr(host, ':'); int port = next_port; if (c) { port = atoi(c + 1); *c = 0; }
    shut(); server = next_to; reached = 0; sock_err = 0; phase = secs(); uint32_t ip = 0; int ok = sock_name(host, &ip); if (stopping) return;
    if (!ok && server == NAME && (strstr(host, "photonengine") || strstr(host, "exitgames"))) {
        SAY("photon: %s not found (%#x)", host, (unsigned)sock_err); snprintf(host, sizeof host, "%s", NAMES[strstr(host, "photonengine") != NULL]); ok = sock_name(host, &ip); if (stopping) return;
        if (!ok) { SAY("photon: %s not found (%#x), its last known address instead", host, (unsigned)sock_err); ok = sock_name(NS_FALLBACK, &ip); }
    }
    char t[96]; const double found = secs(); at_ip = ip; at_port = port; if (!ok) { why_not(); snprintf(t, sizeof t, "%s can't be found (%#x)%s", PLACE[server], (unsigned)sock_err, hint); fail(t); return; }
    sock_err = 0; fd = sock_open(ip, port); if (fd < 0) { snprintf(t, sizeof t, "%s can't be reached (%#x)", PLACE[server], (unsigned)sock_err); fail(t); return; } SAY("photon: to %s, %s port %d; address found in %.0f ms", PLACE[server], dotted(ip), port, (found - phase) * 1000);
    nout = 7; b1(0xf3); b1(0); b1(1); b1(6); b1(1); b1(0x41); b1(1); b1(2); b1(0); char id[32] = {0}; snprintf(id, sizeof id, "%s", next_what); bytes(id, strlen(id)); for (int i = strlen(id); i < 32; i++) b1(0); end(); heard = pinged = phase = secs();
}
static void login(int region) {
    if (token[0] && !region) { begin(230, 1); b1(221); str(token); }
    else { begin(230, 4); b1(220); str(ver); b1(224); str(app); b1(225); str(nick); b1(210); str(ph.region); }
    end();
}
static void enter(void) { /* the same on the master (which names a game server) and there */
    const int here = server == GAME; if (creating) begin(227, here ? 5 : 1); else begin(226, here ? 3 : 1);
    b1(255); str(ph.room); if (here) { b1(249); b1('h'); b2(1); byte_key(255); str(nick); b1(250); yes(1); }
    if (here && creating) { b1(248); b1('h'); b2(5); byte_key(253); yes(1); byte_key(254); yes(!room_hidden); byte_key(250); b1('a'); b2(0); byte_key(255); b1('b'); b1(room_max); byte_key(249); yes(1); b1(241); yes(1); }
    end();
}

/* ---- what comes in ---- */
static void player_add(int id, const char* name) { int i = 0; while (i < ph.nplayers && ph.players[i].id != id) i++; if (i == PH_PLAYERS) return; if (i == ph.nplayers) { ph.nplayers++; ph.players[i].name[0] = 0; } ph.players[i].id = id; if (name && name[0]) snprintf(ph.players[i].name, 32, "%s", name); }
static void props_name(rd* r, char* o) { o[0] = 0; if (r1(r) != 'h') { r->bad = 1; return; } int n = r2(r); while (n-- > 0 && !r->bad) { const int k = number(r, -1) & 255; if (k == 255) text(r, o, 32); else skip(r, 0); } }
static void rooms(rd r, int n, int fresh) {
    if (fresh) ph.nrooms = 0; if (!find(&r, n, 222) || r1(&r) != 'h') return; int k = r2(&r);
    while (k-- > 0 && !r.bad) {
        ph_room o; memset(&o, 0, sizeof o); o.open = 1; int gone = !text(&r, o.name, sizeof o.name); if (r1(&r) != 'h') return; int m = r2(&r);
        while (m-- > 0 && !r.bad) { if (*r.p == 's') { skip(&r, 0); skip(&r, 0); continue; } const int key = number(&r, 0) & 255, v = number(&r, 0); if (key == 251) gone |= v; else if (key == 252) o.players = v & 255; else if (key == 255) o.max = v & 255; else if (key == 253) o.open = v; }
        int i = 0; while (i < ph.nrooms && strcmp(ph.rooms[i].name, o.name)) i++;
        if (gone) { if (i < ph.nrooms) ph.rooms[i] = ph.rooms[--ph.nrooms]; } else if (i < PH_ROOMS) { ph.rooms[i] = o; if (i == ph.nrooms) ph.nrooms++; }
    }
}
static void reply(int op, int code, const char* why, rd r, int n) {
    if (code) { SAY("photon: step %d refused: %d %s", op, code, why); char s[96];
        if ((op == 226 || op == 227) && server == MASTER) { snprintf(ph.error, sizeof ph.error, "%s", why[0] ? why : "the room can't be entered"); ph.state = PH_LOBBY; return; }
        snprintf(s, sizeof s, !strcmp(why, "ApplicationNotFound") || code == 32767 ? "Photon doesn't know this App ID (%s)" : "Photon refused: %s", why[0] ? why : "no reason given"); ph.refused = 1; fail(s); return; }
    char t[1024]; if (op == 230 || op == 226 || op == 227) { param_text(r, n, 221, t, sizeof t); if (t[0]) strcpy(token, t); }
    phase = secs();
    if (op == 230 && server == NAME) { param_text(r, n, 230, master, sizeof master); if (!master[0]) fail("no master server given"); else go(MASTER, master, 4530, ""); }
    else if (op == 230 && server == MASTER) { begin(229, 0); end(); ph.state = PH_LOBBY; ph.nrooms = 0; }
    else if (op == 230) enter();
    else if ((op == 226 || op == 227) && server == MASTER) { char s[48]; param_text(r, n, 255, s, sizeof s); if (s[0]) snprintf(ph.room, sizeof ph.room, "%s", s); param_text(r, n, 230, game, sizeof game); if (!game[0]) fail("no game server given"); else go(GAME, game, 4531, ""); }
    else if (op == 226 || op == 227) {
        ph.nplayers = 0; rd q = r; ph.me = find(&q, n, 254) ? number(&q, 0) : 0; q = r; if (find(&q, n, 249) && r1(&q) == 'h') { int k = r2(&q); while (k-- > 0 && !q.bad) { const int id = number(&q, 0); char s[32]; props_name(&q, s); player_add(id, s); } }
        player_add(ph.me, nick); ph.state = PH_ROOM; SAY("photon: in room %s as %d, %d players", ph.room, ph.me, ph.nplayers);
    }
}
static void event(int code, rd r, int n) {
    rd q = r; const int from = find(&q, n, 254) ? number(&q, 0) : 0;
    if (code == 230 || code == 229) rooms(r, n, code == 230);
    else if (code == 255) { char s[32] = ""; q = r; if (find(&q, n, 249)) props_name(&q, s); player_add(from, s); }
    else if (code == 254) { for (int i = 0; i < ph.nplayers; i++) if (ph.players[i].id == from) { ph.players[i] = ph.players[--ph.nplayers]; break; } }
    else if (code < 200 && ph.got) { q = r; if (find(&q, n, 245) && r1(&q) == 'x') { const int k = r4(&q); const uint8_t* p = rn(&q, k); if (p) ph.got(from, code, p, k); } }
}
static void message(const uint8_t* p, int n) {
    if (n < 2 || p[0] != 0xf3) return; rd r = {p + 2, p + n, 0}; const int type = p[1];
    if (type == 1) { if (!reached++) SAY("photon: %s answers after %.0f ms", PLACE[server], (secs() - phase) * 1000); phase = secs(); login(server == NAME); }
    else if (type == 3) { const int op = r1(&r), code = r2(&r); char why[96]; text(&r, why, sizeof why); const int k = r2(&r); if (!r.bad) reply(op, code, why, r, k); }
    else if (type == 4) { const int code = r1(&r), k = r2(&r); if (!r.bad) event(code, r, k); }
    else if (type & 0x80) SAY("photon: an encrypted message was not read");
}
static void push_out(void) { while (nline > 0) { const int k = sock_send(fd, line, nline); if (k <= 0) return; nline -= k; memmove(line, line + k, nline); } }
void ph_update(void) {
    if (next_at[0] && ph.state != PH_FAILED && ph.state != PH_OFF) go_now();
    if (fd < 0) return; const double now = secs();
    if (now - pinged > 1) { const uint8_t p[5] = {0xf0, 0, 0, 0, 1}; pinged = now; if (!put(p, 5)) return; }
    push_out();
    for (int turn = 0; turn < 32 && fd >= 0; turn++) {
        const int k = sock_recv(fd, in + nin, sizeof in - nin); if (k < 0) { char t[96]; snprintf(t, sizeof t, "%s closed the connection", PLACE[server]); fail(t); return; }
        if (k > 0) nin += k, heard = now; int at = 0;
        for (;;) {
            const int left = nin - at; const uint8_t* p = in + at; if (left < 1) break; if (p[0] == 0xf0) { if (left < 9) break; at += 9; continue; }
            if (p[0] != 0xfb) { fail("unreadable data from Photon"); return; } if (left < 7) break; const uint32_t n = (uint32_t)p[1] << 24 | p[2] << 16 | p[3] << 8 | p[4]; if (n < 7 || n > sizeof in) { fail("unreadable data from Photon"); return; } if (left < (int)n) break;
            static uint8_t one[65536]; memcpy(one, p + 7, n - 7); at += n; message(one, n - 7); if (fd < 0) return; /* failed, or on to another server: the rest was the old one's */
        }
        memmove(in, in + at, nin - at); nin -= at; if (k <= 0) break;
    }
    push_out(); const int waits = ph.state != PH_LOBBY && ph.state != PH_ROOM; /* for an answer */
    if (!reached && sock_err && secs() - phase > 1) { char t[96]; why_not(); snprintf(t, sizeof t, "%s can't be reached (%#x)%s", PLACE[server], (unsigned)sock_err, hint); fail(t); return; } /* no route, refused: waiting is no use */
    if ((waits && secs() - phase > (reached ? 12 : 7)) || now - heard > 15) { char t[96]; if (!reached) why_not(); else hint[0] = 0; if (reached) snprintf(t, sizeof t, "%s no longer answers (%#x)", PLACE[server], (unsigned)sock_err); else snprintf(t, sizeof t, "%s doesn't answer (%#x)%s", PLACE[server], (unsigned)sock_err, hint); fail(t); }
}
void ph_start(const char* id, const char* version, const char* name, const char* region, const char* to) {
    ph_stop(); stopping = 0; snprintf(app, sizeof app, "%s", id); snprintf(ver, sizeof ver, "%s_1.66", version); snprintf(nick, sizeof nick, "%s", name); snprintf(ph.region, sizeof ph.region, "%s", region && region[0] ? region : PH_REGION); token[0] = 0; ph.error[0] = 0; ph.nrooms = 0; ph.refused = 0;
    ph.state = PH_LOGIN; SAY("photon: region %s", ph.region); static const char* const ways[4] = {"ns.photonengine.io", NS_FALLBACK, "ns.exitgames.com", NS_FALLBACK_2}; static int tries; go(NAME, to ? to : ways[tries++ & 3], 4533, "NameServer"); /* another way each time: a name may lead to a wrong address, or one of the servers may not be reachable from here */
}
int ph_waiting(void) { return nline; }
void ph_hurry(void) { /* from another thread, before ph_stop: an address being asked for is given up */
    stopping = 1;
#ifdef __vita__
    const int id = resolver; if (id >= 0) sceNetResolverAbort(id, 0);
#endif
}
static void want_room(const char* room, int make, int max) { if (ph.state != PH_LOBBY) return; snprintf(ph.room, sizeof ph.room, "%s", room); creating = make; room_max = max; ph.error[0] = 0; ph.state = PH_ENTERING; phase = secs(); enter(); }
void ph_host(const char* room, int max, int hidden) { room_hidden = hidden; want_room(room, 1, max > PH_PLAYERS ? PH_PLAYERS : max); }
void ph_join(const char* room) { want_room(room, 0, 0); }
void ph_close_room(void) { if (ph.state != PH_ROOM) return; begin(252, 2); b1(251); b1('h'); b2(2); byte_key(253); yes(0); byte_key(254); yes(0); b1(250); yes(1); end(); }
void ph_leave(void) { if (ph.state != PH_ROOM && ph.state != PH_ENTERING) return; if (server == GAME && fd >= 0) { begin(254, 0); end(); push_out(); } ph.nplayers = 0; ph.state = PH_LOGIN; go(MASTER, master, 4530, ""); }
void ph_send(int code, const void* data, int n) { if (ph.state != PH_ROOM) return; if (n > PH_MAX) { static int told; if (!told++) SAY("photon: message %d of %d bytes is too long", code, n); return; } begin(253, 2); b1(244); b1('b'); b1(code); b1(245); b1('x'); b4(n); bytes(data, n); end(); }
void ph_stop(void) { shut(); next_at[0] = 0; ph.state = PH_OFF; ph.nplayers = ph.nrooms = 0; }
