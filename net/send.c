/* see send.h. First a question to everyone on the local network by UDP ("RXQ1" and a number), which the app answers with that number, its port and the computer's name; then the file by TCP:
 * "RXS1", its size, its CRC, its name (32 bytes), the bytes; back come "RXA1", 1 or 0, and why (64 bytes). All little endian */
#include "send.h"
#include "online.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <zlib.h>
#define PORT 47810
#define MOST (9 << 20)
static struct { volatile int state; volatile unsigned sent, size; char dir[96], path[128], name[32], pc[32], why[80]; } W;
void say(const char* f, ...);
/* ---- the sockets: none ever waits, as in photon.c (the calls that wait hung on a real Vita). Sending and receiving: how many bytes, 0 none just now, -1 it is over; net_err is why ---- */
static int net_err;
#ifdef __vita__
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
static double secs(void) { return sceKernelGetProcessTimeWide() * 1e-6; }
static void nap(int ms) { sceKernelDelayThread(ms * 1000); }
static int later(int e) { e &= 0xff; return e == SCE_NET_EAGAIN || e == SCE_NET_EINPROGRESS || e == SCE_NET_EALREADY || e == SCE_NET_ENOTCONN || e == SCE_NET_EINTR; }
static int how(int k) { if (k >= 0) return k; if (later(k)) return 0; net_err = k; return -1; }
static uint32_t address(const char* t) { SceNetInAddr a; return sceNetInetPton(SCE_NET_AF_INET, t, &a) == 1 ? a.s_addr : 0; }
static SceNetSockaddrIn at(uint32_t ip, int port) { SceNetSockaddrIn a; memset(&a, 0, sizeof a); a.sin_len = sizeof a; a.sin_family = SCE_NET_AF_INET; a.sin_port = sceNetHtons((uint16_t)port); a.sin_addr.s_addr = ip; return a; }
static int sock(int udp) {
    const int f = sceNetSocket("send", SCE_NET_AF_INET, udp ? SCE_NET_SOCK_DGRAM : SCE_NET_SOCK_STREAM, 0), one = 1; if (f < 0) { net_err = f; return -1; } const int e = sceNetSetsockopt(f, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof one); if (e < 0) { net_err = e; sceNetSocketClose(f); return -1; }
    if (udp) { const int b = sceNetSetsockopt(f, SCE_NET_SOL_SOCKET, SCE_NET_SO_BROADCAST, &one, sizeof one); if (b < 0) say("send: broadcast %#x", (unsigned)b); } return f;
}
static int join(int f, uint32_t ip, int port) { SceNetSockaddrIn a = at(ip, port); return how(sceNetConnect(f, (SceNetSockaddr*)&a, sizeof a)); }
static int put(int f, const void* d, int n) { return how(sceNetSend(f, d, n, 0)); }
static int get(int f, void* d, int n) { const int k = sceNetRecv(f, d, n, 0); if (!k) net_err = 0; return k ? how(k) : -1; }
static int ask(int f, const void* d, int n, uint32_t ip, int port) { SceNetSockaddrIn a = at(ip, port); return how(sceNetSendto(f, d, n, 0, (SceNetSockaddr*)&a, sizeof a)); }
static int hear(int f, void* d, int n, uint32_t* ip) { SceNetSockaddrIn a; memset(&a, 0, sizeof a); unsigned k = sizeof a; const int got = how(sceNetRecvfrom(f, d, n, 0, (SceNetSockaddr*)&a, &k)); *ip = a.sin_addr.s_addr; return got; }
static void shut(int f) { sceNetSocketClose(f); }
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
static double secs(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec * 1e-6; }
static void nap(int ms) { usleep(ms * 1000); }
static int how(int k) { if (k >= 0) return k; if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EALREADY || errno == ENOTCONN || errno == EINTR) return 0; net_err = errno; return -1; }
static uint32_t address(const char* t) { struct in_addr a; return inet_pton(AF_INET, t, &a) == 1 ? a.s_addr : 0; }
static struct sockaddr_in at(uint32_t ip, int port) { struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = ip; return a; }
static int sock(int udp) {
    const int f = socket(AF_INET, udp ? SOCK_DGRAM : SOCK_STREAM, 0), one = 1; if (f < 0) { net_err = errno; return -1; } fcntl(f, F_SETFL, fcntl(f, F_GETFL, 0) | O_NONBLOCK); if (udp) setsockopt(f, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
#ifdef SO_NOSIGPIPE
    setsockopt(f, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    return f;
}
static int join(int f, uint32_t ip, int port) { struct sockaddr_in a = at(ip, port); return how(connect(f, (struct sockaddr*)&a, sizeof a)); }
static int put(int f, const void* d, int n) { return how((int)send(f, d, n, 0)); }
static int get(int f, void* d, int n) { const int k = (int)recv(f, d, n, 0); if (!k) net_err = 0; return k ? how(k) : -1; }
static int ask(int f, const void* d, int n, uint32_t ip, int port) { struct sockaddr_in a = at(ip, port); return how((int)sendto(f, d, n, 0, (struct sockaddr*)&a, sizeof a)); }
static int hear(int f, void* d, int n, uint32_t* ip) { struct sockaddr_in a; memset(&a, 0, sizeof a); socklen_t k = sizeof a; const int got = how((int)recvfrom(f, d, n, 0, (struct sockaddr*)&a, &k)); *ip = a.sin_addr.s_addr; return got; }
static void shut(int f) { close(f); }
#endif
static int fail(const char* why) { snprintf(W.why, sizeof W.why, "%s", why); return 0; }
/* where to ask: everyone, everyone in our own part of the network, this very machine (an emulator beside the app), and who pc.txt names */
static int whom(uint32_t* o) {
    int n = 0; o[n++] = 0xffffffffu; o[n++] = address("127.0.0.1");
#ifdef __vita__
    SceNetCtlInfo a, m; memset(&a, 0, sizeof a); memset(&m, 0, sizeof m); if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &a) >= 0 && sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK, &m) >= 0) { const uint32_t i = address(a.ip_address), k = address(m.netmask); if (i && k && k != 0xffffffffu) o[n++] = i | ~k; }
#endif
    char p[128], t[64] = ""; snprintf(p, sizeof p, "%spc.txt", W.dir); FILE* f = fopen(p, "r"); if (f) { if (fscanf(f, "%63s", t) == 1 && (o[n] = address(t))) n++; fclose(f); } return n;
}
static int find(uint32_t* ip, int* port) {
    net_err = 0; const int f = sock(1); if (f < 0) { say("send: socket %#x", (unsigned)net_err); return fail("The network cannot be used"); }
    uint32_t to[4]; const int n = whom(to); const uint32_t mark = (uint32_t)(secs() * 1e6) ^ (uint32_t)(uintptr_t)&to; const double t = secs(); double next = 0; int found = 0, out = 0;
    while (!found && secs() - t < 4) {
        if (secs() >= next) { next = secs() + 0.5; uint8_t q[8] = "RXQ1"; memcpy(q + 4, &mark, 4); for (int i = 0; i < n; i++) if (ask(f, q, 8, to[i], PORT) == 8) out += i != 1; /* this machine always takes it */ }
        uint8_t r[64]; const int got = hear(f, r, sizeof r, ip); if (got >= 42 && !memcmp(r, "RXR1", 4) && !memcmp(r + 4, &mark, 4)) { *port = r[8] | r[9] << 8; memcpy(W.pc, r + 10, 31); W.pc[31] = 0; found = 1; } else if (got <= 0) nap(20);
    }
    shut(f); if (found) { say("send: %s answers after %.0f ms", W.pc, (secs() - t) * 1000); return 1; } say("send: nobody answers; %d questions sent, last error %#x", out, (unsigned)net_err); return fail(out ? "No PC found. Start Reflex Replays on it, on the same network" : "Not connected to a network");
}
/* all of it, or 0 when nothing has moved for `wait` seconds. out: 0 it comes, 1 it goes, 2 it is the file */
static int move(int f, void* d, int n, int out, double wait) {
    uint8_t* p = d; double t = secs(); net_err = 0; while (n > 0) {
        const int part = n < 16384 ? n : 16384, k = out ? put(f, p, part) : get(f, p, part); if (k > 0) { p += k; n -= k; t = secs(); if (out == 2) W.sent += k; continue; }
        if (k < 0 || secs() - t > wait) { say("send: %s ended with %d bytes left (%#x)", out ? "sending" : "the answer", n, (unsigned)net_err); return 0; } nap(5);
    } return 1;
}
static int all_of_it(void) {
    FILE* f = fopen(W.path, "rb"); if (!f) return fail("The replay cannot be read"); fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f); uint8_t* d = n > 0 && n <= MOST ? malloc(n) : NULL; const int ok = d && fread(d, 1, n, f) == (size_t)n; fclose(f); if (!ok) { fail(d ? "The replay cannot be read" : "Not enough memory"); free(d); return 0; }
    net_wake(); uint32_t ip; int port, good = 0; if (!find(&ip, &port)) { free(d); return 0; } W.size = n; W.sent = 0; W.state = SEND_GOING; net_err = 0; const int s = sock(0);
    if (s < 0) say("send: socket %#x", (unsigned)net_err), fail("The network cannot be used");
    else {
        struct { char magic[4]; uint32_t size, crc; char name[32]; } h; memset(&h, 0, sizeof h); memcpy(h.magic, "RXS1", 4); h.size = n; h.crc = crc32(crc32(0, NULL, 0), d, n); snprintf(h.name, sizeof h.name, "%s", W.name); struct { char magic[4]; uint32_t ok; char text[64]; } a; memset(&a, 0, sizeof a);
        if (join(s, ip, port) < 0 || !move(s, &h, sizeof h, 1, 8)) say("send: not let in (%#x)", (unsigned)net_err), fail("The PC does not let us in: allow Reflex Replays in its firewall");
        else if (!move(s, d, n, 2, 8) || !move(s, &a, sizeof a, 0, 20) || memcmp(a.magic, "RXA1", 4)) fail("The connection broke off"); else { a.text[63] = 0; good = a.ok == 1; if (!good) snprintf(W.why, sizeof W.why, "The PC says: %s", a.text); }
        shut(s);
    }
    free(d); return good;
}
static void* work(void* unused) { const int ok = all_of_it(); say(ok ? "send: %s is there" : "send: %s not sent: %s", W.name, W.why); __atomic_store_n(&W.state, ok ? SEND_DONE : SEND_FAILED, __ATOMIC_RELEASE); return NULL; }
int send_replay(const char* dir, const char* path, const char* name) {
    if (W.state == SEND_LOOKING || W.state == SEND_GOING) return 0; memset(&W, 0, sizeof W); snprintf(W.dir, sizeof W.dir, "%s", dir); snprintf(W.path, sizeof W.path, "%s", path); snprintf(W.name, sizeof W.name, "%s", name); W.state = SEND_LOOKING;
    pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 64 << 10); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); if (pthread_create(&t, &a, work, NULL)) { fail("Not enough memory"); W.state = SEND_FAILED; } return 1;
}
int send_state(char* t, int n) {
    const int s = __atomic_load_n(&W.state, __ATOMIC_ACQUIRE); if (s == SEND_LOOKING) snprintf(t, n, "Looking for the PC..."); else if (s == SEND_GOING) snprintf(t, n, "Sending to %s: %u%%", W.pc, W.size ? (unsigned)((uint64_t)W.sent * 100 / W.size) : 0);
    else if (s == SEND_DONE) snprintf(t, n, "Sent to %s", W.pc); else if (s == SEND_FAILED) snprintf(t, n, "%s", W.why); return s;
}
void send_forget(void) { if (W.state >= SEND_DONE) W.state = SEND_NONE; }
