/* between the parts of the race's sound */
#pragma once
#include "events.h"
#include "rx_api.h"
#include "rx_vehicle_audio.h"
#include "rx_sound.h"
void engine_open(const snd_common* c, int size);
void engine_frame(struct rx_session* s, const rx_vehicle_audio_state* st, const rx_vehicle_audio_rider* r, float dt);
int engine_state(void);

/* which core is asked: the event's, or the practice lot's */
typedef struct { __typeof__(rx_session_vehicle_audio)* vehicle_audio; __typeof__(rx_session_sound)* sound; __typeof__(rx_session_vehicle_audio_finished)* finished; int (*first_person)(struct rx_session*); } core_calls;
extern const core_calls* snd_core;
void engine_forget(void);
