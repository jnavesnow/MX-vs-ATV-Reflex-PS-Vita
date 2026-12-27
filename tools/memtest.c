/* tools/memtest.c: how high the core's heap goes: "lot", or an event (level activity) -> a line a phase */
#include "rx_api.h"
#include "rx_test_drive.h"
#include "rx_heap.h"
#include "rx_vita_mem.h"
#include <stdio.h>
int rx_session_set_vehicle(struct rx_session* s, int owner, int id);
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <malloc/malloc.h>
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static double t0;
static void tell(const char* what){ uint32_t top=RX_VITA_HEAP_LO,live=0; int n=rx_heap_blocks(); for(int i=0;i<n;i++){rx_addr a;uint32_t s;int l;rx_heap_block(i,&a,&s,&l);if(a+s>top)top=a+s;if(l)live+=s;} struct mstats m=mstats(); printf("%-10s %6.0f ms  heap top %6.1f live %6.1f MB, %d blocks; malloc besides regions %.1f MB\n",what,now()-t0,(top-RX_VITA_HEAP_LO)/1048576.0,live/1048576.0,n,m.bytes_used/1048576.0-RX_VITA_HEAP_MB-0x18+0); }
extern int rx_trim, rx_trim_early;
/* which 64 KB pieces hold anything, and which change after the start-up */
static const uint32_t R[][2]={{0,0x01000000},{0x0e000000,0x300000},{RX_VITA_HEAP_LO,64u<<20},{0x78400000,0x200000},{0x7f000000,0x100000},{0x7fe00000,0x200000}};
static uint64_t H0[6][1024]; static uint64_t hs(uint32_t a){const uint64_t*p=(void*)rx_host(a);uint64_t h=1,o=0;for(int i=0;i<8192;i++){h=(h^p[i])*0x9E3779B97F4A7C15ull;h^=h>>29;o|=p[i];}return o?h|1:0;}
static void pages(int first){ for(int r=0;r<6;r++){int n=R[r][1]>>16,used=0,ch=0;char map[1100]={0};for(int i=0;i<n;i++){uint64_t h=hs(R[r][0]+(i<<16));if(first)H0[r][i]=h;used+=h!=0;ch+=h!=H0[r][i];map[i]=h!=H0[r][i]?'#':h?'.':' ';} printf("%s region %08x: %d of %d pieces used, %d changed\n",first?"start":"end",R[r][0],used,n,ch); if(!first&&getenv("MAP"))for(int i=0;i<n;i+=64)printf("   %4d MB |%.64s|\n",i/16,map+i);} }
static int bysize(const void*a,const void*b){uint32_t x=((uint32_t*)a)[1],y=((uint32_t*)b)[1];return x<y?1:x>y?-1:0;}
static void biggest(void){int n=rx_heap_blocks(),k=0;uint32_t(*b)[2]=malloc(n*8);uint64_t cum=0;for(int i=0;i<n;i++){rx_addr a;uint32_t s;int l;rx_heap_block(i,&a,&s,&l);if(l){b[k][0]=a;b[k++][1]=s;}}qsort(b,k,8,bysize);for(int i=0;i<k;i++){cum+=b[i][1];if(i<25)printf("  block %08x %.2f MB\n",b[i][0],b[i][1]/1048576.0);if(i==24||i==99||i==999||i==9999)printf(" the %d biggest: %.1f MB\n",i+1,cum/1048576.0);}}
/* TRAP=<file>: every 16 KB page of the start-up memory written after it, by write protection; then the 64 KB pieces of all the blocks lying in those pages, one "region piece" a line */
#include <signal.h>
#include <sys/mman.h>
static uint8_t wrote[6][4096]; static uint32_t (*B0)[2]; static int nb0; static volatile int quick;
#include <sys/ucontext.h>
#include <dlfcn.h>
static void* pcs[6][4096];
static void trap(int sig,siginfo_t*i,void*u){ uint8_t*p=i->si_addr; for(int r=0;r<6;r++){uint8_t*h=rx_host(R[r][0]); if(p>=h&&p<h+R[r][1]){int k=(p-h)>>14;wrote[r][k]=1;{void*pc=(void*)((ucontext_t*)u)->uc_mcontext->__ss.__pc;Dl_info d;if(dladdr(pc,&d)&&d.dli_fname&&strstr(d.dli_fname,"libsystem_platform"))pc=(void*)((ucontext_t*)u)->uc_mcontext->__ss.__lr;pcs[r][k]=pc;}mprotect(h+((size_t)k<<14),16384,PROT_READ|PROT_WRITE);return;}} signal(sig,SIG_DFL); }
static uint32_t limit(int r){return r==2?60u<<20:R[r][1];}
static uint8_t *snap,*hitb;static void trap_on(void){snap=malloc(60<<20);memcpy(snap,rx_host(R[2][0]),60<<20);hitb=calloc(rx_heap_blocks(),1); nb0=rx_heap_blocks();B0=malloc(nb0*8);for(int i=0;i<nb0;i++){int l;rx_heap_block(i,&B0[i][0],&B0[i][1],&l);} if(getenv("BLOCKS")){FILE*f=fopen(getenv("BLOCKS"),"w");for(int i=0;i<nb0;i++)fprintf(f,"%u %u\n",B0[i][0]-R[2][0],B0[i][1]);fclose(f);} struct sigaction a={0};a.sa_sigaction=trap;a.sa_flags=SA_SIGINFO|SA_NODEFER;sigaction(SIGBUS,&a,0);sigaction(SIGSEGV,&a,0); for(int r=2;r<3;r++){if((uintptr_t)rx_host(R[r][0])&16383){printf("not on a page\n");exit(1);}mprotect(rx_host(R[r][0]),limit(r),PROT_READ);} }
static uint8_t *snap,*hitb; static void look(void){ if(!snap)return; uint8_t*h=rx_host(R[2][0]); for(int k=0;k<(int)(limit(2)>>14);k++){ if(!wrote[2][k]||!memcmp(h+(k<<14),snap+(k<<14),16384))continue; int lo=0,hi=nb0-1;uint32_t pa=R[2][0]+(k<<14); while(lo<hi){int m=(lo+hi)/2;if(B0[m][0]+B0[m][1]>pa)hi=m;else lo=m+1;} for(int i=lo;i<nb0&&B0[i][0]<pa+16384;i++)if(!hitb[i]&&memcmp(rx_host(B0[i][0]),snap+(B0[i][0]-R[2][0]),B0[i][1]))hitb[i]=1; } }
static void trap_out(const char*path){ static uint8_t piece[6][1024]; int n=0,w=0; look(); for(int r=0;r<6;r++)for(int k=0;k<(int)(limit(r)>>14);k++)if(wrote[r][k]){w++;if(r!=2)piece[r][k>>2]=1;}
 uint32_t big=0; for(int i=0;i<nb0;i++){uint32_t a=B0[i][0]-R[2][0],e=a+B0[i][1]-1;int hit=hitb[i];for(uint32_t k=(a+16383)>>14;(k+1)<<14<=e+1&&k<4096;k++)hit|=wrote[2][k];hitb[i]=hit;if(hit)for(uint32_t k=a>>16;k<=e>>16&&k<1024;k++)piece[2][k]=1;}
 { extern uint32_t rx_vita_dummy; }
 if(getenv("BIG")) for(int i=0;i<nb0;i++) if(B0[i][1]>=65536){uint32_t a=B0[i][0]-R[2][0],e=a+B0[i][1]-1;int h=0,t=0;void*pc=0,*pl=0;for(uint32_t k=a>>14;k<=e>>14;k++){t++;if(wrote[2][k]){h++;if(!pc)pc=pcs[2][k];pl=pcs[2][k];}} if(h&&hitb[i]){Dl_info d={0},g={0};dladdr(pc,&d);dladdr(pl,&g);printf(" big %08x %7u bytes: %d of %d pages; first %s last %s\n",B0[i][0],B0[i][1],h,t,d.dli_sname,g.dli_sname);}}
 FILE*f=fopen(path,"w");for(int r=0;r<6;r++)for(int k=0;k<(int)(limit(r)>>16);k++)if(piece[r][k])fprintf(f,"%d %d\n",r,k),n++;fclose(f);printf("%d pages written, %d pieces private\n",w,n);}
static void ruts(const char* when){ static const uint32_t a[3]={0x12c38970,0x13038a50,0x13438b50}; if(!getenv("RUTS"))return; for(int k=0;k<3;k++){const uint32_t*p=(void*)rx_host(a[k]);int d=0;for(int i=1;i<1<<20;i++)d+=p[i]!=p[0];printf("ruts %s %08x: %08x, %d differ\n",when,a[k],p[0],d);} }
static int ruts2(void){ static int worst=-1; static const uint32_t a[3]={0x12c38970,0x13038a50,0x13438b50}; if(!getenv("RUTS"))return 0; int d=0; for(int k=0;k<3;k++){const uint32_t*p=(void*)rx_host(a[k]);for(int i=0;i<1<<20;i++)d+=p[i]!=0;} if(d>worst)printf("ruts while loading: %d not zero\n",worst=d); return 0; }
int main(int c,char**v){ setenv("RX_JOB_THREADS","0",1); t0=now(); struct rx_session* s=rx_session_create(DATA_DIR "/game"); if(!s){printf("create: %s\n",rx_session_last_error(NULL));return 1;} tell("create"); ruts("start"); if(getenv("BIG"))biggest(); pages(1);
 if(getenv("TRAP"))trap_on(); /* right after the start: the profile and the vehicle come once an event is chosen (app/soft.inc) */
 {const char*p=getenv("CELLS");FILE*f=p?fopen(p,"rb"):NULL;if(f){static char m[4<<20];int n=fread(m,1,sizeof m,f)/sizeof(rx_profile_cell);fclose(f);if(rx_session_profile_import(s,(void*)m,n)){printf("step: profile not taken\n");return 1;}}}
 {const char*e=getenv("VEHICLE");int o=4,id;if(e&&sscanf(e,"%d %d",&o,&id)==2&&rx_session_set_vehicle(s,o,id))printf("vehicle not set\n");} const int lot=!strcmp(v[1],"lot");
 if(lot){ if(rx_session_test_drive_start(s,NULL)){printf("lot: %s\n",rx_session_last_error(s));return 1;} }
 else { rx_event_spec e; rx_session_event_default(&e); snprintf(e.location,sizeof e.location,"%s",v[1]); snprintf(e.event_type,sizeof e.event_type,"%s",v[2]); e.riders=1; if(rx_session_event_load(s,&e)){printf("event: %s\n",rx_session_last_error(s));return 1;} }
 tell("loaded"); rx_trim=21; rx_trim_early=49; rx_camera cam; int i=0;
 for(;ruts2(),i<4000&&!(rx_session_get_state(s)==RX_SESSION_RACING&&(!lot||!rx_session_camera(s,&cam)));i++) if(i%20==0)look();if(rx_session_advance_dt(s,1/60.f)){printf("start: %s\n",rx_session_last_error(s));return 1;}
 printf("state %d after %d steps\n",rx_session_get_state(s),i); tell("racing"); ruts("ready"); double t=now(); int N=getenv("STEPS")?atoi(getenv("STEPS")):1800; for(i=0;i<N;i++){rx_pad p[4];memset(p,0,sizeof p);p[0].right_trigger=200;p[0].lx=(int16_t)((i/90%2?1:-1)*(9000+(i/600%3)*10000));p[0].ly=(int16_t)(i/70%3*20000-20000);p[0].rx=(int16_t)(i/110%3*20000-20000);p[0].ry=(int16_t)(i/50%3*20000-20000);if(i%900>860)p[0].left_trigger=255,p[0].right_trigger=0;if(i%1000>990)p[0].buttons|=0x20;if(i%130<4)p[0].buttons|=1u<<(12+i/130%4);rx_session_set_input(s,NULL,p,1);if(i%20==0)look();if(rx_session_advance_dt(s,1/60.f)){printf("step: %s\n",rx_session_last_error(s));return 1;}} printf("%.2f ms a step\n",(now()-t)/N); if(getenv("TRAP"))trap_out(getenv("TRAP")); tell("ridden"); pages(0); rx_terrain_info ti; if(!rx_session_terrain(s,&ti)) printf("ground %d samples; ",(int)ti.samples); rx_bike_state b; rx_session_bike(s,&b); printf("bike %.0f %.0f %.0f, %d props\n",b.position[0][0],b.position[0][1],b.position[0][2],rx_session_props(s,NULL,0)); return 0; }
