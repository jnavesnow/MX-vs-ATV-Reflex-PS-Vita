/* Headless rxcore smoke test: load the reference event, wait for the race, then run 600 fixed 60 Hz frames with scripted
 * throttle and steering. Needs the game's imported files in ux0:data/rxsmoke/game. Output: ux0:data/rxsmoke/log.txt. */
#include "rx_api.h"
#ifdef RXSMOKE_VITA_MEM
#include "rx_heap.h"
#include "rx_vita_mem.h"
#endif
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __vita__
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
int _newlib_heap_size_user = 320 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;
#endif

#ifndef DATA_DIR
#define DATA_DIR "ux0:data/rxsmoke"
#endif
#ifndef RX_TRIM_DEFAULT
#define RX_TRIM_DEFAULT 0
#endif
#ifndef RIDERS
#define RIDERS 1
#endif
#ifndef TICKS
#define TICKS 6000
#endif

static FILE* g_log;

static void say(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
#ifdef __vita__
    sceClibPrintf("%s", line);
#else
    fputs(line, stdout);
#endif
    if (g_log) { fputs(line, g_log); fflush(g_log); }
}

/* Wall-clock microseconds, for the cost of a frame. */
static unsigned long long now_us(void) {
#ifdef __vita__
    return sceKernelGetProcessTimeWide();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned long long)t.tv_sec * 1000000ull + (unsigned long long)t.tv_nsec / 1000ull;
#endif
}

static int bad_floats(const float* v, int n) {
    int bad = 0;
    for (int i = 0; i < n; i++) if (!isfinite(v[i])) bad++;
    return bad;
}

static void report_memory(void) {
#ifdef RXSMOKE_VITA_MEM
    uint32_t top = RX_VITA_HEAP_LO;
    for (int i = 0; i < rx_heap_blocks(); i++) {
        rx_addr a; uint32_t size; int live;
        rx_heap_block(i, &a, &size, &live);
        if (a + size > top) top = a + size;
    }
    say("game heap used %.1f of %u MiB; stray bytes written %u\n", (top - RX_VITA_HEAP_LO) / 1048576.0,
        (unsigned)RX_VITA_HEAP_MB, (unsigned)rx_vita_stray_bytes());
#endif
}

static int run(void) {
    struct rx_session* s = rx_session_create(DATA_DIR "/game");
    if (!s) { say("FAIL create: %s\n", rx_session_last_error(NULL)); return 1; }

    rx_event_spec event;
    rx_session_event_default(&event);
    event.riders = RIDERS;
    if (rx_session_event_load(s, &event) != 0) { say("FAIL event load: %s\n", rx_session_last_error(s)); return 1; }

    int warmup = 0;
    while (rx_session_get_state(s) != RX_SESSION_RACING && warmup < 4000) {
        if (rx_session_advance(s) != 0) { say("FAIL warmup frame %d: %s\n", warmup, rx_session_last_error(s)); return 1; }
        warmup++;
    }
    if (rx_session_get_state(s) != RX_SESSION_RACING) { say("FAIL race never started (%d frames)\n", warmup); return 1; }
    say("racing after %d warmup frames\n", warmup);

    { extern int rx_trim; const char* e = getenv("RX_TRIM"); rx_trim = e ? atoi(e) : RX_TRIM_DEFAULT; say("trim %d\n", rx_trim); }
    unsigned long long hash = 1469598103934665603ull;
    int nan_total = 0, missing = 0;
    unsigned long long total_us = 0, worst_us = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        rx_pad pads[4];
        memset(pads, 0, sizeof pads);
        pads[0].right_trigger = 255;                                              /* throttle */
        pads[0].lx = (int16_t)(12000.0f * sinf((float)tick * 6.2831853f / 240.0f)); /* 4 s steering sweep */
        rx_session_set_input(s, NULL, pads, 1u);
        pads[0].ly = (int16_t)(20000.0f * sinf((float)tick * 6.2831853f / 310.0f)); /* lean back and forth */
        pads[0].rx = (int16_t)((tick / 500) % 2 ? 15000.0f * sinf((float)tick * 6.2831853f / 170.0f) : 0.0f);
        const unsigned long long before = now_us();
        if (rx_session_advance(s) != 0) { say("FAIL tick %d: %s\n", tick, rx_session_last_error(s)); return 1; }
        const unsigned long long took = now_us() - before;
        total_us += took;
        if (took > worst_us) worst_us = took;

        rx_bike_state bike;
        rx_onboard_state onboard;
        if (rx_session_bike(s, &bike) != 0 || rx_session_onboard_state(s, &onboard) != 0) { missing++; continue; }
        const int nan = bad_floats(&bike.position[0][0], 16) + bad_floats(&bike.orientation[0][0], 16) +
                        bad_floats(bike.velocity, 4) + bad_floats(&bike.speed, 1);
        nan_total += nan;
        {
            const unsigned char* p[3] = {(const unsigned char*)&bike.position[0][0], (const unsigned char*)&bike.orientation[0][0], (const unsigned char*)bike.velocity};
            const unsigned len[3] = {64, 64, 16};
            for (int k = 0; k < 3; k++) for (unsigned i = 0; i < len[k]; i++) hash = (hash ^ p[k][i]) * 1099511628211ull;
            if (tick % 500 == 499) say("fingerprint at %4d: %016llx\n", tick, hash);
        }
        if (tick % 30 == 0 || tick == TICKS - 1 || nan)
            say("tick %3d pos %.3f %.3f %.3f speed %.2f throttle %.2f steer %.2f front %d rear %d valid %d nonfinite %d\n",
                tick, bike.position[0][0], bike.position[0][1], bike.position[0][2], bike.speed, bike.inputs[0], bike.inputs[4],
                onboard.front_grounded, onboard.rear_grounded, onboard.contacts_valid, nan);
    }
    say("%s: %d ticks, %d non-finite values, %d ticks without a bike\n",
        (nan_total || missing) ? "FAIL" : "PASS", TICKS, nan_total, missing);
    say("frame time: average %.2f ms, worst %.2f ms (16.67 ms is 60 fps)\n", total_us / 1000.0 / TICKS, worst_us / 1000.0);
    report_memory();
    rx_session_destroy(s);
    return (nan_total || missing) ? 1 : 0;
}

int main(void) {
#ifdef __vita__
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(DATA_DIR, 0777);
#endif
    g_log = fopen(DATA_DIR "/log.txt", "w");
    setenv("RX_JOB_THREADS", "0", 1); /* single-threaded: the job contexts and thread pool stay unused */
    const int rc = run();
    if (g_log) fclose(g_log);
#ifdef __vita__
    sceKernelExitProcess(rc);
#endif
    return rc;
}
