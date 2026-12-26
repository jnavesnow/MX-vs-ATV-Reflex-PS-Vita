"""scenery.c for the baker: a Free Ride's pack also holds what the level's challenges stand up (Hill Climb, Trailblazer, Target Practice: their first variant), each
thing by itself and marked with whose it is (pack_prop.gate: PART_FREE + 0 the Free Ride's own, 1 .. 3 the challenges', 4 the Tag ball), so that the game shows only what is there"""
import sys
s = open(sys.argv[1]).read()
def edit(old, new, n=1):
    global s
    if s.count(old) != n: sys.exit(f"challenges: found {s.count(old)} times: {old!r}")
    s = s.replace(old, new)
edit("    int subs[2] = {sub, -1};", """    int subs[6] = {sub, -1, -1, -1, -1, -1};
    g_parted = activity && !strcmp(activity, "FreeRide") && !strncmp(level, "FR_", 3);
    for (int q = 2; g_parted && q < 6; q++) {
        static const char* const theirs[4] = {"ChallengeHillClimbA", "ChallengeTrailblazerA", "ChallengeTargetPractice", "Tag"};
        const char* own = fmt_level_activity_subscene(g_lv, theirs[q - 2]);
        subs[q] = own ? fmt_scene_find_subscene(sc, own) : -1;
        say("scenery: %s %s", theirs[q - 2], own ? own : "MISSING");
    }""")
a = s.index("int scenery_load("); b = s.index("\n}\n", a); f = s[a:b]
if f.count("q < 2") < 3: sys.exit("challenges: loops")
s = s[:a] + f.replace("q < 2", "q < 6") + s[b:]
edit("            const char* model = is || crowd", """            if (q == 5) is = e[i].type && !strcmp(e[i].type, "PhysicsRSData"); /* Tag: its ball */
            if (q == 4 && e[i].type && !strcmp(e[i].type, "CollectibleTargetPracticeRSData")) is = 1;
            const char* model = is || crowd""")
edit("            else if (q == 1 && !strcmp(e[i].type, \"ModelRSData\")) place_prop(&e[i], k, m);", "            else if (q && g_parted) { place_prop(&e[i], k, m); g_prop[g_nprop - 1].gate = 16 + q - 1; }\n            else if (q == 1 && !strcmp(e[i].type, \"ModelRSData\")) place_prop(&e[i], k, m);")
edit("!strcmp(e[i].type, \"DropGateRSData\")) place_prop(&e[i], k, m);", "!strcmp(e[i].type, \"DropGateRSData\")) { place_prop(&e[i], k, m); if (q == 5) g_prop[g_nprop - 1].gate = 16 + 4; }")
edit("static void place_prop(", "static int g_parted;\nstatic void place_prop(")
edit("s->nverts > 65535 || s->skinned) continue;\n            if (!lod) p->parts[j].l", "s->nverts > 65535 || (s->skinned && !g_parted)) continue; /* markers and flags: their rest shape */\n            if (!lod) p->parts[j].l")
edit("svert* v = place(s, d->m->nodes[bd->node].world, NULL, m, &p->parts[j].l);", "static const float still[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};\n            svert* v = place(s, s->skinned ? still : d->m->nodes[bd->node].world, NULL, m, &p->parts[j].l);")
open(sys.argv[2], "w").write(s)
