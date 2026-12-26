/* what replay.inc and riders.inc both see */
#include <psp2/rtc.h>
#include "replay.h"
#define RP_BLOCK (64 << 10)
#define RP_MOST (3 << 20) /* about an hour and a half of quiet riding, half an hour of the wildest */
enum { RP_DT = 1, RP_PAD = 2, RP_SKIP = 4, RP_BUMP = 8, RP_LEFT = 16, RP_CAMERA = 32, RP_CHECK = 64 };
typedef struct { uint32_t tick; int32_t rider, down; float fall[3], push[2]; } rp_note;
static struct {
    volatile int on; /* 1 keeps, 2 plays, 3 kept: the results are up */
    replay_head h; choice_file choice; uint8_t* block[RP_MOST / RP_BLOCK]; uint32_t size, at, nnotes, note_at, note_room; rp_note* note; uint8_t* all; const uint8_t* in; rx_pad pad; float dt; int camera;
    volatile int done, wrong, fast; char path[96];
} RP;
static volatile int g_hold, g_after; /* race.inc */
/* the way back (replay_tape.inc) */
static struct {
    uint8_t* mem; uint32_t stride, cap, n; float every, next, total; pthread_mutex_t lock;
    volatile float time, want, view; volatile int back, pause; /* seconds: played so far; to be played at once; shown, when back */
    int kind; /* the vehicle: 0 a bike, 1 ATV, 3 truck, 5 buggy, 7 UTV */ int cam, open, row, ended; float held, still, idle, told;
} T = {.lock = PTHREAD_MUTEX_INITIALIZER};
