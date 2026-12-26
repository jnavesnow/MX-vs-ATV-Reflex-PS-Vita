#!/usr/bin/env python3
"""Career's challenges with recorded rivals: the core rides the player alone, in the format's own activity mode, and knows how many others there are. After lot.py.
rx_vita_mode: ActivityMode (5 Eliminator, 6 Overtake, 8 Outrun; 0 the ordinary); rx_vita_others: rivals who are not in the core; rx_vita_rival: this AIRider rides (SeriesEventAIRiders)."""
import pathlib, sys
gen = pathlib.Path(sys.argv[1])
def edit(name, old, new, count=1):
    p = gen / name; s = p.read_text(encoding="utf-8", errors="surrogateescape")
    if s.count(old) != count: sys.exit(f"challenge: {name}: anchor found {s.count(old)} times: {old!r}")
    p.write_text(s.replace(old, new), encoding="utf-8", errors="surrogateescape")
EXT = "extern int rx_vita_mode, rx_vita_others, rx_vita_rival;\n"
def top(name): p = gen / name; p.write_text(EXT + p.read_text(encoding="utf-8", errors="surrogateescape"), encoding="utf-8", errors="surrogateescape")
# the mode, as a career series' event gives it (005b04e0)
edit("game/career_properties.c", 'else if(exact(key,"PlayerMode"))s=e->player_mode;else return 0;',
     'else if(exact(key,"PlayerMode"))s=e->player_mode;\n  else if(rx_vita_mode&&exact(key,"ActivityMode"))s=rx_vita_mode==5?"Eliminator":rx_vita_mode==6?"Overtake":"Outrun";else return 0;'); top("game/career_properties.c")
# Eliminator: riders - 1 laps, all of them left at first; who goes is the host's to say (rx_vita_left)
edit("game/race_activity_stub.c", "if (st == 5) SU32(act, 0xff088, U32(act, 0x26c));", "if (st == 5) SU32(act, 0xff088, U32(act, 0x26c) + (uint32_t)rx_vita_others);")
edit("game/race_activity_stub.c", "if (U32(act, 0x238) == 5) SU32(act, 0xff070, U32(act, 0x26c) - 1);", "if (U32(act, 0x238) == 5) SU32(act, 0xff070, U32(act, 0x26c) + (uint32_t)rx_vita_others - 1);"); top("game/race_activity_stub.c")
edit("game/loop_player.c", "    (void)c; (void)d;\n    if (U32(self, 0x21c) != 2 || n <= 0) return;\n", "    (void)c; (void)d;\n    if (rx_vita_others || U32(self, 0x21c) != 2 || n <= 0) return;\n"); top("game/loop_player.c")
# Overtake: the player waits a second for each rival
edit("game/race_activity.c", "SF32(act, 0x13e604, (float)(I32(act, 0x26c) - 1) * F32(slot, 0));", "SF32(act, 0x13e604, (float)(I32(act, 0x26c) + rx_vita_others - 1) * F32(slot, 0));"); top("game/race_activity.c")
edit("game/build_activity_event.c", "    if (count > 0) ACT_CALL(5, rx_ai_roster_build(U32(L, 0x14)", "    if (count > 0 && rx_vita_rival) { (void)rx_ai_rider_add_of_class((uint32_t)rx_vita_rival, U32(L, 0x18), type, U32(L, 0x10), 0); count--; }\n"
     "    if (count > 0) ACT_CALL(5, rx_ai_roster_build(U32(L, 0x14)"); top("game/build_activity_event.c")
# 0075f640, which the core left out: an Overtake's grid. The computer riders from the first place on, in the order of the list, the player behind them all
edit("game/build_activity_grid.c", 'if (mode == 6) act_unreached(0x0075fab0, "the mode 6 start zones (0075f640)");\n        const rx_addr t = ACT_PLAYER_LIST;\n        switch (type) {',
"""const rx_addr t = ACT_PLAYER_LIST;
        if (mode == 6) {
            uint32_t next = 0;
            for (uint32_t r = 0; r < rows; r++) {
                if (act_cell(t, 0x0093def8 /* "Active" */, r) == 0) continue;
                const uint32_t zone = act_cell(t, 0x00936ef4 /* "PlayerType" */, r) == 0 ? rows + (uint32_t)rx_vita_others - 1 : next++;
                SU32(L, 0x28, zone);
                ACT_CALL(2, rx_tbl_set_cell_int(t, 0x0093df00 /* "StartZone" */, r, L + 0x28));
                SU32(L, 0x40 + 4 * (zone & 0xf), 1);
                const uint32_t uid = act_cell(t, 0x0093df0c /* "UniqueId" */, r);
                if ((int32_t)uid > -1) net_zone_set(uid, rx_tbl_column_index(t, 0x0093df0c), zone);
            }
        } else switch (type) {"""); top("game/build_activity_grid.c")
p = gen / "api/race_format_session.inc"; p.write_text(p.read_text() + r'''
int rx_vita_mode, rx_vita_others, rx_vita_rival;
/* the same random numbers again (a replay): the original seeds them with the clock when it starts */
int rx_vita_seed(uint32_t seed) { SU32(0, 0x009cb860, seed); SU32(0, 0x009cb864, 0); SU32(crt_ptd(), 0x14, seed); return 0; }
/* Eliminator: so many are left, the player one of them; 1: it has won. `out`: the player goes instead, after `left` others */
int rx_vita_left(struct rx_session* s, int left, int out) {
    if (!session_ok(s)) return 1;
    const rx_addr player = local_player(), act = player ? U32(player, 0x94) : 0;
    if (!act || U32(act, 0x238) != 5 || U32(act, 0x21c) != 2) return 1;
    const rx_addr d = U32(U32(act, 0x268), 0);
    if (out) rx_driver_eliminate(d, (uint32_t)left);
    SU32(act, 0xff088, out ? 0u : (uint32_t)left);
    return 0;
}
/* Outrun: the time ran out */
int rx_vita_failed(struct rx_session* s) {
    if (!session_ok(s)) return 0;
    const rx_addr player = local_player(), act = player ? U32(player, 0x94) : 0;
    return act && U32(act, 0x238) == 8 && U32(U32(U32(act, 0x268), 0), 0x1128) != 0;
}
/* Section Race: a rider's best time in every section (slot as rx_session_mode_results has it); the number of sections. FLT_MAX: none yet */
int rx_vita_sections(struct rx_session* s, int slot, float* out, int max) {
    if (!session_ok(s)) return 0;
    const rx_addr player = local_player(), act = player ? U32(player, 0x94) : 0;
    if (!act || U32(act, 0) != 0x00944a74) return 0;
    rx_mode_results v; memset(&v, 0, sizeof v); v.size = sizeof v; v.version = RX_MODE_RESULTS_VERSION;
    (void)rx_mode_results_fill(s->game, player, &v);
    for (uint32_t i = 0; i < v.count && i < RX_MODE_RESULTS_ROWS; i++) {
        if (v.rows[i].slot != slot) continue;
        const rx_addr d = rx_stand(act, i), times = U32(d, 0x1144);
        const int n = I32(d, 0x1138) < max ? I32(d, 0x1138) : max;
        for (int k = 0; k < n; k++) out[k] = times ? F32(times, 4u * (uint32_t)k) : 3.4028235e38f;
        return n;
    }
    return 0;
}
''')
s = p.read_text(); p.write_text('#include "rx_mode_results.h"\n#include "../game/mode_results.h"\n#include "../game/race_driver.h"\n#include "../game/build_activity_int.h"\n' + s)
print("challenge: ok")
