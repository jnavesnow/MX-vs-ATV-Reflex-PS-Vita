#include "rx_api.h"
#include "rx_replay_api.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "events.h"
#include "shared.h"
int rx_session_set_vehicle(struct rx_session*, int, int); extern int rx_trim, rx_trim_early;
static uint64_t R;
static void confirm(struct rx_session* s){ for(int i=0;R&&i<16;i++){ rx_replay_request r; memset(&r,0,sizeof r); r.size=sizeof r; r.version=RX_REPLAY_API_VERSION; if(rx_session_replay_next(s,R,&r)||rx_session_replay_ack(s,R,&r,RX_REPLAY_APPLIED)||rx_session_replay_ack(s,R,&r,RX_REPLAY_PAINTED))return; } }
int main(int c,char**v){ static choice_file q; FILE* f=fopen(v[1],"rb"); fread(&q,sizeof q,1,f); void* cells=malloc(16<<20); int n=fread(cells,1,16<<20,f); ev_choice* e=&q.ev;
 int cls=c>2?atoi(v[2]):e->vehicle_class; int eq=c>3?atoi(v[3]):e->equip; int prof=c>4?atoi(v[4]):1; int trim=c>5?atoi(v[5]):21; if(c>6){e->vehicle_owner=4;e->vehicle_id=atoi(v[6]);}
 if(c<3)printf("%s %s type %d loc %d track %d dur %d %s class %d equip %d owner %d id %d cells %d\n",e->activity,e->level,e->type_id,e->location_id,e->track_id,e->duration,e->duration_type,e->vehicle_class,e->equip,e->vehicle_owner,e->vehicle_id,q.ncells);
 setenv("RX_JOB_THREADS","0",1); struct rx_session* s=rx_session_create(DATA_DIR "/game"); rx_event_spec ev; rx_session_event_default(&ev); snprintf(ev.location,sizeof ev.location,"%s",e->level); snprintf(ev.event_type,sizeof ev.event_type,"%s",e->activity); snprintf(ev.duration_type,sizeof ev.duration_type,"%s",e->duration_type);
 ev.event_type_id=e->type_id; ev.location_id=e->location_id; ev.track_id=e->track_id; ev.duration=e->duration; ev.vehicle_class=cls; ev.riders=1; ev.ai_difficulty=0;
 if(c>6){ rx_session_event_default(&ev); ev.riders=1; snprintf(ev.location,sizeof ev.location,"FR_Cheyenne"); snprintf(ev.event_type,sizeof ev.event_type,"FreeRide"); ev.vehicle_class=cls; }
 if(prof&&q.ncells) rx_session_profile_import(s,cells,q.ncells); if(eq) (void)(rx_session_set_vehicle(s,e->vehicle_owner,e->vehicle_id)); rx_session_replay_begin_event(s,&R); int l=rx_session_event_load(s,&ev); rx_trim=trim; rx_trim_early=trim?49:0; int i=0; for(;i<4000&&rx_session_get_state(s)!=2;i++){ confirm(s); if(rx_session_advance_dt(s,1/60.0f)){printf("err %s\n",rx_session_last_error(s));return 1;} }
 uint32_t h=2166136261u; for(int k=0;k<300;k++){ rx_pad p[4]; memset(p,0,sizeof p); p[0].right_trigger=200; rx_session_set_input(s,NULL,p,1); confirm(s); rx_session_advance_dt(s,1/60.0f); rx_bike_state b; rx_session_bike(s,&b); unsigned char*q=(void*)b.position; for(int j=0;j<sizeof b.position;j++)h=(h^q[j])*16777619u; }
 if(c>6){ rx_appearance a; memset(&a,0,sizeof a); int r=rx_session_appearance(s,0,&a); printf("veh %d class %d: state %d after %d ride %08x\n",e->vehicle_id,cls,rx_session_get_state(s),i,h); return 0; }
 printf("class %d equip %d profile %d trim %d: load %d state %d after %d\n",cls,eq,prof,trim,l,rx_session_get_state(s),i); return 0; }
