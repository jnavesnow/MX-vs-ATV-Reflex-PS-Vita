/* ui.pack: everything the original menus read (layouts, strings, tables, fonts, art), taken out of the game's own databases on the Mac.
 * Pictures are already in the graphics chip's order. store_head; n x store_entry (grouped by database, then package); the bytes. */
#pragma once
#include <stdint.h>
#include "fmt_db.h"
#define STORE_MAGIC 0x31495552u /* RUI1 */
enum { STORE_RAW, STORE_DXT1, STORE_DXT5, STORE_RGBA }; /* DXT: padded to powers of two, swizzled; RGBA: rows of a multiple of 8 */
typedef struct { uint32_t magic, n; } store_head;
typedef struct { char db[32], pkg[64], name[64], type[16]; uint32_t at, bytes, kind; uint16_t w, h, pw, ph; } store_entry; /* w h: the picture; pw ph: with its padding */
/* the calls of fmt_db.h that the menus make, answered from ui.pack */
fmt_install* store_open(const char* game_dir);
const fmt_database* store_db(fmt_install* in, const char* name);
int store_has_db(fmt_install* in, const char* name);
const fmt_package* store_package(const fmt_database* d, const char* name);
const fmt_asset* store_find(const fmt_package* p, const char* name, const char* type);
int store_read(fmt_install* in, const fmt_asset* a, fmt_buf* out);
const store_entry* store_entry_of(const fmt_asset* a);
#define fmt_install_open store_open
#define fmt_install_db store_db
#define fmt_install_has_db store_has_db
#define fmt_db_package store_package
#define fmt_package_find store_find
#define fmt_install_read store_read
