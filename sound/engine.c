/* The local rider's engine: the original's emitter (its states choose the event, the event the sample), after OpenReflex's OriginalEngineAudio.cs. */
#include "events.h"
#include "sound.h"
#include "race.h"
#include <math.h>
#include <string.h>
enum { OFF, DRIVE, REV, IDLE, START_LINE, ACCEL_LIGHT, ACCEL_PWR, ACCEL_HALF, CHOKE, DECEL_HIGH, DECEL_LOW, DOWNSHIFT, FLOODING, SUSTAIN_HALF,
       PANIC_START, PANIC_LOOP, SHIFT, SUSTAIN_POWER, SUSTAIN_HIGH, SUSTAIN_MED, SUSTAIN_LOW, WRECK, ENTER_AIR, LANDING, REVERSE_START, REVERSE_LOOP, STATES };
/* the emitter's tunables: the shipped values */
static const float FULL_THROTTLE_S = 0.1f, ACCEL_MPH = 20, LANDING_MPH = 20, HALF_THROTTLE = 0.5f, AI_ENGAGED = 0.1f, AIRBORNE_S = 0.03f, PANIC_S = 0,
                   WHOOPS_S = 0.03f, WHOOPS_MAX_S = 0.03f, BAND[4] = {0, 0.45f, 0.78f, 0.90f};
static const int HALF_STATES = 1, SHIFT_AUTO = 0, SHIFT_MANUAL = 1, ACCEL_STATES = 0, AUTO_DECEL_AIR = 0, START_MAX_REVS = 2, START_MAX_SEQ = 2;
static const float START_MIN_S = 2, START_MAX_S = 10;

typedef struct {
    int w48, wb8, gear, gear_up, gear_down, clutch, airborne, landed, underwater, drowned, wrecked;
    float speed, rpm, max_rpm, throttle, control2, load;
} snap;

#define CAR_SIZE 6 /* this engine_size and up: a UTV, truck or buggy */
static ev_ref g_state[SND_STATES]; static ev g_engine; static float g_at[3];
static struct {
    uint32_t vehicle; int has; rx_vehicle_audio_rider rider; snap s, prev, entry; float air_time, whoops, full_timer, start_timer; int state, prev_state, latch, start_line, rev_count, seq_revs;
    int load; /* 0 none, 6 playing, 7 finished */ uint32_t core_serial, cue_serial; int core_start_line, finish_reported;
} e;
#define rnd ev_rand
static void play(void) { if (!g_state[e.state].e) return; ev_play(&g_engine, g_state[e.state], g_at); ev_param(&g_engine, "aifx", 0); ev_param(&g_engine, "load", e.s.load); e.load = 6; }
static int finished(void) { return e.load == 7; }

/* ---- the state machine ---- */
static void set_state(int next);
static int kind(void) { return e.rider.vehicle_kind; }
static int ai(void) { return (e.rider.flags & RX_VA_HAS_PLAYER) && (kind() == 0 || kind() == 1) && e.rider.pad < 0; }
static int engaged(float x) { return x > (ai() ? AI_ENGAGED : 0); }
static int wheels_up(void) { return kind() != 0 ? e.s.w48 && e.s.wb8 : e.s.w48; }
static int air_long(void) { return wheels_up() && AIRBORNE_S <= e.air_time; }
static int ai_air_long(void) { return ai() && air_long(); }
static int shift_cfg(void) { return (e.rider.flags & RX_VA_MANUAL_GEARBOX) ? SHIFT_MANUAL : SHIFT_AUTO; }
static int gear_changed(void) { return e.s.gear_up || e.s.gear_down; }
static int has_state(int s) { return g_state[s].e != 0; }

/* the state's event for the engine size: stop the old one, start the new */
static void enter(void) { ev_cut(&g_engine); e.load = 0; if (g_state[e.state].e) play(); }
static void set_state(int next) {
    if (next == e.state) return;
    if (e.state == SUSTAIN_HALF) e.whoops = 0;
    if (e.state != DOWNSHIFT && e.state != SHIFT) {
        e.prev_state = e.state;
        if (e.has) e.entry = e.s;
    }
    e.state = next;
    if (next == OFF || next == FLOODING) return; /* no enter: the old event plays on */
    if (next == START_LINE) {
        if (!e.core_start_line) e.start_timer = rnd() * (START_MAX_S - START_MIN_S) + START_MIN_S;
    } else if (next == REV) {
        e.rev_count++;
        e.finish_reported = 0;
        if (!e.core_start_line) e.seq_revs = START_MAX_SEQ == 1 ? 1 : 1 + (int)(rnd() * START_MAX_SEQ);
    }
    enter();
}
static int band(void) {
    const float part = e.s.max_rpm > 0 ? e.s.rpm / e.s.max_rpm : 0;
    static const int state[4] = {SUSTAIN_POWER, SUSTAIN_HIGH, SUSTAIN_MED, SUSTAIN_LOW};
    for (int i = 3; i >= 0; i--)
        if (BAND[i] < part) return state[i];
    return SUSTAIN_LOW;
}
static void sustain_select(void) {
    const snap* s = &e.s;
    if (HALF_STATES && !ai() && s->throttle < HALF_THROTTLE && engaged(s->throttle)) { set_state(SUSTAIN_HALF); return; }
    const int from_air = kind() != 0 ? !s->w48 && !s->wb8 && (e.entry.w48 || e.entry.wb8) : !s->w48 && e.entry.w48;
    if (from_air && WHOOPS_S > 0 && s->landed && e.air_time < WHOOPS_S && engaged(s->throttle)) {
        e.whoops = WHOOPS_MAX_S;
        set_state(SUSTAIN_HALF);
        return;
    }
    int b = band();
    if (b == SUSTAIN_POWER && (s->throttle < HALF_THROTTLE || FULL_THROTTLE_S <= 0 || e.full_timer < FULL_THROTTLE_S)) b = SUSTAIN_HIGH;
    if (!s->clutch && e.entry.clutch) b = SUSTAIN_HIGH;
    if (s->landed && LANDING_MPH > 0 && s->speed * 0.68182f >= LANDING_MPH && engaged(s->throttle) && !ai_air_long()) b = LANDING;
    set_state(b);
}
static void shift_or_sustain(void) {
    if (shift_cfg()) set_state(SHIFT);
    else sustain_select();
}
static void accel_select(void) {
    const snap* s = &e.s;
    if (!ACCEL_STATES) {
        if (HALF_STATES && !ai() && s->throttle < HALF_THROTTLE && engaged(s->throttle)) { set_state(ACCEL_HALF); return; }
        sustain_select();
        return;
    }
    if (!ai() && s->throttle < HALF_THROTTLE && engaged(s->throttle)) { set_state(ACCEL_HALF); return; }
    set_state(s->speed * 0.68182f >= ACCEL_MPH ? ACCEL_PWR : ACCEL_LIGHT);
}
static void air_tail(int decel) {
    if (AUTO_DECEL_AIR && air_long()) { e.latch = 1; set_state(decel); return; }
    set_state(e.s.clutch ? PANIC_START : ENTER_AIR);
}
static void wreck_select(void) { set_state(WRECK); }

static void tick_state(float dt) {
    const snap* s = &e.s;
    switch (e.state) {
    case REV:
        if (!e.start_line) { set_state(IDLE); return; }
        if (e.core_start_line) {
            if (finished() && !e.finish_reported) e.finish_reported = 2; /* told to the core by the caller */
            return;
        }
        if (finished()) {
            if (--e.seq_revs < 1) { set_state(e.start_line ? START_LINE : IDLE); return; }
            play();
        }
        return;
    case START_LINE:
        if (!e.start_line) { set_state(IDLE); return; }
        if (e.rev_count < START_MAX_REVS && !e.core_start_line && (e.start_timer -= dt) <= 0) set_state(REV);
        return;
    case CHOKE:
    case WRECK:
        if (finished()) set_state(OFF);
        return;
    case IDLE:
        if (s->wrecked) wreck_select();
        else if (!engaged(s->throttle) || ai_air_long()) {
            if (engaged(s->control2)) {
                if (air_long() || s->clutch) { if (!(AUTO_DECEL_AIR && !s->clutch && e.latch)) set_state(PANIC_START); }
                else if (!has_state(REVERSE_START)) set_state(IDLE);
                else set_state(REVERSE_START);
            }
        } else if (!air_long() && !s->clutch) accel_select();
        else if (!(AUTO_DECEL_AIR && !s->clutch && e.latch)) set_state(PANIC_START);
        if (e.state == IDLE && finished()) play();
        return;
    }
    if (e.state == OFF || e.state == DRIVE || e.state == FLOODING) return;
    if (s->wrecked) { wreck_select(); return; }
    const int gas = engaged(s->throttle) && !ai_air_long();
    switch (e.state) {
    case ACCEL_LIGHT:
    case ACCEL_PWR: {
        const int decel = e.state == ACCEL_PWR ? DECEL_HIGH : DECEL_LOW;
        if (!gas) set_state(decel);
        else if (air_long() || s->clutch) air_tail(decel);
        else if (!ai() && s->throttle < HALF_THROTTLE) shift_or_sustain();
        else if (gear_changed() && (e.state == ACCEL_PWR || shift_cfg())) shift_or_sustain();
        else if (finished()) sustain_select();
        break;
    }
    case ACCEL_HALF:
        if (!gas) set_state(DECEL_LOW);
        else if (air_long() || s->clutch) air_tail(DECEL_LOW);
        else if (!ai() && s->throttle < HALF_THROTTLE) {
            if (gear_changed() && shift_cfg()) shift_or_sustain();
            else if (finished()) sustain_select();
        } else accel_select();
        break;
    case DECEL_HIGH:
    case DECEL_LOW: {
        const int own = e.state;
        if (gas) {
            if (!air_long() && !s->clutch) {
                if (!ai() && s->throttle < HALF_THROTTLE) sustain_select();
                else accel_select();
            } else if (wheels_up() && AIRBORNE_S <= e.air_time && PANIC_S > 0 && PANIC_S <= e.air_time) set_state(PANIC_START);
            else if (!AUTO_DECEL_AIR || s->clutch || !e.latch) set_state(PANIC_START);
        }
        if (e.state == own && finished()) set_state(IDLE);
        break;
    }
    case DOWNSHIFT:
        if (gas) { if (finished()) sustain_select(); }
        else set_state(DECEL_LOW);
        break;
    case SUSTAIN_HALF:
        if (!gas) { set_state(DECEL_LOW); break; }
        if (air_long() || s->clutch) { air_tail(DECEL_LOW); break; }
        if (!ai() && s->throttle < HALF_THROTTLE && e.whoops > 0) {
            if (gear_changed() && shift_cfg()) { shift_or_sustain(); break; }
            if (!finished()) break;
            if (!gear_changed()) { play(); break; }
        }
        sustain_select();
        break;
    case PANIC_START:
    case ENTER_AIR:
        if (!gas) set_state(DECEL_LOW);
        else if (!air_long() && !s->clutch) sustain_select();
        else if (finished()) set_state(PANIC_LOOP);
        break;
    case PANIC_LOOP:
        if (!gas) set_state(DECEL_HIGH);
        else if (!air_long() && !s->clutch) sustain_select();
        else if (finished()) play();
        break;
    case SHIFT: {
        if (!gas) { set_state(DECEL_LOW); break; }
        if (!finished()) break;
        int half = 0;
        if (e.prev_state == ACCEL_LIGHT || e.prev_state == ACCEL_PWR) half = !ai();
        else if (e.prev_state >= SUSTAIN_POWER && e.prev_state <= SUSTAIN_LOW) {
            if (s->gear < e.entry.gear) set_state(DOWNSHIFT);
            half = !ai();
        }
        if (half && s->throttle < HALF_THROTTLE && engaged(s->throttle)) accel_select();
        else sustain_select();
        break;
    }
    case SUSTAIN_POWER:
    case SUSTAIN_HIGH:
    case SUSTAIN_MED:
    case SUSTAIN_LOW: {
        const int decel = e.state <= SUSTAIN_HIGH ? DECEL_HIGH : DECEL_LOW;
        if (!gas) set_state(decel);
        else if (air_long() || s->clutch) air_tail(decel);
        else if (HALF_STATES && !ai() && s->throttle < HALF_THROTTLE) shift_or_sustain();
        else if (gear_changed() && shift_cfg()) shift_or_sustain();
        else if (finished()) {
            play();
            const int b = band();
            if (e.state != b) set_state(b);
        }
        break;
    }
    case LANDING:
        if (!gas) set_state(DECEL_HIGH);
        else if (air_long() || s->clutch) air_tail(DECEL_HIGH);
        else if (gear_changed() && shift_cfg()) shift_or_sustain();
        else if (finished()) sustain_select();
        break;
    case REVERSE_START:
    case REVERSE_LOOP:
        if (!engaged(s->control2)) set_state(DECEL_LOW);
        else if (!air_long() && !s->clutch) {
            if (finished()) { if (e.state == REVERSE_START) set_state(REVERSE_LOOP); else play(); }
        } else air_tail(DECEL_LOW);
        break;
    }
}

static void update(float dt) {
    const snap* s = &e.s;
    if (e.load == 6 && !g_engine.playing) e.load = 7;
    if (e.state == OFF && !s->wrecked) set_state(IDLE);
    if (!engaged(s->throttle) || ai_air_long()) e.full_timer = 0;
    else if (s->throttle < HALF_THROTTLE || FULL_THROTTLE_S <= 0 || e.full_timer < FULL_THROTTLE_S) e.full_timer += dt;
    if (e.whoops > 0) e.whoops -= dt;
    if (wheels_up()) e.air_time += dt;
    else e.air_time = 0;
    if (e.latch) {
        int keep = 0;
        if (air_long() && !s->clutch) keep = !engaged(s->throttle) || (ai() && (kind() == 0 || s->wb8)) ? engaged(s->control2) : 1;
        if (!keep) e.latch = 0;
    }
    if (s->underwater && e.state != OFF) {
        if (s->drowned && e.state != CHOKE && e.state != WRECK) set_state(CHOKE);
        else if (s->wrecked && e.state != WRECK) wreck_select();
    }
    tick_state(dt);
}


void engine_open(const snd_common* c, int size) { memset(g_state, 0, sizeof g_state); if (size >= 0 && size < SND_SIZES) for (int i = 0; i < SND_STATES; i++) if (i != OFF && i != FLOODING) g_state[i] = ev_find(c->state[size][i]); }
void engine_forget(void) { memset(&e, 0, sizeof e); }
int engine_state(void) { return e.state; }
void engine_frame(struct rx_session* session, const rx_vehicle_audio_state* st, const rx_vehicle_audio_rider* r, float dt) {
    memcpy(g_at, r->position, 12); ev_move(&g_engine, g_at);
    if (r->engine_size >= CAR_SIZE) { /* one event of looping layers over the revs and the load */
        const ev_ref d = g_state[DRIVE]; if (!d.e) return; if (r->drowned) { ev_stop(&g_engine); return; } if (!g_engine.playing) ev_play(&g_engine, d, g_at);
        ev_param(&g_engine, "rpm", r->max_rpm > 0 ? r->rpm * ev_param_max(d, "rpm") / r->max_rpm : 0); ev_param(&g_engine, "load", r->load); return; }
    const int fresh = !e.has || e.vehicle != r->vehicle;
    /* the manager's snapshot and the words it derives from two of them */
    e.prev = e.s;
    e.rider = *r;
    e.s.w48 = r->wheel_air[0] != 0;
    e.s.wb8 = r->wheel_air[1] != 0;
    e.s.speed = r->speed;
    e.s.rpm = r->rpm;
    e.s.max_rpm = r->max_rpm;
    e.s.throttle = r->throttle;
    e.s.control2 = r->control2;
    e.s.load = r->load;
    e.s.gear = r->gear;
    e.s.clutch = r->clutch != 0;
    e.s.airborne = r->airborne != 0;
    e.s.underwater = r->underwater != 0;
    e.s.drowned = r->drowned != 0;
    e.s.wrecked = r->wrecked != 0;
    e.s.gear_up = !fresh && e.prev.gear < e.s.gear;
    e.s.gear_down = !fresh && e.s.gear < e.prev.gear;
    e.s.landed = !fresh && !e.s.airborne && e.prev.airborne;
    e.vehicle = r->vehicle;
    e.has = 1;
    /* the race intro's cues: the start line */
    if (st->cue_serial < e.cue_serial) e.cue_serial = 0;
    for (uint32_t n = e.cue_serial + 1; n <= st->cue_serial; n++)
        for (int i = 0; i < RX_VEHICLE_AUDIO_CUES; i++) {
            if (st->cues[i].serial != n) continue;
            if (st->cues[i].kind == RX_VA_CUE_START_LINE_ENABLE) {
                e.start_line = 1;
                e.rev_count = e.seq_revs = 0;
                if (!(r->flags & RX_VA_START_LINE)) set_state(START_LINE);
            } else if (st->cues[i].kind == RX_VA_CUE_START_LINE_DISABLE) e.start_line = 0;
            else if (st->cues[i].kind == RX_VA_CUE_PRE_EXITED) { e.start_line = 0; set_state(IDLE); }
        }
    e.cue_serial = st->cue_serial;
    if (fresh) { e.state = OFF; set_state(IDLE); }
    /* the core runs the start line (it draws the game's random numbers) */
    e.core_start_line = (r->flags & RX_VA_START_LINE) != 0;
    if (e.core_start_line && r->start_line_serial != e.core_serial) {
        e.core_serial = r->start_line_serial;
        if (r->start_line_state == START_LINE) {
            e.start_line = 1;
            if (e.state == START_LINE) enter();
            else set_state(START_LINE);
        } else if (r->start_line_state == REV) {
            if (e.state == REV) { e.finish_reported = 0; play(); }
            else set_state(REV);
        }
    }
    update(dt);
    if (e.finish_reported == 2) {
        e.finish_reported = 1;
        if (r->audio_slot >= 0) snd_core->finished(session, r->audio_slot);
    }
}

