"""The bakers for any folder: patch.py <out>: the game is read from $RX_GAME, everything else is written where the program runs"""
import re, sys, os
out = sys.argv[1]; os.makedirs(out, exist_ok=True); here = os.path.dirname(os.path.abspath(__file__)) + "/.."
HEAD = '#ifndef RX_HEAD\n#define RX_HEAD\n#include <stdlib.h>\nstatic const char* rx_game(void) { const char* g = getenv("RX_GAME"); return g ? g : "game"; }\n#endif\n'
for f in ("bake/bake.c", "bake/bodies.c", "bake/parts.c", "bake/ui_bake.c", "bake/snd_bake.c", "tools/slim.c", "tools/record.c"):
    s = open(os.path.join(here, f), encoding="utf-8").read()
    s = s.replace('fopen(DATA_DIR "/game/UIRegistry.xml", "r")', 'rx_registry()').replace('fopen(DATA_DIR "/opens.txt", "r")', 'fopen(getenv("RX_FILES"), "r")').replace('DATA_DIR "/packs/bodies.pack"', '"bodies.pack"').replace('DATA_DIR "/game"', 'rx_game()')
    assert "DATA_DIR" not in s, f
    s = s.replace('#include "../app/', '#include "app/').replace('#include "../ui/', '#include "ui/').replace('#include "../sound/', '#include "sound/')
    if f.endswith("snd_bake.c"):
        assert s.count("'%s'") == 2; s = s.replace("'%s'", '\\"%s\\"').replace("-af 'atrim", '-af \\"atrim').replace("%d%s' -f s16le", '%d%s\\" -f s16le')
        s = s.replace("SND_TABLES\n", 'static FILE* rx_registry(void) { char p[1200]; snprintf(p, sizeof p, "%s/UIRegistry.xml", rx_game()); return fopen(p, "r"); }\nSND_TABLES\n', 1)
    open(os.path.join(out, os.path.basename(f)), "w", encoding="utf-8").write(HEAD + s)
