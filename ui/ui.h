/* The original game's front end, drawn from the player's own install: UIComponent layouts (uicmpnt), art, bitmap fonts,
 * strings and keyframe animations. Follows OpenReflex's FrontEndUi.cs (its reading of the engine's rules). */
#ifndef RXVIEW_UI_H
#define RXVIEW_UI_H

#include "events.h"

enum { UI_UP = 1, UI_DOWN = 2, UI_LEFT = 4, UI_RIGHT = 8, UI_ACCEPT = 16, UI_BACK = 32, UI_TOGGLE = 64, UI_MISC = 128, UI_START = 256 };
enum { UI_STAY = 0, UI_RACE = 1, UI_QUIT = 2 };

int ui_load(const char* game_dir, int width, int height);
/* pressed: UI_* buttons that went down since the last call. Returns UI_RACE when an event was chosen. */
int ui_frame(unsigned pressed, float dt);
/* the original's "InGame Loading Page", one picture */
void ui_loading(void);
/* leaves the GL state as the race drawing expects it */
void ui_done(void);
/* the event chosen when ui_frame returned UI_RACE */
const ev_choice* ui_choice(void);
/* reads "Activity/LEVEL[/track]" from a file, for testing; 0 when there is none */
int ui_event_from_file(const char* game_dir, const char* path_name, ev_choice* out);
/* before ui_load: skip the title page */
void ui_start_at_menu(void); void ui_start_at_replays(void);
const char* ui_replay(void); /* UI_RACE: this saved race is to be played (NULL: an event was chosen) */
void ui_start_at_career(int series, int place); /* back from a career race: Race And Ride, after what the finished series (0: none) has won */
/* the pause menu over the race picture already drawn */
enum { PAUSE_STAY = 0, PAUSE_RESUME, PAUSE_RESTART, PAUSE_QUIT, PAUSE_SAVE };
void ui_replay_offer(int state); /* the results' menu: 1 Save Replay, 2 it is saved, 3 it could not be */
void ui_pause_open(void);
int ui_pause_frame(unsigned pressed, float dt);
/* the race HUD of an event type, after ui_load; drawn over the race picture */
#include "ui_hud.h"
void ui_hud_load(const char* activity);
/* the name card over an event's intro (InGame's EventIntro layer), after ui_hud_load */
void ui_intro_load(const ev_choice* e);
void ui_intro_draw(float dt); /* dt 0 and after a pause it stays as it is; ui_intro_hide between intros */
void ui_intro_hide(void);
void ui_hud_draw(const ui_hud* h, float dt);
/* the results table and then the CONTINUE / RESTART menu, over the race picture: returns PAUSE_STAY, _QUIT or _RESTART */
void ui_results_open(const ui_results* r);
void ui_results_then(const ui_results* r); /* a second table after the first */
void ui_no_restart(void);
void ui_challenge_open(const ui_challenge* c, int after); int ui_challenge_frame(unsigned pressed, float dt); /* before: PAUSE_RESUME when read; after: _RESTART or _QUIT */
int ui_rules_open(const char* type, int* seen); int ui_rules_frame(unsigned pressed, float dt); /* 1: read */
void ui_results_update(const ui_results* r); /* another rider came in */
void ui_online(void); /* a multiplayer race: nobody can restart it */
void ui_say(const char* text, float height, float x, float y, uint32_t abgr); /* the same, any words, 1280 x 720 */
void ui_waiting(const char* key); /* a line over the race picture */
int ui_results_frame(unsigned pressed, float dt);
/* over the practice lot: "Begin Event" once the event has loaded */
/* the event as the lot's boards show it (poster, place, type, difficulty, duration): a new texture, 0 when it cannot be made */
#endif
