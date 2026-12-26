/* ---- Replays (this port's own page, on the original's session list: NetworkSessionSearch.lyr) and the Motocard (Motocard.lyr, MotocardStunts.lyr) ---- */
#include "../app/replay.h"
#include "../net/send.h"
#include <psp2/io/dirent.h>
#define REPLAYS 200
static layer *g_replays, *g_motocard, *g_stunt_page; static struct { int id; replay_head h; } *g_rpl; static int g_nrpl, g_rpl_i, g_rpl_top, g_rpl_ask;
static int replay_newer(const void* a, const void* b) { return *(const int*)b - *(const int*)a; }
static void replays_read(void) {
    g_nrpl = 0; if (!g_rpl && !(g_rpl = malloc(REPLAYS * sizeof *g_rpl))) return; const SceUID d = sceIoDopen(DIR "replays"); if (d < 0) return; SceIoDirent e;
    while (g_nrpl < REPLAYS && (memset(&e, 0, sizeof e), sceIoDread(d, &e) > 0)) { int id; char tail[8] = ""; if (sscanf(e.d_name, "%d.%7s", &id, tail) != 2 || strcmp(tail, "rpl")) continue; char path[128]; snprintf(path, sizeof path, DIR "replays/%04d.rpl", id); FILE* f = fopen(path, "rb"); if (!f) continue; if (fread(&g_rpl[g_nrpl].h, sizeof(replay_head), 1, f) == 1 && g_rpl[g_nrpl].h.magic == REPLAY_MAGIC) g_rpl[g_nrpl++].id = id; fclose(f); }
    sceIoDclose(d); qsort(g_rpl, g_nrpl, sizeof *g_rpl, replay_newer);
}
static void replays_format(void) {
    node *r = g_replays->root, *list = named(r, "SessionList"), *both = named(r, "Vertical List"), *bar = named(r, "Scrollbar"), *s = bar ? named(bar, "Slider") : NULL; if (!list) return; const int rows = list->nkids; char t[160];
    if (g_rpl_i >= g_nrpl) g_rpl_i = g_nrpl ? g_nrpl - 1 : 0; if (g_rpl_i < g_rpl_top) g_rpl_top = g_rpl_i; if (g_rpl_i >= g_rpl_top + rows) g_rpl_top = g_rpl_i - rows + 1; if (g_rpl_top > g_nrpl - rows) g_rpl_top = g_nrpl > rows ? g_nrpl - rows : 0;
    if (both) both->list_index = 0; list->list_index = g_rpl_i - g_rpl_top;
    for (int i = 0; i < rows; i++) {
        node* k = list->kids[i]; const int d = g_rpl_top + i; k->visible = d < g_nrpl; if (!k->visible) continue; const replay_head* h = &g_rpl[d].h;
        put(k, "Name", h->title[0] ? h->title : h->place_name, NULL); if (h->place && h->of > 1) snprintf(t, sizeof t, "%d/%d", h->place, h->of); else t[0] = 0; put(k, "PlayerCount", NULL, t); put(k, "Status", NULL, h->bad ? "Old version" : h->result);
    }
    if (bar) bar->visible = g_nrpl > rows; if (s && g_nrpl > rows) { s->h = bar->h * rows / g_nrpl; s->y = (bar->h - s->h) * g_rpl_top / (g_nrpl - rows); }
    node *none = named(r, "NoSessionsFoundContainer"), *create = named(r, "Create Session Container"), *back = named(r, "CreateSessionBackground"); if (back) back->visible = g_nrpl > 0;
    if (none) { none->visible = !g_nrpl; for (int i = 0; i < none->nkids; i++) if (none->kids[i]->type == N_TEXT) say_in(none->kids[i], "No replays yet: save one after a race"); }
    if (create) { create->visible = g_nrpl > 0; create->focused = 0; if (g_nrpl) { const replay_head* h = &g_rpl[g_rpl_i].h; const char* what = g_rpl_ask ? "Delete it? Cross: yes, Circle: no" : NULL; char kind[64]; static char sent[112]; if (!what && send_state(sent, sizeof sent)) what = sent; snprintf(kind, sizeof kind, "%s", h->activity); if (!what) { snprintf(t, sizeof t, "%s   %d-%02d-%02d %02d:%02d", kind, h->year, h->month, h->day, h->hour, h->minute); what = t; } put(create, "Text", NULL, what); } }
}
static void replays_enter(void) { replays_read(); g_rpl_ask = 0; legend("STR_BACK", g_nrpl ? "DELETE" : NULL, g_nrpl ? "SEND TO PC" : NULL, NULL); header("REPLAYS"); play(g_replays, "LayerIn", g_replays->root); replays_format(); }
static const char* g_replay_file; const char* ui_replay(void) { return g_replay_file; }
static int replays_input(unsigned pressed) {
    const int d = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0; static char name[24];
    { static char was[112]; char now[112] = ""; send_state(now, sizeof now); if (strcmp(was, now)) { snprintf(was, sizeof was, "%s", now); replays_format(); } } /* one is on its way to the computer */
    if (g_rpl_ask) { if (pressed & UI_ACCEPT) { char path[128]; snprintf(path, sizeof path, DIR "replays/%04d.rpl", g_rpl[g_rpl_i].id); remove(path); sfx_ui("Accept"); replays_enter(); } else if (pressed) { g_rpl_ask = 0; sfx_ui("Back"); replays_format(); } return UI_STAY; }
    if (d) { if (g_rpl_i + d >= 0 && g_rpl_i + d < g_nrpl) { g_rpl_i += d; send_forget(); sfx_ui("UpDownDirectional"); replays_format(); } else sfx_ui("DirectionalFail"); }
    if (pressed & UI_MISC && g_nrpl) { char path[128]; snprintf(path, sizeof path, DIR "replays/%04d.rpl", g_rpl[g_rpl_i].id); if (send_replay(DIR, path, path + sizeof DIR "replays/" - 1)) sfx_ui("Accept"), replays_format(); else sfx_ui("DirectionalFail"); }
    else if (pressed & UI_TOGGLE && g_nrpl) { g_rpl_ask = 1; sfx_ui("Accept"); replays_format(); }
    else if (pressed & UI_ACCEPT && g_nrpl) { if (g_rpl[g_rpl_i].h.bad || !gfx_track_here(g_rpl[g_rpl_i].h.level)) { sfx_ui("DirectionalFail"); return UI_STAY; } sfx_ui("Accept"); snprintf(name, sizeof name, "%04d.rpl", g_rpl[g_rpl_i].id); g_replay_file = name; return UI_RACE; }
    else if (pressed & UI_BACK) { sfx_ui("Back"); send_forget(); leave(P_MENU); }
    return UI_STAY;
}
/* Motocard.lua, PopulateLocalInformation. Of its rows the tricks are here; the leaderboards, the highlights and the name's keyboard are not in the port */
static void motocard_enter(void) {
    legend("STR_BACK", NULL, NULL, NULL); header("STR_MOTOCARD"); play(g_motocard, "LayerIn", g_motocard->root); node *r = g_motocard->root, *list = named(r, "NavListContainer"); char t[96];
    if (list) { list->list_index = 0; for (int i = 0; i < list->nkids; i++) { list->kids[i]->visible = !i; if (!i) put(list->kids[i], "Text", "STR_STUNTS", NULL); } }
    int number, percent; events_card(&number, &percent); snprintf(t, sizeof t, "%d", number); put(r, "NumberTextComponent", NULL, number >= 0 ? t : ""); put(r, "PrimaryNameTextComponent", NULL, "Player"); set_shown(r, "SecondaryNameTextComponent", 0); set_shown(r, "OnlineInformationContainer", 0); set_shown(r, "MotocardHighlights.component", 0); set_shown(r, "HighlightsContainer", 0); set_shown(r, "System Keyboard", 0);
    char k[64]; key_text("EMB_CAREER_PROGRESS", k, sizeof k); snprintf(t, sizeof t, "%s%d%%", k, percent); put(r, "CareerProgressText", NULL, t); key_text("EMB_TOTAL_CREDITS", k, sizeof k); const int b = events_balance(); if (b > 999999) snprintf(t, sizeof t, "%s%d,%03d,%03d", k, b / 1000000, b / 1000 % 1000, b % 1000); else if (b > 999) snprintf(t, sizeof t, "%s%d,%03d", k, b / 1000, b % 1000); else snprintf(t, sizeof t, "%s%d", k, b); put(r, "TotalCreditsText", NULL, t);
}
static void motocard_input(unsigned pressed) { if (pressed & UI_ACCEPT) { sfx_ui("Accept"); leave(P_TRICKS); } else if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_CAREER); } }
static void tricks_enter(void) { legend("STR_BACK", NULL, NULL, NULL); header("STR_STUNTS"); g_stunt = g_stunt_top = 0; stunts_format(); }
static void tricks_input(unsigned pressed) {
    const int d = pressed & UI_DOWN ? 1 : pressed & UI_UP ? -1 : 0; if (d) { if (g_stunt + d >= 0 && g_stunt + d < NSTUNTS) { g_stunt += d; stunts_format(); sfx_ui("UpDownDirectional"); } else sfx_ui("DirectionalFail"); }
    if (pressed & UI_BACK) { sfx_ui("Back"); leave(P_MOTOCARD); }
}
static void replays_load(void) {
    g_replays = layer_load("NetworkSessionSearch.lyr"); static const char* const unused[] = {"SearchingContainer", "ListInformationContainer", "SessionInformation"}; for (int i = 0; i < 3; i++) set_shown(g_replays->root, unused[i], 0);
    g_motocard = layer_load("Motocard.lyr"); g_stunt_page = layer_load("MotocardStunts.lyr"); set_shown(g_stunt_page->root, "RenderTarget", 0); set_shown(g_stunt_page->root, "LoadingSpinner", 0); strings_load("InGame.ENG", "MXRaven_Stunts");
    if ((g_stunt_panel = named(g_stunt_page->root, "StuntPreview.component"))) g_stunt_panel->focused = 1, g_stunt_list = named(g_stunt_panel, "NavListContainer");
}
