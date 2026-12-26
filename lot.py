#!/usr/bin/env python3
"""The second core, which rides the practice lot while the first loads the event (compat/rx_vita_lot.c): the same sources with RX_VITA_LOT.
It digs no ruts: their three 4 MB buffers stay blank and are the first core's. After faster.py."""
import pathlib, sys
gen = pathlib.Path(sys.argv[1])
def edit(name, old, new):
    p = gen / name; s = p.read_text()
    if s.count(old) != 1: sys.exit(f"lot: {name}: anchor found {s.count(old)} times: {old!r}")
    p.write_text(s.replace(old, new))
NOT = "#ifdef RX_VITA_LOT\n    %s\n#endif\n"
edit("game/fx_deform.c", "void rx_fx_deform_render(rx_addr P) {\n", "void rx_fx_deform_render(rx_addr P) {\n" + NOT % "return;")
edit("src/rx_d3d.c", "static uint32_t d_clear(const uint32_t* a) {\n", "static uint32_t d_clear(const uint32_t* a) {\n" + NOT % "if (a[1] == 0 && U32(a[0], D_RT)) { const rx_addr e = level_entry(U32(a[0], D_RT), 0); if (e && U32(e, L_BYTES) >= 4u << 20) return 0; }")
edit("src/rx_d3d.c", "static uint32_t d_get_rt_data(const uint32_t* a) {\n", "static uint32_t d_get_rt_data(const uint32_t* a) {\n" + NOT % "{ const rx_addr e = level_entry(a[1], 0); if (e && U32(e, L_BYTES) >= 4u << 20) return 0; }")
