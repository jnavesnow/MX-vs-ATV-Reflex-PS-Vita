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
# what is solid must be seen: the sponsors' teardrop flags, the prize truck and the like also stand in their first pose
edit('"Boat", "SectionBanner"};', '"Boat", "SectionBanner", "eardrop", "earDrop", "PrizePickup", "Banner256", "Yacht", "boat", "BigOverhang", "Light_Spot_Base", "WWIAFTM"};')
edit("            const char* model = is || crowd", """            if (getenv("BAKE_WHY") && !is && e[i].type && !strstr(e[i].type, "Sound")) { const char* mn = fmt_entity_asset(&e[i], "ModelAsset"); if (mn && mn[0] && !strstr(mn, "Person") && strcmp(mn, "Editor_Default")) say("NOT BAKED %s %s", e[i].type, mn); }
            const char* model = is || crowd""")
# materials of one colour and no picture (poles, rails, fences, banner frames): ReflexSceneryMaterial.cs names the colour of each
edit("static look look_of(const fmt_entity* e, int slot, const char* binding) {", """static GLuint one_colour(const float* c, float times) {
    static struct { uint8_t px[4]; GLuint id; } had[256]; static int n; uint8_t px[4] = {0, 0, 0, 255};
    for (int k = 0; k < 3; k++) { const float v = c[k] * times * 255 + 0.5f; px[k] = (uint8_t)(v > 255 ? 255 : v < 0 ? 0 : v); }
    for (int i = 0; i < n; i++) if (!memcmp(had[i].px, px, 4)) return had[i].id;
    if (n == 256) return flat_texture(0);
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    memcpy(had[n].px, px, 4); had[n++].id = t; return t;
}
static void plain_look(const fmt_asset* a, const char* shader, look* l) {
    static const struct { const char *shader, *colour; float c[3]; int own; } those[] = { /* own: times the corner's own colour as well */
        {"Editor_DiffuseColor", "usr_diffuse_color", {1, 1, 1}, 0}, {"Template_SC_SP", "usr_solid_color", {0.34902f, 0.847059f, 0.294118f}, 0}, {"Template_SC_AO", "usr_solid_color_1", {1, 1, 1}, 0},
        {"Template_Color_Refl_Spec", "usr_color", {1, 1, 1}, 0}, {"Template_SC_VXAO", "usr_base_color", {1, 1, 1}, 1}, {"FMX_Dover_RoughGrey", NULL, {0.17451f, 0.201961f, 0.22549f}, 1}, {"SX_Kingston_Rough_White", NULL, {0.4f, 0.4f, 0.4f}, 1}, {"SM_Shelby_Buildings", NULL, {0.498039f, 0.498039f, 0.498039f}, 1}};
    for (unsigned i = 0; i < sizeof those / sizeof *those; i++) if (!strcmp(shader, those[i].shader)) {
        float c[4] = {those[i].c[0], those[i].c[1], those[i].c[2], 1}; if (those[i].colour) models_material_vector(a, those[i].colour, c);
        l->tex = one_colour(c, 1); l->alpha = 0; if (!those[i].own) l->scale = 3; return;
    }
    if (!strcmp(shader, "Template_Prelit_Color_Ctl")) { float c[4] = {1, 1, 1, 1}; models_material_vector(a, "usr_constant_color", c); l->tex = one_colour(c, models_material_value(a, "usr_prelit_power", 1)); l->alpha = 0; l->light = 4; l->scale = 1; }
    else if (!strcmp(shader, "FF_PowerLines") || !strcmp(shader, "FF_Lights_02")) { l->tex = flat_texture(255); l->alpha = 0; l->light = shader[3] == 'P' ? 2 : 1; } /* the corner's own colour, the lights ten times */
    else if (!strcmp(shader, "Template_Prelit_Stadiums") || !strcmp(shader, "Template_Prelit_Map_Ctl")) { l->tex = flat_texture(0); l->alpha = 0; l->light = 4; l->scale = 1; } /* a film screen, switched off */
}
static look look_of(const fmt_entity* e, int slot, const char* binding) {""")
edit('    if (!a) say("scenery: no material %s", name);\n', """    if (a && !l.tex) plain_look(a, shader, &l);
    if (!a) say("scenery: no material %s", name);
""")
edit('    if (!a) say("scenery: no material %s", name);', """    if (!a) say("scenery: no material %s", name);
    else if (!l.tex) { int x_material_textures(const void*, char (*)[96], int); char names[8][96]; const int m = x_material_textures(a, names, 8); char all[900] = ""; for (int k = 0; k < m; k++) { strcat(all, " | "); strcat(all, names[k]); } say("NO PICTURE %s, shader %s%s", name, shader, all); }""")
# the beam of the Freight Yard's film projector (ReflexLightGlow.shader, program 7) goes with the other beams, not solid
edit('if (strstr(shader, "LightBeam") || !strcmp(shader, "SX_DLC_FY_Light_Grad")) {', 'if (strstr(shader, "LightBeam") || strstr(shader, "ProjectionBeam") || !strcmp(shader, "SX_DLC_FY_Light_Grad")) {')
edit('    if (n < 600) { snprintf(known[n].name', """    { void x_note(const void*, const char*, int, int); x_note(a, name, l.alpha, l.tex != 0); }
    if (n < 600) { snprintf(known[n].name""")
# see-through by the material's own number, or by its picture at ten times the coordinates (ReflexSceneryMaterial.cs): glass, tower sheets, boat windows. Lit; the reflections on them are left out
edit('    if (a && !l.tex) plain_look(a, shader, &l);\n', """    if (a && !l.tex) plain_look(a, shader, &l);
    { int x_material_state(const void*, int, int);
      if (a && l.tex && l.alpha == 0 && x_material_state(a, 27, 0)) {
        const int glass = !strncmp(shader, "Template_Glass_Transperant", 26), tr = !strcmp(shader, "Template_DF_AO_SP_TR"), refl = !strcmp(shader, "Template_LoclRefl_Alpha_NM") || !strcmp(shader, "Template_WrldRefl_Alpha_NM");
        if (glass || tr) { l.alpha = 13; l.bright = glass ? models_material_value(a, "usr_transperancy", 0.5f) : models_material_value(a, "usr_opacity", 0.9f); if (x_material_state(a, 19, 5) == 6) l.bright = 1 - l.bright; }
        else if (refl) l.alpha = 14, l.bright = 10;
        else if (!strcmp(shader, "Template_Prelit_Map_A")) { const float p = models_material_value(a, "usr_power", 1); if (p < 0.3f) l.alpha = 14, l.bright = 1; else l.alpha = 7, l.light = 5, l.scale = 1, l.cp[0] = p > 0.9f ? 2 : 0; } /* the power is added to the colour: near 1 it is white */
      } }
""")
open(sys.argv[2], "w").write(s)
