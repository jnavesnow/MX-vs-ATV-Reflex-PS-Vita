/* The one file people start on Windows: a small window that is there at once, unpacks the app beside it the first time, runs it and says what it is doing.
 * pack-win.sh appends the app: every file deflated, then a table of them, then a foot (pack.py has the same layout). NAME, FOLDER, ASK and APP come from there.
 *   the app says, a line each:  at <address>   |   work <0 or 1> <0..1000> <ready: 0 or 1> <words>     anything else is kept, and shown if it ends badly
 *   the app hears:              quit; and the end of its input when this window is gone, however that came about */
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <zlib.h>
#ifndef NAME
#define NAME "Reflex Data Builder"
#define FOLDER "Reflex Data Builder"
#define ASK "Stop the work and quit?\nIt goes on from there next time."
#define APP "python.exe" /* the signed one of the Python Software Foundation (python.py), which runs app.py beside it */
#endif
#define WIDE_(s) L##s
#define WIDE(s) WIDE_(s)
#define TITLE WIDE(NAME)
typedef struct { char magic[8]; uint64_t table; uint32_t files, id; uint64_t unpacked; } foot; /* the last bytes of this program */
typedef struct { char name[104]; uint64_t at; uint32_t packed, size, sum, more; } entry;     /* name: UTF-8, with / */
enum { M_SHARE = WM_APP + 1, M_READY, M_LINE, M_ENDED, B_OPEN = 10, B_QUIT };
static HWND W, SAY, BAR, OPEN, QUIT; static HANDLE g_app, g_job, g_to; static wchar_t g_address[128], g_dir[MAX_PATH * 2]; static int g_working, g_ready, g_quiet, g_code, g_asked; static char g_said[16384]; static const wchar_t* g_args;
static ITaskbarList3* g_task;

static void stop(const wchar_t* text) { if (!g_quiet) MessageBoxW(W, text, TITLE, MB_ICONERROR | MB_SETFOREGROUND); else { char a[2048]; DWORD n = WideCharToMultiByte(CP_UTF8, 0, text, -1, a, sizeof a, NULL, NULL); if (n) WriteFile(GetStdHandle(STD_ERROR_HANDLE), a, n - 1, &n, NULL); } ExitProcess(1); }
static void stopf(const wchar_t* f, ...) { wchar_t t[1800]; va_list a; va_start(a, f); _vsnwprintf(t, 1799, f, a); t[1799] = 0; va_end(a); stop(t); }
static void why(wchar_t* to, int max) { const DWORD e = GetLastError(); if (!FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, e, 0, to, max, NULL)) _snwprintf(to, max, L"error %lu", e); }

/* ---- unpacking ---- */
static const uint8_t* g_all; static entry* g_table; static foot g_foot; static volatile LONG g_next, g_bad; static volatile LONG64 g_done; static wchar_t g_what[600];
static DWORD WINAPI unpack_some(void* x) {
    for (LONG i; (i = InterlockedIncrement(&g_next) - 1) < (LONG)g_foot.files && !g_bad;) {
        const entry* e = &g_table[i]; wchar_t p[MAX_PATH * 2 + 120]; const int n = _snwprintf(p, MAX_PATH * 2, L"%s\\", g_dir); MultiByteToWideChar(CP_UTF8, 0, e->name, -1, p + n, 110);
        for (wchar_t* q = p + n; *q; q++) if (*q == L'/') { *q = 0; CreateDirectoryW(p, NULL); *q = L'\\'; }
        uint8_t* o = malloc(e->size + 1); uLongf got = e->size; HANDLE f = INVALID_HANDLE_VALUE; DWORD put = 0; int ok = o && uncompress(o, &got, g_all + e->at, e->packed) == Z_OK && got == e->size && crc32(0, o, got) == e->sum;
        if (!ok) { if (!InterlockedExchange(&g_bad, 1)) wcscpy(g_what, L"This program is damaged. Download it again."); }
        else if ((f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL)) == INVALID_HANDLE_VALUE || !WriteFile(f, o, e->size, &put, NULL) || put != e->size) { if (!InterlockedExchange(&g_bad, 1)) { wchar_t t[300]; why(t, 300); _snwprintf(g_what, 599, L"Cannot write %s\n\n%s", p, t); } }
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f); free(o); InterlockedExchangeAdd64(&g_done, e->size); if (W) PostMessageW(W, M_SHARE, (WPARAM)(g_done * 1000 / (g_foot.unpacked + 1)), 0);
    }
    return 0;
}
static void remove_folder(const wchar_t* d) { /* one of this program's own, under FOLDER */
    wchar_t p[MAX_PATH * 2 + 8]; _snwprintf(p, MAX_PATH * 2, L"%s\\*", d); WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(p, &f); if (h == INVALID_HANDLE_VALUE) return;
    do { if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue; _snwprintf(p, MAX_PATH * 2, L"%s\\%s", d, f.cFileName); if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue; if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) remove_folder(p); else DeleteFileW(p); } while (FindNextFileW(h, &f));
    FindClose(h); RemoveDirectoryW(d);
}
/* where the app is unpacked to; it stays there for the next time, until everything is made or a newer one comes */
static void unpack(void) {
    wchar_t self[MAX_PATH * 2], base[2][MAX_PATH * 2], t[300]; GetModuleFileNameW(NULL, self, MAX_PATH * 2);
    HANDLE f = CreateFileW(self, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL), m = f == INVALID_HANDLE_VALUE ? NULL : CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL); LARGE_INTEGER z = {0}; if (m) GetFileSizeEx(f, &z); g_all = m ? MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (!g_all) { why(t, 300); stopf(L"This program cannot read itself.\n\n%s", t); }
    memcpy(&g_foot, g_all + z.QuadPart - sizeof g_foot, sizeof g_foot); if (memcmp(g_foot.magic, "RXPACK1", 8) || g_foot.table + (uint64_t)g_foot.files * sizeof(entry) + sizeof g_foot != (uint64_t)z.QuadPart) stop(L"This program is not complete. Download it again."); g_table = (entry*)(g_all + g_foot.table);
    PWSTR local = NULL; if (SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &local) == S_OK) _snwprintf(base[0], MAX_PATH, L"%s\\" WIDE(FOLDER), local); else base[0][0] = 0;
    wcscpy(base[1], self); *wcsrchr(base[1], L'\\') = 0; wcsncat(base[1], L"\\" WIDE(FOLDER) L" program", 60); HANDLE one = CreateMutexW(NULL, FALSE, L"Local\\" WIDE(FOLDER) L" unpacking"); WaitForSingleObject(one, 120000); /* started twice: the second waits for the first's files */
    int found = 0; wchar_t mark[MAX_PATH * 2 + 32];
    for (int i = 0; i < 2 && !found; i++) { if (!*base[i]) continue; _snwprintf(g_dir, MAX_PATH * 2, L"%s\\app-%08x", base[i], g_foot.id); _snwprintf(mark, MAX_PATH * 2, L"%s\\complete", g_dir); found = GetFileAttributesW(mark) != INVALID_FILE_ATTRIBUTES; }
    ULARGE_INTEGER room = {0}; const uint64_t need = g_foot.unpacked + (32u << 20);
    for (int i = 0; i < 2 && !found; i++) { if (!*base[i]) continue; CreateDirectoryW(base[i], NULL); room.QuadPart = 0; if (!GetDiskFreeSpaceExW(base[i], &room, NULL, NULL) || room.QuadPart < need) { RemoveDirectoryW(base[i]); if (i) stopf(L"There is not enough room to unpack the program: %llu MB are needed, on the disk with your user folder or on the one this file is on.", need >> 20); continue; }
        _snwprintf(g_dir, MAX_PATH * 2, L"%s\\app-%08x", base[i], g_foot.id); _snwprintf(mark, MAX_PATH * 2, L"%s\\complete", g_dir);
        wchar_t p[MAX_PATH * 2 + 32]; _snwprintf(p, MAX_PATH * 2, L"%s\\app-*", base[i]); WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW(p, &d); if (h != INVALID_HANDLE_VALUE) { do { _snwprintf(p, MAX_PATH * 2, L"%s\\%s\\" WIDE(APP), base[i], d.cFileName); if (!DeleteFileW(p) && GetLastError() == ERROR_ACCESS_DENIED) continue; _snwprintf(p, MAX_PATH * 2, L"%s\\%s", base[i], d.cFileName); remove_folder(p); } while (FindNextFileW(h, &d)); FindClose(h); } /* an older version's; one that runs keeps its files */
        CreateDirectoryW(g_dir, NULL); SYSTEM_INFO s; GetSystemInfo(&s); int n = s.dwNumberOfProcessors > 8 ? 8 : (int)s.dwNumberOfProcessors; HANDLE hand[8]; for (int k = 0; k < n; k++) hand[k] = CreateThread(NULL, 0, unpack_some, NULL, 0, NULL); WaitForMultipleObjects(n, hand, TRUE, INFINITE);
        if (g_bad) { remove_folder(g_dir); stop(g_what); } CloseHandle(CreateFileW(mark, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL)); break; }
    ReleaseMutex(one); CloseHandle(one); UnmapViewOfFile(g_all); CloseHandle(m); CloseHandle(f);
}

/* ---- the app ---- */
static DWORD WINAPI run(void* x) {
    __builtin_cpu_init(); if (!__builtin_cpu_supports("sse4.2") || !__builtin_cpu_supports("popcnt")) stop(L"This computer's processor is too old for this program: it needs SSE4.2, which Intel's have since 2009 and AMD's since 2011.");
    unpack(); if (W) PostMessageW(W, M_SHARE, 1000, 0);
    SECURITY_ATTRIBUTES in = {sizeof in, NULL, TRUE}; HANDLE from = NULL, out = GetStdHandle(STD_OUTPUT_HANDLE), err = GetStdHandle(STD_ERROR_HANDLE), take = NULL; wchar_t t[300];
    if (!g_quiet) { CreatePipe(&from, &out, &in, 1 << 16); SetHandleInformation(from, HANDLE_FLAG_INHERIT, 0); err = out; CreatePipe(&take, &g_to, &in, 0); SetHandleInformation(g_to, HANDLE_FLAG_INHERIT, 0); }
    static wchar_t cmd[32768]; _snwprintf(cmd, 32767, L"\"%s\\" WIDE(APP) L"\" -X utf8 \"%s\\app.py\" %s%s", g_dir, g_dir, g_quiet ? L"" : L"--window ", g_args); wchar_t exe[MAX_PATH * 2 + 32]; _snwprintf(exe, MAX_PATH * 2, L"%s\\" WIDE(APP), g_dir);
    STARTUPINFOW s = {.cb = sizeof s, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = take, .hStdOutput = out, .hStdError = err}; PROCESS_INFORMATION p;
    if (!CreateProcessW(exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &s, &p)) { const DWORD e = GetLastError(); why(t, 300); if (e == ERROR_FILE_NOT_FOUND || e == ERROR_VIRUS_INFECTED || e == ERROR_ACCESS_DENIED) stopf(L"The program was unpacked, but Windows did not let it start:\n%s\n%s\nAn antivirus program may have taken it away. Allow this folder there, then try again:\n%s", exe, t, g_dir); stopf(L"The program could not be started.\n\n%s", t); }
    CloseHandle(p.hThread); g_app = p.hProcess;
    if (!g_quiet) { CloseHandle(out); CloseHandle(take); static char line[4096]; size_t n = 0; char b[4096]; DWORD got;
        while (ReadFile(from, b, sizeof b, &got, NULL) && got) for (DWORD i = 0; i < got; i++) { if (b[i] == '\r') continue; if (b[i] != '\n' && n < sizeof line - 1) { line[n++] = b[i]; continue; } line[n] = 0; n = 0; SendMessageW(W, M_LINE, 0, (LPARAM)line); }
        if (n) { line[n] = 0; SendMessageW(W, M_LINE, 0, (LPARAM)line); } }
    WaitForSingleObject(g_app, INFINITE); DWORD code = 0; GetExitCodeProcess(g_app, &code); g_code = (int)code; if (W) PostMessageW(W, M_ENDED, 0, 0); return 0;
}
static void say(const char* s) { DWORD n; if (g_to) WriteFile(g_to, s, (DWORD)strlen(s), &n, NULL); }
static void line(const char* s) {
    int share, ready, working, at = 0; wchar_t t[600];
    if (!strncmp(s, "at ", 3)) { MultiByteToWideChar(CP_UTF8, 0, s + 3, -1, g_address, 127); SetWindowTextW(SAY, L"The page is open in your browser. Everything is chosen there.\nKeep this window open while it works."); SendMessageW(BAR, PBM_SETPOS, 0, 0); ShowWindow(BAR, SW_HIDE); EnableWindow(OPEN, TRUE); return; }
    if (sscanf(s, "work %d %d %d %n", &working, &share, &ready, &at) == 3 && at) {
        MultiByteToWideChar(CP_UTF8, 0, s + at, -1, t, 599); t[599] = 0; g_working = working; g_ready = ready; SetWindowTextW(SAY, t); ShowWindow(BAR, share ? SW_SHOW : SW_HIDE); SendMessageW(BAR, PBM_SETPOS, share, 0);
        if (g_task) { if (working) g_task->lpVtbl->SetProgressValue(g_task, W, share, 1000); else g_task->lpVtbl->SetProgressState(g_task, W, TBPF_NOPROGRESS); } return; }
    const size_t n = strlen(g_said), m = strlen(s); if (n + m + 2 < sizeof g_said) { memcpy(g_said + n, s, m); strcpy(g_said + n + m, "\n"); }
}
static void open_page(void) { if (*g_address) ShellExecuteW(W, L"open", g_address, NULL, NULL, SW_SHOWNORMAL); }
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case M_SHARE: SendMessageW(BAR, PBM_SETPOS, a, 0); if (a == 1000) SetWindowTextW(SAY, L"Starting"); return 0;
    case M_LINE: line((const char*)b); return 0;
    case M_ENDED: if (g_code && !g_asked) { static wchar_t t[4200]; const char* s = g_said; const size_t n = strlen(s); if (n > 1500) s += n - 1500; wcscpy(t, L"The program ended with an error.\n\n"); const size_t k = wcslen(t); MultiByteToWideChar(CP_UTF8, 0, s, -1, t + k, 4000); t[4199] = 0; MessageBoxW(w, t, TITLE, MB_ICONERROR | MB_SETFOREGROUND); } DestroyWindow(w); return 0;
    case WM_COMMAND: if (LOWORD(a) == B_OPEN) open_page(); else if (LOWORD(a) == B_QUIT) SendMessageW(w, WM_CLOSE, 0, 0); return 0;
    case WM_CLOSE: if (!g_app) { DestroyWindow(w); ExitProcess(0); } if (g_asked) return 0; if (g_working && MessageBoxW(w, WIDE(ASK), TITLE, MB_ICONQUESTION | MB_YESNO) != IDYES) return 0; g_asked = 1; EnableWindow(QUIT, FALSE); EnableWindow(OPEN, FALSE); SetWindowTextW(SAY, L"Ending"); say("quit\n"); SetTimer(w, 1, 15000, NULL); return 0;
    case WM_TIMER: TerminateProcess(g_app, 0); return 0;
    case WM_QUERYENDSESSION: return TRUE; /* the app hears of it by the end of its input */
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)a, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_DESTROY: PostQuitMessage(0); return 0; }
    return DefWindowProcW(w, m, a, b);
}
int WINAPI wWinMain(HINSTANCE h, HINSTANCE old, PWSTR args, int show) {
    g_args = args; g_quiet = wcsstr(args, L"--go") || wcsstr(args, L"--help") || wcsstr(args, L"--make");
    if (g_quiet) { if (AttachConsole(ATTACH_PARENT_PROCESS) && !GetStdHandle(STD_OUTPUT_HANDLE)) { SECURITY_ATTRIBUTES in = {sizeof in, NULL, TRUE}; HANDLE c = CreateFileW(L"CONOUT$", GENERIC_WRITE | GENERIC_READ, FILE_SHARE_WRITE, &in, OPEN_EXISTING, 0, NULL); SetStdHandle(STD_OUTPUT_HANDLE, c); SetStdHandle(STD_ERROR_HANDLE, c); } run(NULL); if (g_ready) remove_folder(g_dir); return g_code; }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE); CoInitialize(NULL); INITCOMMONCONTROLSEX c = {sizeof c, ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES}; InitCommonControlsEx(&c);
    HDC d = GetDC(NULL); const int dpi = GetDeviceCaps(d, LOGPIXELSX); ReleaseDC(NULL, d);
#define Z(v) MulDiv(v, dpi, 96)
    WNDCLASSW k = {.lpfnWndProc = proc, .hInstance = h, .hIcon = LoadIconW(h, MAKEINTRESOURCEW(1)), .hCursor = LoadCursorW(NULL, IDC_ARROW), .hbrBackground = (HBRUSH)(COLOR_WINDOW + 1), .lpszClassName = L"ReflexStart"}; RegisterClassW(&k);
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX; RECT r = {0, 0, Z(440), Z(142)}; AdjustWindowRect(&r, style, FALSE); const int ww = r.right - r.left, wh = r.bottom - r.top; RECT work; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    W = CreateWindowExW(WS_EX_CONTROLPARENT, L"ReflexStart", TITLE, style, (work.left + work.right - ww) / 2, (work.top + work.bottom - wh) / 2, ww, wh, NULL, NULL, h, NULL);
    LOGFONTW lf = {.lfHeight = -Z(12), .lfWeight = FW_NORMAL, .lfQuality = CLEARTYPE_QUALITY, .lfFaceName = L"Segoe UI"}; HFONT font = CreateFontIndirectW(&lf);
    SAY = CreateWindowExW(0, L"STATIC", L"Getting ready. This takes a moment the first time.", WS_CHILD | WS_VISIBLE | SS_NOPREFIX, Z(18), Z(16), Z(404), Z(38), W, NULL, h, NULL); BAR = CreateWindowExW(0, PROGRESS_CLASSW, NULL, WS_CHILD | WS_VISIBLE, Z(18), Z(62), Z(404), Z(12), W, NULL, h, NULL); SendMessageW(BAR, PBM_SETRANGE32, 0, 1000);
    OPEN = CreateWindowExW(0, L"BUTTON", L"&Open the page", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_DISABLED | BS_DEFPUSHBUTTON, Z(202), Z(96), Z(122), Z(30), W, (HMENU)B_OPEN, h, NULL); QUIT = CreateWindowExW(0, L"BUTTON", L"&Quit", WS_CHILD | WS_VISIBLE | WS_TABSTOP, Z(332), Z(96), Z(90), Z(30), W, (HMENU)B_QUIT, h, NULL);
    HWND all[] = {SAY, OPEN, QUIT}; for (int i = 0; i < 3; i++) SendMessageW(all[i], WM_SETFONT, (WPARAM)font, TRUE); ShowWindow(W, show); UpdateWindow(W);
    if (CoCreateInstance(&CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER, &IID_ITaskbarList3, (void**)&g_task) != S_OK) g_task = NULL;
    CloseHandle(CreateThread(NULL, 0, run, NULL, 0, NULL)); MSG m; while (GetMessageW(&m, NULL, 0, 0) > 0) if (!IsDialogMessageW(W, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    if (g_ready) remove_folder(g_dir); /* everything is made: nothing of the program stays behind */
    return g_code;
}
