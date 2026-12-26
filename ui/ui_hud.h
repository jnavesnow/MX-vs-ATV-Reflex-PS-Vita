/* what the race HUD shows, copied from the core by its owner thread (rx_session_race / _hud / _race_hud / _reflex_hud) */
#ifndef RXVIEW_UI_HUD_H
#define RXVIEW_UI_HUD_H
typedef struct ui_hud {
    int valid, state, laps_done, num_laps, place, riders, countdown;
    float lap_time, last_lap, best_lap, race_time, hold_clock, hold_until;
    float speed, penalty; /* speed in ft/s */
    int on_track, wrong_way;
    float clock, clock_limit;
    int clock_counts_up, has_clock;
    unsigned arrows; /* bit 0 top, 1 right, 2 bottom, 3 left */
    /* the compass (waypoint races): the camera's heading, and the next two gates' bearings and the next one's distance */
    int compass, gate[2];           /* gate[i] < 0: none */
    float heading, bearing[2], gate_ft;
    /* the formats' own parts. mode: 5 Eliminator, 6 Overtake, 8 Outrun */
    int mode, left; unsigned gone_events; char gone_text[2][48];    /* who leads, who is out */
    int outrun, gate_events, gate_number, gate_total; float outrun_time;
    int sections, section; float section_time, section_best, mine[8]; char leader[5][32];
    int judged, bars[4]; unsigned final_events, final_shown; float final[5]; int ending;
    unsigned stunt_events, stunt_restarts; int stunts; char stunt[3][2][48]; /* the newest first: trick, stunt */
    /* Free Ride in Career and its challenges. area: 1 where one starts; needs: a vehicle class it wants, -1; found: Hit Discovery's or the targets', shown when `finds` rises */
    int area, needs, found, total; unsigned finds; int climb; float height;
    int marks; struct { int8_t icon; float bearing, alpha; } mark[20]; /* the compass's: 0 .. 9 the challenges, 10 .. 25 targets, 26 the finish (its distance: gate_ft), 27 the ball, 28 .. 31 the riders of a mini game */
    /* the mini games. party: 1 Tag, 2 Snake, 3 Infection; top: the first three; it: 1 nobody has the ball, 2 it_name; held: our seconds with it; win_who: 1 we, 0 win_name, -1 nobody; outside: seconds left to come back */
    int party, round, it, win_who, win_match; unsigned win_events, cut_events; char top[3][48], it_name[32], win_name[32], cut_name[32]; float held, energy, outside;
} ui_hud;
typedef struct { int kind, medal, has_record, prize, bonus; float criteria[3], record; } ui_challenge; /* kind: 1 Hill Climb, 6 Trailblazer, 8 Target Practice; medal 0 none .. 3 gold; criteria from bronze */
/* the results page's table (rx_session_results_page), once the game has filled it */
#define UI_CELL 48
#define UI_RESULT_ROWS 32 /* a full field; the page shows 8 at a time and scrolls */
typedef struct ui_results {
    int ready, rows, columns;
    char title[3][48];
    struct { int index, local; char name[48], cell[3][UI_CELL]; } row[UI_RESULT_ROWS];
} ui_results;
#endif
