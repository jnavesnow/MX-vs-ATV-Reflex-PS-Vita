#include <android/log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exposure.h"
#include "settings.h"

/* From each level's HDRSettings and the median brightness of this port's own captures of it (2026-12-23), which stands for
 * the game's eye adaptation: exposure = 2 key / clamp(brightness, min, max), then the tone curve at that brightness. */
static const struct { const char* level; float gain; } LEVELS[] = {
    {"UI_Compound", 1.29f}, /* the practice lot */
    {"FMX_BuenaVista", 0.74f},
    {"FMX_BuenaVistaB", 0.86f},
    {"FMX_DLC03_FunFactory", 1.81f},
    {"FMX_DLC04_FunFactoryB", 1.58f},
    {"FMX_Dover", 1.11f},
    {"FMX_DoverB", 1.18f},
    {"FMX_Springfield", 0.84f},
    {"FMX_SpringfieldB", 1.21f},
    {"FR_Alpine", 1.68f},
    {"FR_Cheyenne", 1.04f},
    {"FR_Gibson", 1.34f},
    {"NAT_Bedford", 0.76f},
    {"NAT_BedfordB", 0.66f},
    {"NAT_Concord", 0.83f},
    {"NAT_ConcordB", 1.05f},
    {"NAT_DLC05_Dalton", 1.25f},
    {"NAT_DLC06_DaltonB", 1.26f},
    {"NAT_Renne", 0.93f},
    {"NAT_RenneB", 0.93f},
    {"NAT_Stillwater", 1.27f},
    {"NAT_StillwaterB", 1.14f},
    {"PX_Laguna", 0.87f},
    {"PX_LagunaB", 1.33f},
    {"PX_LagunaB_BW", 1.49f},
    {"PX_Laguna_BW", 0.97f},
    {"SX_DLC01_FreightYard", 1.18f},
    {"SX_DLC02_FreightYardB", 1.03f},
    {"SX_FortDodge", 0.95f},
    {"SX_FortDodgeB", 0.88f},
    {"SX_KingstonB", 0.83f},
    {"SX_Manchester", 1.03f},
    {"SX_ManchesterB", 1.66f},
    {"SX_Springfield", 1.00f},
    {"SX_SpringfieldB", 1.01f},
    {"TRX_Halifax", 1.62f},
    {"TRX_HalifaxBW", 1.25f},
    {"TRX_Lynchburg", 0.97f},
    {"TRX_LynchburgBW", 0.78f},
    {"TRX_Verde", 0.90f},
    {"TRX_VerdeBW", 0.83f},
};

#define NPROG 128
static GLuint g_prog_list[NPROG];
static int g_nprog;
static float g_gain = 1;

void exposure_source(GLuint shader, const char* source) {
    const char* main_at = strstr(source, "void main()");
    if (!strstr(source, "gl_FragColor") || !main_at) {
        glShaderSource(shader, 1, &source, NULL);
        return;
    }
    static const char tail[] = "\nuniform mediump float expo; void main() { world_main(); gl_FragColor.rgb *= expo; }\n";
    const size_t n = strlen(source) + sizeof tail + 16;
    char* out = malloc(n);
    snprintf(out, n, "%.*svoid world_main()%s%s", (int)(main_at - source), source, main_at + strlen("void main()"), tail);
    const char* text = out;
    glShaderSource(shader, 1, &text, NULL);
    free(out);
}

static void apply(GLuint p) {
    const GLint at = glGetUniformLocation(p, "expo");
    if (at < 0) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    glUseProgram(p);
    glUniform1f(at, g_gain);
    glUseProgram((GLuint)was);
}
void exposure_program(GLuint p) {
    if (g_nprog < NPROG) g_prog_list[g_nprog++] = p;
    apply(p);
}
void exposure_set(const char* level) {
    g_gain = 1;
    for (unsigned i = 0; g_settings.tonemap && i < sizeof LEVELS / sizeof *LEVELS; i++)
        if (!strcmp(level, LEVELS[i].level)) g_gain = LEVELS[i].gain;
    for (int i = 0; i < g_nprog; i++) apply(g_prog_list[i]);
    __android_log_print(ANDROID_LOG_INFO, "rxview", "exposure %s: %.2f", level, g_gain);
}
