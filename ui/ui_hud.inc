/* ---- the race HUD: the event type's own layer (database MXUI, package Hud<type>SinglePlayer), driven as its MXUI*Components are ---- */
static layer* g_race;
static struct {
    node *compass, *strip, *letter[4], *gate[16], *gate_label;
    node *rank, *laps, *timer, *best, *wrong, *offtrack, *penalty, *final_lap, *arrows, *arrow[4], *count, *clock;
    float off_since, penalty_shown, go;
    int was_off;
    /* the formats' own */
    node *gone, *left, *over, *outrun, *gate_no, *section, *section_best, *leaders, *leader[5], *judges, *bar[4][10], *panel, *score[5], *stunts, *slot[3];
    unsigned gone_seen, final_seen, stunt_seen, stunt_restarts, over_state;
    float gone_for, over_clock, stunt_for;
    int warned;
    /* Free Ride and its challenges */
    layer* more; node *counter, *height, *icon[32]; unsigned finds_seen; float counter_for; int counter_state, synced;
    /* the mini games */ node *place, *top[3], *it, *held, *win, *trail, *trail_bar, *round, *outside, *outside_clock; unsigned win_seen, cut_seen; float win_for, cut_for;
} g_h;

static void say_in(node* n, const char* s);
static void formats_load(node* r); static void party_load(node* r); static void party_draw(const ui_hud* h, float dt);
/* The compass (MXUICompassComponent): its strip is a 180x32 DXT5 tile the texture reader refuses for its odd width (header 120
 * bytes, then the levels), repeated eight times across 2560 px; letters and gate marks sit 2560 / 360 px a degree. */
static void compass_load(node* r) {
    static GLuint tile;
    node* c = named(r, "SinglePlayerCompassComponent");
    node* mask = c ? named(c, "MaskContainer") : NULL;
    if (!mask) return;
    if (!tile) {
        const fmt_asset* a = find("CompassTile", "texture");
        if (a) tile = texture(a).tex;
    }
    g_h.compass = c;
    g_h.strip = named(mask, "CompassImage");
    if (g_h.strip && tile) { g_h.strip->mat.tex = tile; g_h.strip->mat.u0 = g_h.strip->mat.v0 = 0; g_h.strip->mat.u1 = g_h.strip->mat.v1 = 1; g_h.strip->tile = 320; }
    static const char* const LETTERS[4] = {"North", "East", "South", "West"};
    for (int i = 0; i < mask->nkids; i++) mask->kids[i]->visible = mask->kids[i] == g_h.strip;
    for (int i = 0; i < 4; i++)
        if ((g_h.letter[i] = named(mask, LETTERS[i])) != NULL) g_h.letter[i]->visible = 1;
    for (int i = 0; i < 16; i++) {
        char name[24];
        snprintf(name, sizeof name, "WaypointGate%d", i + 1);
        g_h.gate[i] = named(mask, name);
    }
    g_h.gate_label = named(mask, "Distance Label");
    static const char* const CHALLENGES[10] = {"BigAir", "HillClimb", "Jumper", "Pathfinder", "StepUp", "Stoppie", "Trailblazer", "HitDiscovery", "TargetPractice", "Wheelie"};
    for (int i = 0; i < 10; i++) g_h.icon[i] = named(mask, CHALLENGES[i]);
    for (int i = 0; i < 16; i++) { char name[24]; snprintf(name, sizeof name, "TargetPractice%d", i + 1); g_h.icon[10 + i] = named(mask, name); }
    g_h.icon[26] = named(mask, "FinishLine"); g_h.icon[27] = named(mask, "TagBall"); for (int i = 0; i < 4; i++) { char name[24]; snprintf(name, sizeof name, "Player%d", i + 1); g_h.icon[28 + i] = named(mask, name); }
    set_shown(r, "SinglePlayerCompassComponent", 1);
}
static void compass_draw(const ui_hud* h) {
    if (!g_h.compass) return;
    g_h.compass->visible = h->compass;
    if (!h->compass) return;
    const float ppd = 2560.0f / 360, centre = 320;
    if (g_h.strip) g_h.strip->tile_from = 320 * fmodf((359 - h->heading) / 359 * 8, 1.0f);
    for (int i = 0; i < 4; i++)
        if (g_h.letter[i]) g_h.letter[i]->x = centre + remainderf(i * 90.0f - h->heading, 360) * ppd;
    for (int i = 0; i < 16; i++)
        if (g_h.gate[i]) g_h.gate[i]->visible = 0;
    if (g_h.gate_label) g_h.gate_label->visible = 0;
    for (int i = 0; i < 32; i++) if (g_h.icon[i]) g_h.icon[i]->visible = 0;
    for (int i = 0; i < h->marks; i++) {
        node* g = g_h.icon[h->mark[i].icon]; if (!g) continue;
        g->visible = 1; g->x = centre + h->mark[i].bearing * ppd; g->ac[3] = h->mark[i].alpha;
        if (h->mark[i].icon == 26 && g_h.gate_label) {
            char text[24]; if (h->gate_ft >= 5280) snprintf(text, sizeof text, "%.1f mi", h->gate_ft / 5280); else snprintf(text, sizeof text, "%d ft", (int)(h->gate_ft + 0.5f));
            say_in(g_h.gate_label, text); g_h.gate_label->visible = 1; g_h.gate_label->x = g->x;
        }
    }
    for (int k = 1; k >= 0; k--) {
        node* g = h->gate[k] >= 0 && h->gate[k] < 16 ? g_h.gate[h->gate[k]] : NULL;
        if (!g) continue;
        g->visible = 1;
        g->x = centre + h->bearing[k] * ppd;
        for (int i = 0; i < 4; i++) g->color[i][3] = k ? 0.35f : 1;
        if (!k && g_h.gate_label) {
            char text[24];
            if (h->gate_ft >= 5280) snprintf(text, sizeof text, "%.1f mi", h->gate_ft / 5280);
            else snprintf(text, sizeof text, "%d ft", (int)(h->gate_ft + 0.5f));
            say_in(g_h.gate_label, text);
            g_h.gate_label->visible = 1;
            g_h.gate_label->x = g->x;
        }
    }
}
void ui_hud_load(const char* activity) {
    static const struct { const char *activity, *package, *layer; } WHICH[] = {
        {"National", "HudNationalSinglePlayer.ENG", "SinglePlayerNational.lyr"},
        {"Supercross", "HudSupercrossSinglePlayer.ENG", "SinglePlayerSX_NAT.lyr"},
        {"Terracross", "HudTerracrossSinglePlayer.ENG", "SinglePlayerOmnicross.lyr"},
        {"Powercross", "HudPowercrossSinglePlayer.ENG", "SinglePlayerPowercross.lyr"},
        {"Freestyle", "HudFreestyleSinglePlayer.ENG", "SinglePlayerFMX.lyr"},
        {"WaypointRace", "HudWaypointRaceSinglePlayer.ENG", "SinglePlayerWaypoint.lyr"},
        {"FreeRide", "InGame.ENG", "SinglePlayerFreeride.lyr"},
        {"HillClimb", "InGame.ENG", "SinglePlayerHillClimb.lyr"},
        {"Trailblazer", "InGame.ENG", "SinglePlayerTrailBlazer.lyr"},
        {"TargetPractice", "InGame.ENG", "SinglePlayerTargetPractice.lyr"},
        {"SectionRace", "HudSectionRaceSinglePlayer.ENG", "SinglePlayerSectionRace.lyr"},
        {"Outrun", "HudOutrunSinglePlayer.ENG", "SinglePlayerOutRunner.lyr"},
        {"Tag", "InGame.ENG", "SinglePlayerTag.lyr"}, {"Snake", "InGame.ENG", "SinglePlayerSnake.lyr"}, {"Infection", "InGame.ENG", "SinglePlayerOutbreak.lyr"},
    };
    g_race = NULL;
    if (!g_in) return;
    for (unsigned i = 0; i < sizeof WHICH / sizeof *WHICH; i++) {
        if (strcmp(activity, WHICH[i].activity)) continue;
        g_extra_package = WHICH[i].package;
        g_race = layer_load(WHICH[i].layer);
        g_extra_package = NULL;
    }
    if (!g_race) return;
    node* r = g_race->root;
    /* what nothing here drives yet, or what shows only on its event */
    static const char* const hidden[] = {"SinglePlayerCameraLabel", "StuntFeedbackComponent", "FloodingComponent", "PlayerWinsComponent",
        "DisconnectedComponent", "PlayerEliminatedComponent", "RidersRemainingComponent", "OverTakeCountdownComponent", "OffTrackComponent",
        "OffTrack Penalty", "WrongWaycomponent", "OutrunnerSectionTimer", "Outrunner Gate Indicator", "ScoreCard", "Judges Panel", "FMXJudgesFeedback",
        "SectionLeadersContainer", "Best Section Container", "Timer Dashboard Container", "CountDownComponent", "MXUIBeginningCountdownComponent",
        "TimeBehindLeaderComponent", "TimeAhead Component", "Arrows", "Hit Discoverd Component", "SinglePlayerCompassComponent", "WaypointGateIndicator",
        "Speedometer Component"}; /* the original shows no speed readout, in races or free ride */
    for (unsigned i = 0; i < sizeof hidden / sizeof *hidden; i++) set_shown(r, hidden[i], 0);
    memset(&g_h, 0, sizeof g_h);
    if (!strcmp(activity, "WaypointRace") || !strcmp(activity, "FreeRide") || !strcmp(activity, "Trailblazer") || !strcmp(activity, "TargetPractice") || !strcmp(activity, "Tag") || !strcmp(activity, "Snake") || !strcmp(activity, "Infection")) compass_load(r);
    if (!strcmp(activity, "HillClimb")) { g_extra_package = "InGame.ENG"; g_h.more = layer_load("SinglePlayerHillClimbHeight.lyr"); g_extra_package = NULL; g_h.height = named(g_h.more->root, "HeightAchieved"); }
    set_shown(r, "SinglePlayerCompassComponent", 0);
    g_h.counter = named(r, !strcmp(activity, "TargetPractice") ? "Target Hit Component" : "Hit Discoverd Component"); if (g_h.counter) g_h.counter->visible = 0;
    g_h.rank = named(r, "SinglePlayerRankComponent");
    g_h.laps = named(r, "SinglePlayer LapCounterComponent");
    g_h.timer = named(r, "Timer Dashboard Component");
    g_h.best = named(r, "BestLapTime");
    g_h.wrong = named(r, "WrongWaycomponent");
    g_h.offtrack = named(r, "OffTrackComponent");
    g_h.penalty = named(r, "OffTrack Penalty");
    g_h.arrows = named(r, "Arrows");
    static const char* const ARROWS[4] = {"ArrowTop", "ArrowRight", "ArrowBottom", "ArrowLeft"};
    for (int i = 0; i < 4; i++) g_h.arrow[i] = g_h.arrows ? named(g_h.arrows, ARROWS[i]) : NULL;
    g_h.count = named(r, "CountDownComponent");
    g_h.clock = named(r, "EventTimerComponent");
    if (g_h.clock) g_h.timer = named(r, "SinglePlayerLapTimer"); /* "Timer Dashboard Component" is the clock's own there */
    formats_load(r); party_load(r);
    node* flags = named(r, "flag Container");
    for (int i = 0; flags && i < flags->nkids; i++) flags->kids[i]->visible = 0;
    g_h.final_lap = flags ? named(flags, "FinalLapContainer") : NULL;
    play(g_race, "HUDIntro", r);
}

/* the components of single formats, as OpenReflex's OriginalHud.RaceHud.cs has them from the original */
static void formats_load(node* r) {
    g_h.gone = named(r, "PlayerEliminatedComponent"); g_h.left = named(r, "RidersRemainingComponent"); g_h.over = named(r, "OverTakeCountdownComponent");
    g_h.outrun = named(r, "OutrunnerSectionTimer"); g_h.gate_no = named(r, "Outrunner Gate Indicator");
    g_h.section = named(r, "Timer Dashboard Container"); g_h.section_best = named(r, "Best Section Container"); g_h.leaders = named(r, "SectionLeadersContainer");
    g_h.judges = named(r, "FMXJudgesFeedback"); g_h.panel = named(r, "Judges Panel"); g_h.stunts = named(r, "StuntFeedbackComponent");
    static const char* const NTH[5] = {"First", "Second", "Third", "Fourth", "Fifth"};
    static const char* const JUDGE[5] = {"Overall Judge", "Difficulty Judge", "Execution Judge", "Flow Judge", "Variety Judge"};
    char name[32];
    for (int i = 0; i < 5; i++) {
        snprintf(name, sizeof name, "%sSectionContainer", NTH[i]);
        g_h.leader[i] = g_h.leaders ? named(g_h.leaders, name) : NULL;
        node* n = g_h.panel ? named(g_h.panel, JUDGE[i]) : NULL;
        g_h.score[i] = n ? named(n, "Score") : NULL;
    }
    for (int j = 0; g_h.judges && j < 4; j++) {
        snprintf(name, sizeof name, "Judge%d", j + 1);
        node* judge = named(g_h.judges, name);
        for (int k = 0; judge && k < 10; k++) { snprintf(name, sizeof name, "Bar%02d", k + 1); g_h.bar[j][k] = named(judge, name); }
        snprintf(name, sizeof name, "%d", j + 1);
        node* t = judge ? named(judge, "JudgeNumber") : NULL; if (t) say_in(t, name);
        t = judge ? named(judge, "JudgeNumberShadow") : NULL; if (t) say_in(t, name);
    }
    for (int i = 0; g_h.stunts && i < 3; i++) { snprintf(name, sizeof name, "StuntSlot%d", i + 1); if ((g_h.slot[i] = named(g_h.stunts, name)) != NULL) say_in(g_h.slot[i], ""); }
}
static void key_text(const char* key, char* out, size_t n) { /* a string's text, as say_in takes it */
    uint16_t t[96]; const int len = localised(key, t, 96); size_t i = 0;
    for (; i < (size_t)len && i + 1 < n; i++) out[i] = (char)t[i];
    out[i] = 0;
}
static int playing(const layer* l, const char* name) { for (int i = 0; i < l->nplaying; i++) if (!strcmp(l->playing[i].a->name, name)) return 1; return 0; }
static void time_text(float t, char* out, size_t n);
static void formats_draw(const ui_hud* h, float dt) {
    char text[200], word[96], word2[96];
    /* Eliminator: "<leader> / ELIMINATED / <who>!" for 3 s, and how many are left */
    if (h->gone_events != g_h.gone_seen) {
        g_h.gone_seen = h->gone_events; g_h.gone_for = 3; key_text("STR_ELIMINATED", word, sizeof word);
        snprintf(text, sizeof text, "%s\n%s\n%s!", h->gone_text[0], word, h->gone_text[1]); say_in(g_h.gone, text);
    }
    if (g_h.gone) g_h.gone->visible = g_h.gone_for > 0;
    if (g_h.gone_for > 0) g_h.gone_for -= dt;
    if (g_h.left) { g_h.left->visible = h->mode == 5; if (h->mode == 5) { snprintf(text, sizeof text, "%d/%d", h->left, h->riders); say_in(named(g_h.left, "Riders Remaining"), text); } } /* beside it stands the label "RIDERS:" */
    /* Overtake: a second for each rider ahead, then GO for two more */
    if (h->mode == 6 && h->state == 2 && g_h.over_state != 2) g_h.over_clock = h->riders - 0.01f, g_h.over_state = 2;
    if (g_h.over) {
        const int on = g_h.over_state == 2 && g_h.over_clock > -2; g_h.over->visible = on;
        if (on) { if (g_h.over_clock >= 1) snprintf(text, sizeof text, "%d", (int)g_h.over_clock); else key_text("STR_GO", text, sizeof text); say_in(g_h.over, text); g_h.over_clock -= dt; }
    }
    /* Outrun: the time left to the next gate, and which that is */
    if (g_h.outrun) { g_h.outrun->visible = h->outrun; if (h->outrun) { time_text(h->outrun_time, text, sizeof text); say_in(g_h.outrun, text[0] ? text : "00:00.00"); } }
    if (g_h.gate_no) { g_h.gate_no->visible = h->mode == 8 && h->gate_events > 0; if (g_h.gate_no->visible) { key_text("STR_GATE", word, sizeof word); snprintf(text, sizeof text, "%s %d/%d", word, h->gate_number, h->gate_total); say_in(g_h.gate_no, text); } }
    /* Section Race */
    const int sections = h->sections > 0;
    if (g_h.section) { g_h.section->visible = sections; time_text(h->section_time, text, sizeof text); say_in(g_h.section, text[0] ? text : "00:00.00"); }
    if (g_h.section_best) { g_h.section_best->visible = sections; time_text(h->section_best, text, sizeof text); say_in(g_h.section_best, text); }
    if (g_h.leaders) {
        g_h.leaders->visible = sections; if (sections) key_text("STR_POUND_SIGN", word, sizeof word);
        for (int i = 0; sections && i < 5; i++) { text[0] = 0; if (h->leader[i][0]) snprintf(text, sizeof text, "%s%d %s", word, i + 1, h->leader[i]); say_in(g_h.leader[i], text); }
    }
    /* Freestyle: the judges' bars, and their card at the end */
    if (g_h.judges) { g_h.judges->visible = h->judged; for (int j = 0; j < 4; j++) for (int k = 0; k < 10; k++) if (g_h.bar[j][k]) g_h.bar[j][k]->visible = k < h->bars[j]; }
    if (g_h.panel) {
        g_h.panel->visible = h->judged && h->final_shown;
        if (h->final_events != g_h.final_seen) { g_h.final_seen = h->final_events; for (int i = 0; i < 5; i++) { snprintf(text, sizeof text, "%.2f", h->final[i]); say_in(g_h.score[i], text); } play(g_race, "In", g_h.panel); sfx_ui("ShowJudges"); }
    }
    if (h->ending && h->clock < h->clock_limit && g_h.clock && !playing(g_race, "WarningTime")) { /* its last five seconds: red, and beating */
        play(g_race, "WarningTime", g_h.clock);
        node* face = named(g_h.clock, "Timer Dashboard Component"); if (face) { const float red[4] = {0.8f, 0.2f, 0.2f, 1}; for (int i = 0; i < 4; i++) memcpy(face->color[i], red, sizeof red); }
    }
    /* the tricks' names: the last three, until 3 s after the last */
    if (g_h.stunts) {
        if (h->stunt_restarts != g_h.stunt_restarts || h->stunt_events < g_h.stunt_seen) g_h.stunt_restarts = h->stunt_restarts, g_h.stunt_seen = h->stunt_events, g_h.stunt_for = 0;
        int fresh = (int)(h->stunt_events - g_h.stunt_seen); if (fresh > h->stunts) fresh = h->stunts;
        g_h.stunt_seen = h->stunt_events;
        if (g_h.stunt_for <= 0) for (int i = 0; i < 3; i++) say_in(g_h.slot[i], "");
        for (int k = fresh - 1; k >= 0; k--) {
            const char *a = h->stunt[k][0], *b = h->stunt[k][1]; if (!a[0] && !b[0]) continue;
            for (int i = 2; i > 0; i--) if (g_h.slot[i] && g_h.slot[i - 1]) memcpy(g_h.slot[i]->text, g_h.slot[i - 1]->text, sizeof g_h.slot[i]->text), text_resize(g_h.slot[i]);
            word[0] = word2[0] = 0; if (a[0]) key_text(a, word, sizeof word); if (b[0]) key_text(b, word2, sizeof word2);
            snprintf(text, sizeof text, "%s%s%s", word, a[0] && b[0] ? " + " : "", word2); say_in(g_h.slot[0], text); play(g_race, "RotateStunts", g_h.stunts); g_h.stunt_for = 3;
        }
        g_h.stunts->visible = g_h.stunt_for > 0; if (g_h.stunt_for > 0) g_h.stunt_for -= dt;
    }
}

/* a component's text: its own, or its shadow and face */
static void say_in(node* n, const char* s) {
    if (!n) return;
    if (n->type == N_TEXT) {
        int i = 0;
        for (; s[i] && i < TEXT_MAX - 1; i++) n->text[i] = (unsigned char)s[i];
        n->text[i] = 0;
        text_resize(n);
    }
    for (int i = 0; i < n->nkids; i++)
        if (n->kids[i]->type == N_TEXT && !strstr(n->kids[i]->name, "Tag") && strncmp(n->kids[i]->name, "New ", 4)) say_in(n->kids[i], s);
}
static void time_text(float t, char* out, size_t n) {
    if (!(t > 0) || t >= 3.0e38f) { out[0] = 0; return; }
    const int c = (int)(t * 100 + 0.5f);
    snprintf(out, n, "%02d:%02d.%02d", c / 6000, c / 100 % 60, c % 100);
}

/* what was found or hit, three seconds of it (MXUIHitDiscoveredComponent); the height of a Hill Climb */
static void rides_draw(const ui_hud* h, float dt) {
    char text[48];
    if (g_h.height && h->climb) { int feet = (int)h->height; snprintf(text, sizeof text, "%d ft", feet > 0 ? feet : 0); say_in(g_h.height, text); }
    if (!g_h.counter) return;
    if (!g_h.synced || h->finds < g_h.finds_seen) g_h.synced = 1, g_h.finds_seen = h->finds;
    if (h->finds > g_h.finds_seen) { g_h.finds_seen = h->finds; snprintf(text, sizeof text, "%d/%d", h->found, h->total); say_in(g_h.counter, text); g_h.counter->visible = 1; g_h.counter_state = 1; g_h.counter_for = 0; play(g_race, "HitDiscoveryIn", g_h.counter); }
    if (g_h.counter_state) g_h.counter_for += dt;
    if (g_h.counter_state == 1 && g_h.counter_for >= 3) { g_h.counter_state = 2; play(g_race, "HitDiscoveryOut", g_h.counter); }
    else if (g_h.counter_state == 2 && g_h.counter_for >= 3.25f) g_h.counter_state = g_h.counter->visible = 0;
}
/* the mini games' own components (MXUIDetailedPlayerRank-, TagIt-, TagPosessionTimer-, PlayerWins-, SnakeTrailTimeout-, RoundCount-, OutOfBoundsComponent), filled from the referee's words */
static void party_load(node* r) {
    node* d = named(r, "DetailedPlayerRankComponent"); g_h.place = d ? named(d, "CurrentPlace") : NULL; static const char* const NTH[3] = {"FirstPlace", "SecondPlace", "ThirdPlace"}; for (int i = 0; i < 3; i++) g_h.top[i] = d ? named(d, NTH[i]) : NULL;
    g_h.it = named(r, "TagItComponent"); g_h.held = named(r, "TagPossessionTimer"); g_h.win = named(r, "PlayerWinsComponent"); g_h.trail = named(r, "SnakeTrailTimeout"); g_h.trail_bar = g_h.trail ? named(g_h.trail, "Notification") : NULL; g_h.round = named(r, "RoundCounterComponent"); g_h.outside = named(r, "OutOfBoundsComponent"); g_h.outside_clock = g_h.outside ? named(g_h.outside, "OutofBoundsTimer") : NULL;
    if (g_h.held) { set_shown(g_h.held, "TestImage", 0); set_shown(g_h.held, "Lap Time Tag", 0); } if (g_h.outside) g_h.outside->visible = 0;
}
static void party_draw(const ui_hud* h, float dt) {
    if (!h->party) return; char text[128], word[96];
    if (h->place > 0) { snprintf(text, sizeof text, "%d%s", h->place, h->place == 1 ? "ST" : h->place == 2 ? "ND" : h->place == 3 ? "RD" : "TH"); say_in(g_h.place, text); } for (int i = 0; i < 3; i++) say_in(g_h.top[i], h->top[i]);
    if (g_h.it) { g_h.it->visible = h->it != 0; if (h->it == 1) key_text("STR_GET_THE_BALL", text, sizeof text); else { key_text("STR_TAG_IS_IT", word, sizeof word); snprintf(text, sizeof text, "%s %s", h->it_name, word); } if (h->it) say_in(g_h.it, text); }
    if (g_h.held) { const float left = h->held; time_text(left, text, sizeof text); say_in(g_h.held, text[0] ? text : "00:00.00"); }
    if (g_h.round) { snprintf(text, sizeof text, "%d", h->round); say_in(g_h.round, text); }
    if (g_h.trail) { g_h.trail->visible = h->state == 2; if (g_h.trail_bar) g_h.trail_bar->w = 188 * (h->energy < 0 ? 0 : h->energy > 1 ? 1 : h->energy); }
    if (g_h.outside) { g_h.outside->visible = h->outside > 0; time_text(h->outside, text, sizeof text); say_in(g_h.outside_clock, text); }
    if (h->win_events != g_h.win_seen) {
        g_h.win_seen = h->win_events; g_h.win_for = 3; if (h->win_who < 0) text[0] = 0; else { word[0] = 0; if (h->win_match) key_text("STR_WINS_THE_MATCH", word, sizeof word); if (!word[0] || !strncmp(word, "STR_", 4)) key_text("STR_WINS", word, sizeof word); /* the shipped strings lack the first */ snprintf(text, sizeof text, "%s %s", h->win_name, word); }
        for (int i = 0; g_h.win && i < g_h.win->nkids; i++) if (g_h.win->kids[i]->type == N_TEXT) say_in(g_h.win->kids[i], text); if (!text[0]) g_h.win_for = 0;
    }
    if (g_h.win) g_h.win->visible = g_h.win_for > 0; if (g_h.win_for > 0) g_h.win_for -= dt;
    if (h->cut_events != g_h.cut_seen) { g_h.cut_seen = h->cut_events; g_h.cut_for = 3; key_text(h->party == 3 ? "STR_INFECTED" : "STR_ELIMINATED", word, sizeof word); snprintf(text, sizeof text, "%s %s", h->cut_name, word); say_in(g_h.gone, text); }
    if (g_h.gone) g_h.gone->visible = g_h.cut_for > 0; if (g_h.cut_for > 0) g_h.cut_for -= dt;
}
static void area_draw(int in, int needs);
void ui_hud_draw(const ui_hud* h, float dt) {
    if (!g_race || !h->valid) return;
    char text[32];
    if (h->place > 0) {
        const int p = h->state >= 2 ? h->place : 1;
        snprintf(text, sizeof text, "%d%s", p, p % 100 >= 11 && p % 100 <= 13 ? "TH" : p % 10 == 1 ? "ST" : p % 10 == 2 ? "ND" : p % 10 == 3 ? "RD" : "TH");
        say_in(g_h.rank, text);
    }
    const int racing_laps = h->num_laps > 0;
    if (g_h.laps) {
        g_h.laps->visible = racing_laps && h->mode != 5; /* the Eliminator has the riders left there */
        const int lap = h->laps_done + 1 < 1 ? 1 : h->laps_done + 1 > h->num_laps ? h->num_laps : h->laps_done + 1;
        snprintf(text, sizeof text, "%d/%d", lap, h->num_laps);
        say_in(g_h.laps, text);
    }
    time_text(h->hold_clock <= h->hold_until && h->last_lap > 0 ? h->last_lap : h->lap_time, text, sizeof text);
    say_in(g_h.timer, text[0] ? text : "00:00.00");
    time_text(h->best_lap, text, sizeof text);
    say_in(g_h.best, text);
    if (g_h.wrong) g_h.wrong->visible = h->wrong_way;
    /* off the track: the word while off, the penalty red for 3 s once back on */
    if (g_h.offtrack) g_h.offtrack->visible = !h->on_track && h->state == 2 && racing_laps;
    if (!h->on_track) g_h.was_off = 1;
    else if (g_h.was_off) { g_h.was_off = 0; g_h.penalty_shown = h->penalty > 0 ? 3 : 0; }
    if (g_h.penalty_shown > 0) g_h.penalty_shown -= dt;
    if (g_h.penalty) {
        g_h.penalty->visible = g_h.penalty_shown > 0;
        time_text(h->penalty, text, sizeof text);
        say_in(g_h.penalty, text);
    }
    compass_draw(h);
    if (g_h.final_lap) g_h.final_lap->visible = h->state == 2 && h->num_laps > 1 && h->laps_done == h->num_laps - 1;
    /* the activity's own countdown (the types without a start gate) */
    if (h->countdown >= 0) g_h.go = 1.5f;
    else if (g_h.go > 0) g_h.go -= dt;
    if (g_h.count) {
        g_h.count->visible = g_h.go > 0;
        if (h->countdown > 0) snprintf(text, sizeof text, "%d", h->countdown);
        else snprintf(text, sizeof text, "GO!");
        say_in(g_h.count, text);
    }
    if (g_h.clock) {
        g_h.clock->visible = h->has_clock;
        const float left = h->clock_counts_up ? h->clock : h->clock_limit - h->clock;
        time_text(left > 0 ? left : 0, text, sizeof text);
        say_in(g_h.clock, text[0] ? text : "00:00.00");
    }
    if (g_h.arrows) {
        g_h.arrows->visible = h->arrows != 0;
        for (int i = 0; i < 4; i++)
            if (g_h.arrow[i]) g_h.arrow[i]->visible = (h->arrows >> i) & 1;
    }
    formats_draw(h, dt); party_draw(h, dt);
    rides_draw(h, dt);
    tick(g_race, dt);
    overlay_begin();
    draw_layer(g_race);
    if (g_h.more && h->climb) draw_layer(g_h.more);
    flush();
    ui_overlay_done();
    area_draw(h->area, h->needs);
}

/* ---- the intro's name card: the event's title and, outside Free Ride, where it is (EventIntro.lua) ---- */
static layer* g_intro;
static int g_intro_up;
static void intro_load(const char* title, const char* place, int with_place) {
    g_intro = NULL; g_intro_up = 0; if (!title[0]) return;
    g_extra_package = "InGame.ENG";
    g_intro = layer_load("EventIntro.lyr");
    g_extra_package = NULL;
    node* name = named(g_intro->root, "EventText");
    node* where = named(g_intro->root, "LocationText");
    if (name) set_text(name, title);
    if (where) {
        where->visible = with_place && place[0];
        if (where->visible) set_text(where, place);
    }
    say("intro card: %s / %s%s", title, place, name ? "" : " (no title node)");
}
void ui_intro_hide(void) { g_intro_up = 0; }
void ui_intro_draw(float dt) {
    if (!g_intro) return;
    if (!g_intro_up) {
        g_intro_up = 1;
        play(g_intro, "ScenarioHeaderIn", g_intro->root);
    }
    tick(g_intro, dt);
    overlay_begin();
    draw_layer(g_intro);
    flush();
    ui_overlay_done();
}

