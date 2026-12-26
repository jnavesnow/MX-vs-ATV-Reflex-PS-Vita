/* The mixer: 44.1 kHz stereo, ADPCM samples decoded as they play, two songs read from the card a little ahead. */
#pragma once
#include "snd_pack.h"
#define MIX_RATE 44100
#define MIX_BLOCK 512 /* frames, 11.6 ms */
#define MIX_VOICES 64
int snd_start(void);                                   /* the output and its threads; 0 when there is none. Without it, snd_render gives the sound (tools/snd_test.c) */
void snd_pump(void);                                   /* reads the songs' next pieces (a thread of its own does it on the Vita) */
void snd_render(int16_t* out);                         /* MIX_BLOCK stereo frames */
/* left, right: 1 as recorded; pitch: 1 as recorded; loop; game: held while the game is paused. A handle, 0 when no voice is free */
typedef struct { float low, high, bend; } snd_filter; /* cutoffs in Hz, distortion 0 to 1; 0 none */
int snd_play(const snd_sample* s, const uint8_t* data, float left, float right, float pitch, int loop, int game, snd_filter f);
void snd_set(int voice, float left, float right, float pitch, snd_filter f);
int snd_playing(int voice);
void snd_stop(int voice, float fade);                  /* seconds */
void snd_hold(int held);
void mus_play(const char* path, float volume, float fade_in, int loop); /* what played goes on only as long as its fade */
void mus_volume(float v);                               /* over all songs, at once */
void mus_stop(float fade);
void mus_duck(float to, float seconds);
int mus_playing(void);                                 /* a song is on and has not come to its end */
extern volatile uint32_t snd_us, snd_blocks, snd_worst, snd_most, snd_over; /* mixing time in all, blocks, the longest one, the most voices at once, samples that were louder than there is room for */
