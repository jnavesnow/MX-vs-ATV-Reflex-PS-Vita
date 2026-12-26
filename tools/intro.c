/* intro <trim> <Activity/LEVEL[/track]> <early trim>: every step before the gate drops: the cost, and all that is seen (cameras, bike, rider, the scene's own riders) and 10 s of riding as hashes */
#include <unistd.h>
/* finish <savings (rx_trim)>: rides a one-lap race along its line on the Mac, then times each second after the finish until the results are up; the number in front is of every bone of bike and rider in every step so far */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "rx_api.h"
#include "rx_replay_api.h"
#include "rx_results.h"
#include "events.h"
#include "rx_podium_api.h"
#include "fmt_db.h"
int rx_session_skip_scenario(struct rx_session*);
extern int rx_trim, rx_trim_early, rx_trim_now; extern uint32_t rx_stage_us[16], (*rx_stage_clock)(void);
static double now(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static uint32_t us(void) { return (uint32_t)(now() * 1000); }
static uint64_t g_replay; static int g_fades;
static void confirm(struct rx_session* s) { for (int i = 0; g_replay && i < 16; i++) { rx_replay_request r; memset(&r, 0, sizeof r); r.size = sizeof r; r.version = RX_REPLAY_API_VERSION; if (rx_session_replay_next(s, g_replay, &r) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_APPLIED) || rx_session_replay_ack(s, g_replay, &r, RX_REPLAY_PAINTED)) return; g_fades++; } }
static void self_ride(struct rx_session* s, rx_pad* pad, long tick) {
    static float line[4096 * 3], at[96 * 16], was[2]; static int stuck, resetting; static int16_t steer; static uint8_t gas = 255;
    if (tick % 4 == 0 && rx_session_bike_pose(s, at, 96) > 0) {
        const int n = rx_session_race_line(s, line, 4096);
        for (int i = 0; i < n; i++) { const float dx = line[3 * i] - at[12], dz = line[3 * i + 2] - at[14]; if (dx * dx + dz * dz < 1600) continue; const float turn = atan2f(dx * at[0] + dz * at[2], dx * at[8] + dz * at[10]), x = turn * 45000; steer = x > 32000 ? 32000 : x < -32000 ? -32000 : x; gas = fabsf(turn) < 0.4f ? 230 : 110; break; }
        if (tick % 360 == 0) { const float dx = at[12] - was[0], dz = at[14] - was[1]; stuck = rx_session_get_state(s) == RX_SESSION_RACING && dx * dx + dz * dz < 64; if (stuck) resetting = 30; was[0] = at[12]; was[1] = at[14]; }
    }
    pad->lx = steer; pad->right_trigger = gas; if (resetting) resetting--, pad->buttons |= 0x20;
}

uint64_t g_seen; 
int main(int c,char**v){ setenv("RX_JOB_THREADS","0",1); ev_choice e; events_load(fmt_install_open(DATA_DIR "/game")); events_parse(v[2],&e); struct rx_session* s=rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev);
 snprintf(ev.location,sizeof ev.location,"%s",e.level); snprintf(ev.event_type,sizeof ev.event_type,"%s",e.activity); snprintf(ev.duration_type,sizeof ev.duration_type,"%s",e.duration_type); ev.event_type_id=e.type_id; ev.location_id=e.location_id; ev.track_id=e.track_id; ev.duration=e.duration; ev.vehicle_class=e.vehicle_class; ev.riders=1;
 rx_session_replay_begin_event(s,&g_replay); if(rx_session_event_load(s,&ev))return 1; rx_trim=atoi(v[1]); rx_trim_early=c>3?atoi(v[3]):17; rx_stage_clock=us; double ct[2]={0}; int n[2]={0}; uint32_t sum[2][16]={{0}}; uint64_t h=14695981039346656037u;
 for(long t=0,go=0;t<60*60;t++){ int st=rx_session_get_state(s); if(st==2&&!go)go=t; if(go&&t>go+(getenv("ONLY")?0:600))break; if(getenv("ONLY")&&t==220){printf("pid %d\n",getpid());fflush(stdout);} if(getenv("ONLY")&&st==1&&t>400&&t%2==0){} int k=st==2; const int cnt=st>=1; rx_pad pad[4]; memset(pad,0,sizeof pad); if(st==2)pad[0].right_trigger=200; rx_session_set_input(s,NULL,pad,1); confirm(s); memset(rx_stage_us,0,sizeof rx_stage_us); double a=now(); if(rx_session_advance_dt(s,1/60.0f))return 1; if(cnt)ct[k]+=now()-a; if(k==0){ static float m[96*16]; static uint64_t H=14695981039346656037u; int q; 
 #define HH(p,z) for(int j=0;j<(int)(z);j++)H=(H^((uint8_t*)(p))[j])*1099511628211u
 q=rx_session_bike_pose(s,m,96); HH(m,q*64); q=rx_session_rider_pose(s,m,96); HH(m,q*64); rx_camera cam; if(!rx_session_camera(s,&cam))HH(&cam,sizeof cam); rx_podium_info i; memset(&i,0,sizeof i); static rx_podium_rider w[4]; static float b[4*96*16]; rx_podium_slot sl[4]; memset(sl,0,sizeof sl); rx_session_podium(s,&i,w,4,b,4*96,sl,4); HH(&i.step,4); HH(sl,sizeof sl); HH(b,i.matrices*64); extern uint64_t g_seen; g_seen=H; } { static int steps; if(!k) steps++; } if(cnt){n[k]++; for(int j=0;j<16;j++)sum[k][j]+=rx_stage_us[j];} if(st==2){ rx_bike_state b; rx_session_bike(s,&b); for(int j=0;j<sizeof b.position;j++)h=(h^((uint8_t*)b.position)[j])*1099511628211u; } if(getenv("HOLD")&&st==1&&t==300)usleep(1); }
 for(int k=0;k<2;k++){ printf("%s %s: %d steps, mean %.3f ms; stages ruts crash rider bike scene camera race solver engine:",v[2],k?"racing":"before",n[k],ct[k]/n[k]); for(int j=0;j<16;j++)printf(" %.3f",sum[k][j]/1000.0/n[k]); printf(" ride %016llx\n",(unsigned long long)h);} printf("%s seen %016llx start %d ride %016llx mean %.3f\n",v[2],(unsigned long long)g_seen,n[0],(unsigned long long)h,ct[0]/n[0]); return 0; }
