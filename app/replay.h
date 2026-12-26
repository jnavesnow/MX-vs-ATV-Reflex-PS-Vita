/* a saved race (ux0:data/reflex/replays/N.rpl): this head as it is, then, packed by zlib: the choice file, its cells, what went into the game step by step, the rivals' falls */
/* For a tool that reads them: everything is little endian. The packed part is one zlib stream: choice_file (shared.h), its ncells x rx_profile_cell, `stream` bytes, `notes` x rp_note
 * (replay_state.inc). A step in the stream is one byte of RP_ flags, then what they name, in this order: DT the step's length in seconds (float; else as before), PAD rx_pad (else as before),
 * BUMP float[3] and int32, LEFT int32[2], CAMERA int32 (1 + the driving camera), CHECK float[3], the bike's place before the step. SKIP has nothing after it.
 * To play one: a core of the same build, rx_vita_seed(seed) after rx_session_create, the profile and event of the choice, 1/60 s steps until the event stands ready, then these (app/main.c, game()). */
#define REPLAY_MAGIC 0x32505252u
#define REPLAY_BUILD 10 /* the test it was made with: count it up whenever the core or its patches change */
typedef struct {
    uint32_t magic, build, bad; /* bad: it was played here and came out differently, so it is of another version of the game */
    uint32_t seed, steps, stream, notes, raw, packed;
    int32_t riders, camera, place, of, year, month, day, hour, minute;
    char title[64], place_name[64], activity[24], level[64], result[16];
} replay_head;
