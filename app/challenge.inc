/* ---- Career's challenges against recorded rivals: who leads, who goes, and the table at the end, by the original's rules. The player's own part (laps,
 * sections, judges, clocks) is the core's; here the recording is put beside it. ---- */
static ai_note* g_note; static uint32_t g_notes; static ai_judged g_judged[FIELD]; /* the recording's end (pack.h) */
static int format(void) { return g_choice.ev.series ? g_choice.ev.format : SERIES_SINGLE; }
static struct { int out, won, place, order, gone[FIELD]; uint32_t when[FIELD], mine[AI_LAPS + 1]; } E; /* Eliminator; gone: 1 for the first, 2 for the second ... */
static struct { uint32_t at; float best[8], by[FIELD + 1][8]; int holder[8], took[FIELD + 1], held[FIELD + 1]; } S; /* Section Race; 0 is the player */
static struct { volatile int due; int left, out; } g_left; /* for the game's thread */
static uint32_t ai_home(int i, int laps);
int rx_vita_left(struct rx_session* s, int left, int out); int rx_vita_sections(struct rx_session* s, int slot, float* out, int max); int rx_vita_failed(struct rx_session* s); extern int rx_vita_mode, rx_vita_others;

static void notes_read(FILE* f, uint32_t riders) {
    uint32_t end[2] = {0}; g_notes = 0; if (fseek(f, -8, SEEK_END) || fread(end, 4, 2, f) != 2 || end[1] != AI_MAGIC_NOTES || end[0] > 20000) return;
    if (fseek(f, -(long)(8 + riders * sizeof(ai_judged) + end[0] * sizeof(ai_note)), SEEK_END) || !(g_note = malloc(end[0] * sizeof *g_note + 1)) || fread(g_note, sizeof *g_note, end[0], f) != end[0]) return;
    g_notes = end[0]; fread(g_judged, sizeof *g_judged, riders < FIELD ? riders : FIELD, f);
}
static const char* who_is(int i) { return i < 0 ? g_results.row[0].name[0] ? g_results.row[0].name : "Player 1" : A.r[i].name; }
/* Eliminator (0x00567640): with every lap the last one goes, until one is left */
static void eliminate(ui_hud* h, uint32_t tick) {
    static char text[2][48]; static unsigned times;
    for (int k = 1; k <= h->laps_done && k <= AI_LAPS; k++) if (!E.mine[k]) E.mine[k] = tick ? tick : 1;
    while (tick && !E.out && !E.won && E.order < A.all) {
        const int lap = E.order + 1, left = A.all + 1 - E.order; int done = 0, who = -1; uint32_t worst = 0;
        for (int i = -1; i < A.all; i++) { if (i >= 0 && E.gone[i]) continue; const uint32_t t = i < 0 ? E.mine[lap] ? E.mine[lap] : ~0u : ai_home(i, lap); done += t <= tick; if (t >= worst) worst = t, who = i; }
        if (done < left - 1) break;
        int first = -1; if (A.ahead) { int best = -1; for (int i = 0; i < A.all; i++) { const int at = E.gone[i] ? -1 : A.along[(tick / AI_STEP < A.h.frames ? tick / AI_STEP : A.h.frames - 1) * A.h.riders + i]; if (at > best) best = at, first = i; } }
        snprintf(text[0], sizeof text[0], "%s", who_is(first)); snprintf(text[1], sizeof text[1], "%s", who_is(who)); times++; say("%s is out, %d left", text[1], left - 1);
        if (who < 0) { E.out = 1; E.place = left; g_left.left = E.order; g_left.out = 1; __atomic_store_n(&g_left.due, 1, __ATOMIC_RELEASE); E.order++; break; }
        E.gone[who] = ++E.order; E.when[who] = tick;
        if (left == 2) { E.won = 1; E.place = 1; g_left.left = 1; g_left.out = 0; __atomic_store_n(&g_left.due, 1, __ATOMIC_RELEASE); }
    }
    h->mode = 5; h->left = A.all + 1 - E.order; h->gone_events = times; memcpy(h->gone_text, text, sizeof text); h->place = E.place ? E.place : 1 + A.ahead; h->riders = A.all + 1;
}
/* Section Race: whoever has the best time in a section holds it; most sections lead, and of as many whoever took one more often (0x00513080) */
static void section_best(int who, int k, float t) { if (k < 0 || k >= 8 || !(t > 0)) return; S.by[who][k] = t; if (!S.best[k] || t < S.best[k]) S.best[k] = t, S.holder[k] = who, S.took[who]++; }
static int section_before(int a, int b) { return S.held[a] != S.held[b] ? S.held[a] > S.held[b] : S.took[a] > S.took[b]; }
static void sections(ui_hud* h, uint32_t tick) {
    for (; S.at < g_notes && g_note[S.at].tick <= tick; S.at++) if (g_note[S.at].rider < A.all) section_best(g_note[S.at].rider + 1, g_note[S.at].what, g_note[S.at].value);
    for (int k = 0; k < 8; k++) if (h->mine[k] > 0 && h->mine[k] < 3e38f && h->mine[k] != S.by[0][k]) section_best(0, k, h->mine[k]);
    memset(S.held, 0, sizeof S.held); for (int k = 0; k < 8; k++) if (S.best[k]) S.held[S.holder[k]]++;
    h->riders = A.all + 1; h->place = 1; for (int i = 1; i <= A.all; i++) h->place += section_before(i, 0);
    if (h->section >= 0 && h->section < 8) h->section_best = S.best[h->section]; for (int k = 0; k < 5; k++) { h->leader[k][0] = 0; if (S.best[k]) snprintf(h->leader[k], sizeof h->leader[k], "%s", who_is(S.holder[k] - 1)); }
}
static void ordinal(char* o, int n) { snprintf(o, 16, "%d%s", n, n % 100 >= 11 && n % 100 <= 13 ? "TH" : n % 10 == 1 ? "ST" : n % 10 == 2 ? "ND" : n % 10 == 3 ? "RD" : "TH"); }
static void ai_time(char* o, float s);
/* the table in these formats; 0: an ordinary race's */
static int format_results(ui_results* r, int laps) {
    const int f = format(); if (f != SERIES_ELIMINATOR && f != SERIES_SECTION && f != SERIES_FREESTYLE) return 0;
    double key[FIELD + 1]; int order[FIELD + 1]; const ui_results o = *r; const float score = (float)atof(o.row[0].cell[0]);
    for (int i = 0; i <= A.all; i++) {
        order[i] = i; const int k = i - 1;
        if (f == SERIES_FREESTYLE) key[i] = i ? g_judged[k].score : score;
        else if (f == SERIES_SECTION) key[i] = S.held[i] * 1000.0 + S.took[i];
        else if (i) key[i] = E.gone[k] ? E.gone[k] - 100.0 : 1e6 - fminf(ai_home(k, laps), 9e5f); else key[i] = E.won ? 1e7 : E.place ? A.all + 1 - E.place + 1 - 100.0 : 1e6 - (double)A.mine;
    }
    for (int i = 1; i <= A.all; i++) for (int k = i; k && key[order[k]] > key[order[k - 1]]; k--) { const int t = order[k]; order[k] = order[k - 1]; order[k - 1] = t; }
    r->rows = A.all + 1; for (int n = 0; n <= A.all; n++) {
        const int i = order[n], k = i - 1; if (n >= UI_RESULT_ROWS) break; memset(&r->row[n], 0, sizeof r->row[n]); if (!i) { r->row[n] = o.row[0]; A.finish = n + 1; } else snprintf(r->row[n].name, sizeof r->row[n].name, "%s", A.r[k].name); r->row[n].index = n; char (*c)[UI_CELL] = r->row[n].cell;
        if (f == SERIES_FREESTYLE) { if (i) { snprintf(c[0], UI_CELL, "%3.2f", g_judged[k].score); if (g_judged[k].trick[0]) snprintf(c[1], UI_CELL, "%3.2f", g_judged[k].best), snprintf(c[2], UI_CELL, "%s", g_judged[k].trick); } }
        else if (f == SERIES_SECTION) { int b = -1; for (int j = 0; j < 8; j++) if (S.by[i][j] > 0 && (b < 0 || S.by[i][j] < S.by[i][b])) b = j; snprintf(c[0], UI_CELL, "%d", S.held[i]); c[1][0] = 0; if (b >= 0) snprintf(c[1], UI_CELL, "%d", b + 1); ai_time(c[2], b < 0 ? 0 : S.by[i][b]); }
        else { c[0][0] = 0; if (n) ordinal(c[0], i && E.gone[k] ? E.gone[k] : A.all + 1 - n); if (i) { const int l = E.gone[k] ? E.gone[k] : laps; ai_time(c[1], (E.gone[k] ? E.when[k] : ai_home(k, laps)) / 60.0f); ai_time(c[2], A.r[k].best[l - 1 < AI_LAPS ? l - 1 : AI_LAPS - 1]); } }
    }
    return 1;
}
/* the original's words before a career event (RulesPopup.lua) */
static const char* rules_type(void) {
    const ev_choice* e = &g_choice.ev; if (!e->series) return e->career ? "Freeride" : NULL;
    switch (e->format) { case SERIES_MOTO: return "Moto"; case SERIES_HEAT: return e->round == ROUND_LAST ? "HeatMainEvent" : e->round == ROUND_LCQ ? "LCQ" : "Heat"; case SERIES_ELIMINATOR: return "Eliminator"; case SERIES_OVERTAKE: return "Overtake"; case SERIES_OUTRUN: return "Outrun"; case SERIES_FACEOFF: return "Faceoff"; case SERIES_SECTION: return "SectionRace"; case SERIES_RIVAL: return "Rival"; case SERIES_FREESTYLE: return "Freestyle"; } return NULL;
}
