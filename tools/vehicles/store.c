#include "fmt_db.h"
const fmt_database* store_db(fmt_install* in, const char* n){ return fmt_install_db(in,n); }
int store_has_db(fmt_install* in, const char* n){ return fmt_install_has_db(in,n); }
fmt_install* store_open(const char* d){ return fmt_install_open(d); }
const fmt_package* store_package(const fmt_database* d, const char* n){ return fmt_db_package(d,n); }
const fmt_asset* store_find(const fmt_package* p, const char* n, const char* t){ return fmt_package_find(p,n,t); }
int store_read(fmt_install* in, const fmt_asset* a, fmt_buf* o){ return fmt_install_read(in,a,o); }
