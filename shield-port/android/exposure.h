/* The original tone maps every picture with each level's HDRSettings (exposure = 2 x key value / adapted brightness). Here
 * one factor per level stands for it, multiplied in by every world shader: no extra pass. */
#include <GLES2/gl2.h>
void exposure_source(GLuint shader, const char* source); /* glShaderSource; a fragment shader gains the factor */
void exposure_program(GLuint program);                   /* after linking: it takes the current factor, and later ones */
void exposure_set(const char* level);                    /* when the level is known; "" or unknown: 1 */
