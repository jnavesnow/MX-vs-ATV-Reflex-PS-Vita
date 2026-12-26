/* the game's menus and display, and one thing more: the words of one of its string keys */
#include "../../ui/ui.c"
void text_of(const char* key, char* out, size_t n) { if (strncmp(key, "STR_", 4)) { snprintf(out, n, "%s", key); return; } key_text(key, out, n); if (!*out) snprintf(out, n, "%s", key); }
