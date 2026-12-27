/* the Vita's network, once in a start of the program (its memory stays its own when a race follows the menus: app/soft.inc) */
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include <stdio.h>
char wake_said[128];
void net_wake(void) { static int up; if (up++) return; static char room[256 << 10] __attribute__((aligned(64))); const int m = sceSysmoduleLoadModule(SCE_SYSMODULE_NET); SceNetInitParam p = {room, sizeof room, 0}; const int n = sceNetInit(&p), c = sceNetCtlInit(); snprintf(wake_said, sizeof wake_said, "net: module %#x, start %#x, control %#x", (unsigned)m, (unsigned)n, (unsigned)c); }
