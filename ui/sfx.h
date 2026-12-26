/* The game's sounds by their names, from the install: the UI sounds (UIRegistry.xml -> UI_02 events), the menu themes and the
 * in-race jukebox (MusicAudioMap). */
#ifndef RXVIEW_SFX_H
#define RXVIEW_SFX_H

struct fmt_install;

void sfx_load(struct fmt_install* in, const char* game_dir);
/* App.PlayUISound( "Accept", "Back", "UpDownDirectional", "LeftRightDirectional", "DirectionalFail", ... ) */
void sfx_ui(const char* name);
/* one of the three menu themes, looping; off fades it out */
void sfx_menu_music(int on);
/* a jukebox track in the race; returns "Artist - Song" (NULL when there is none) */
const char* sfx_race_music(int on);
/* the music at half while the game is paused */
void sfx_duck(int ducked);
#endif
