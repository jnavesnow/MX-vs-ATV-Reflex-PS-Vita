/* the level's scenery and barriers; after ground_load */
#include "rx_api.h"
/* activity: the event's, for the objects it adds to the level */
int scenery_load(const char* level, const char* activity);
void scenery_reset(void);
/* the practice lot's four event boards (UI_COM_SBoard_01): the picture drawn on their faces (premultiplied alpha; 0 none) */
void scenery_board_picture(unsigned texture);
void scenery_gates(const float turn[16]);
/* the scripts' changes to the scenery (rx_session_scenario_models); only the event's own models can change */
struct rx_scenario_model;
void scenery_scripted(const struct rx_scenario_model* list, int n);
void scenery_actor(int which, const char* model, int entity);
/* shirt: a texture for the model's shirt, 0 = its own */
void scenery_crew(int which, const char* model, unsigned shirt);
/* returns the triangles drawn; leaves its own program current */
int scenery_draw(const rx_prop* live, int nlive, const float vp[16], const float eye[3]);
