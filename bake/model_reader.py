"""fmt_model.c for the baker: a few ramps have corners that are not numbers. The core's reader turns the whole model away; here only the triangles on such corners go"""
import sys
s = open(sys.argv[1]).read()
def edit(old, new):
    global s
    if s.count(old) != 1: sys.exit(f"model_reader: found {s.count(old)} times: {old!r}")
    s = s.replace(old, new)
edit('{ fmt_fail("surface %u: nonfinite position", s); goto fail; }', '{ f->pos[3 * v] = 1e9f; f->pos[3 * v + 1] = f->pos[3 * v + 2] = 0; }')
edit("if (a != b && b != c && a != c) {", "if (a != b && b != c && a != c && f->pos[3 * a] != 1e9f && f->pos[3 * b] != 1e9f && f->pos[3 * c] != 1e9f) {")
edit("if (repair_normals(f, flags) < 0) goto fail;", "if (repair_normals(f, flags) < 0) goto fail;\n        for (uint32_t v = 0; v < nv; v++) if (f->pos[3 * v] == 1e9f) f->pos[3 * v] = 0;")
open(sys.argv[2], "w").write(s)
