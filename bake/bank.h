/* The game's FMOD data: FEV1 v0x3a event projects ("sound" assets) and FSB3/FSB4 wave banks ("soundbnk" assets), after
 * OpenReflex's ReflexFmod.cs. Every shipped wave is MPEG Layer III. */
#ifndef REFLEX_BANK_H
#define REFLEX_BANK_H

#include <stddef.h>
#include <stdint.h>

typedef struct { float x, y; uint32_t shape; } fev_point;
typedef struct { uint32_t flags, control, dsp_param, log; int dsp_owner; char dsp[40]; int npoints; fev_point* points; } fev_envelope; /* flags: 8 volume, 16 pitch */
typedef struct { int def, loop, oneshot; float start, length, volume, fade_in, fade_out; uint32_t autopitch; int autopitch_parameter; } fev_instance;
typedef struct { int control, ninstances, nenvelopes; fev_instance* instances; fev_envelope* envelopes; } fev_layer;
typedef struct { char name[48]; float initial, min, max; uint32_t flags; } fev_parameter;
typedef struct {
    char path[96]; /* "Group/Sub/Name" */
    float volume, pitch, pitch_random, volume_random;
    uint32_t max_playbacks, behaviour, mode, fade_in_ms, fade_out_ms; float min, max;
    int nlayers, nparameters;
    fev_layer* layers;
    fev_parameter* parameters;
} fev_event;
typedef struct { char wave[96], bank[64]; int index, weight; } fev_wave; /* index -1: nothing to play */
typedef struct { char name[64]; uint32_t play_mode, spawn_min, spawn_max, most; float volume, volume_random, pitch, pitch_random; int nwaves; fev_wave* waves; } fev_sounddef;
typedef struct {
    char name[64];
    int nevents, ndefs;
    fev_event* events;
    fev_sounddef* defs;
} fev;

/* asset: the bytes of a "sound" asset; NULL when it is not a FEV1 v0x3a project */
fev* fev_parse(const uint8_t* asset, size_t n);
const fev_event* fev_find(const fev* f, const char* path);

typedef struct { char name[32]; int samples, loop_start, loop_end, rate, channels; uint32_t mode; size_t offset, bytes; } fsb_sample;
typedef struct { int n; fsb_sample* samples; const uint8_t* data; } fsb;

/* asset must stay allocated while the bank is used; 0 on failure */
int fsb_parse(const uint8_t* asset, size_t n, fsb* out);
/* FMOD pads MPEG frames: copies the frames alone into out (at most n bytes); returns their length, and the stream's format */
size_t mpeg_clean(const uint8_t* raw, size_t n, uint8_t* out, int* rate, int* channels);
/* the length of the frame at p, 0 when there is none */
size_t mpeg_frame(const uint8_t* p, size_t n, int* rate, int* channels);
#endif
