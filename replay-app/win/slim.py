"""Windows' folder listing learns the slim packages, as compat/patch_sources.py teaches the others: slim.py <fmt_vfs.c> <out>"""
import sys
s = open(sys.argv[1], encoding="utf-8").read()
a = "        else if (list_add(out, sub, ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow) < 0) { rc = -1; break; }\n"
assert s.count(a) == 1
s = s.replace(a, """        else {
            uint32_t h[6] = {0}; uint64_t size = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; const size_t ln = strlen(sub); slim* sl = NULL; char full[8200]; snprintf(full, sizeof full, "%s/%s", root, sub);
            if (ln > 8 && !strcmp(sub + ln - 8, ".package")) { fmt_file f = open_file(full); if (f != FMT_BAD_FILE) { if (!pread_all(f, 0, h, sizeof h) && !memcmp(h, "RXSLIM1", 8)) { size = h[2] | (uint64_t)h[3] << 32; sl = (slim*)calloc(1, sizeof *sl); if (sl) sl->n = h[4]; } close_file(f); } }
            if (list_add(out, sub, size) < 0) { rc = -1; break; }
            out->a[out->n - 1].slim = sl;
        }
""")
open(sys.argv[2], "w", encoding="utf-8").write(s)
