#!/usr/bin/env python3
"""Reflex Data Builder: makes the PS Vita port's data files from someone's own copy of MX vs. ATV Reflex (PC).

  python3 app.py                                   the app: a page in the browser
  python3 app.py --game FOLDER --out FOLDER --go   without the page
The game's folder is only read. Nothing here connects to the internet: the page is served to this computer alone."""
import argparse, http.server, json, os, re, secrets, shutil, socketserver, subprocess, sys, threading, time, urllib.request, webbrowser

PACKED = getattr(sys, "frozen", False)
HERE = getattr(sys, "_MEIPASS", None) or os.path.dirname(os.path.abspath(__file__))
WINDOWS, MAC = os.name == "nt", sys.platform == "darwin"
QUIET = {"creationflags": 0x08000000 | 0x00004000} if WINDOWS else {}   # no window, below normal priority
RIDERS = {"all": ("career", "arcade"), "career": ("career",), "none": ()}
KINDS = {"game": "Game files", "base": "Menus and bikes", "track": "Tracks", "dirt": "Sharp dirt", "sound0": "Sounds", "sound": "Sounds", "career": "Career riders", "arcade": "Arcade riders"}
ROOM = {"none": 5.6, "career": 7.6, "all": 9.6}   # GB, with some to spare
APP_ID = re.compile(r"[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}")


def tool(name):
    for d in (HERE, os.path.join(HERE, "build", "win" if WINDOWS else "bin"), None, "/opt/homebrew/bin", "/usr/local/bin"):
        p = shutil.which(name, path=d) if d else shutil.which(name)
        if p:
            return p
    return None


def lines(name):
    with open(os.path.join(HERE, name), encoding="utf-8") as f:
        return [l.rstrip("\r\n") for l in f if l.strip()]


def jobs():
    out = []
    for l in lines("jobs.txt"):
        kind, weight, to, what = l.split("\t")
        out.append({"kind": kind, "weight": int(weight), "to": to, "what": what.split()})
    return out


def missing(folder):
    """The game's files the port needs that are not in a folder."""
    return [n for n in lines("files.txt") if not os.path.isfile(os.path.join(folder, *n.split("/")))]


def game_in(folder):
    """The game's folder in or below the one that was named, or None."""
    for below in ("", "MX vs ATV Reflex", "common/MX vs ATV Reflex", "steamapps/common/MX vs ATV Reflex"):
        d = os.path.join(folder, *below.split("/")) if below else folder
        if os.path.isdir(os.path.join(d, "Database")) and os.path.isfile(os.path.join(d, "MXRegistry.bxml")):
            return os.path.abspath(d)
    return None


def find_game():
    """Where Steam puts it, in every library Steam knows."""
    roots = []
    if WINDOWS:
        import winreg
        for hive, key, name in ((winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath"), (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath")):
            try:
                with winreg.OpenKey(hive, key) as k:
                    roots.append(winreg.QueryValueEx(k, name)[0])
            except OSError:
                pass
        roots.append(r"C:\Program Files (x86)\Steam")
    else:
        roots += [os.path.expanduser(p) for p in ("~/Library/Application Support/Steam", "~/.steam/steam", "~/.local/share/Steam")]
    for r in list(roots):
        try:
            with open(os.path.join(r, "steamapps", "libraryfolders.vdf"), encoding="utf-8", errors="replace") as f:
                roots += [p.replace("\\\\", "\\") for p in re.findall(r'"path"\s+"([^"]+)"', f.read())]
        except OSError:
            pass
    for r in roots:
        g = game_in(r)
        if g:
            return g
    return None


def pick_folder(words):
    """The computer's own window for choosing a folder; None if it was closed."""
    if MAC:
        r = subprocess.run(["osascript", "-e", 'POSIX path of (choose folder with prompt "%s")' % words], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        return r.stdout.decode("utf-8", "replace").strip() or None
    if WINDOWS:
        import ctypes
        from ctypes import wintypes as w

        class Ask(ctypes.Structure):
            _fields_ = [("owner", w.HWND), ("root", ctypes.c_void_p), ("name", w.LPWSTR), ("title", w.LPCWSTR), ("flags", w.UINT), ("fn", ctypes.c_void_p), ("param", w.LPARAM), ("image", ctypes.c_int)]
        ole, shell = ctypes.windll.ole32, ctypes.windll.shell32
        shell.SHBrowseForFolderW.restype, shell.SHBrowseForFolderW.argtypes = ctypes.c_void_p, [ctypes.POINTER(Ask)]
        shell.SHGetPathFromIDListW.argtypes, ole.CoTaskMemFree.argtypes = [ctypes.c_void_p, w.LPWSTR], [ctypes.c_void_p]
        ole.CoInitialize(None)
        try:
            name, path = ctypes.create_unicode_buffer(260), ctypes.create_unicode_buffer(260)
            it = shell.SHBrowseForFolderW(ctypes.byref(Ask(ctypes.windll.user32.GetForegroundWindow(), None, ctypes.cast(name, w.LPWSTR), words, 0x41, None, 0, 0)))
            if not it:
                return None
            shell.SHGetPathFromIDListW(it, path)
            ole.CoTaskMemFree(it)
            return path.value or None
        finally:
            ole.CoUninitialize()
    raise ValueError("Type the folder instead")


def memory():
    """GB in this computer."""
    try:
        if WINDOWS:
            import ctypes
            class M(ctypes.Structure):
                _fields_ = [("n", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [(k, ctypes.c_ulonglong) for k in "abcdefg"]
            m = M(); m.n = ctypes.sizeof(M)
            ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m))
            return m.a / 2 ** 30
        return os.sysconf("SC_PAGE_SIZE") * os.sysconf("SC_PHYS_PAGES") / 2 ** 30
    except (ValueError, OSError, AttributeError):
        return 8


def at_once():
    """Half the processor and a third of the memory at the most: the computer stays usable."""
    return max(1, min((os.cpu_count() or 2) // 2, int(memory() / 3), 8))


class Builder:
    def __init__(self, home):
        self.home = home
        os.makedirs(home, exist_ok=True)
        self.lock = threading.RLock()
        self.game, self.out, self.riders, self.running, self.said, self.failed, self.live = find_game() or "", os.path.join(os.path.expanduser("~"), "Documents", "Reflex Vita data"), "all", False, "", [], {}
        self.all, self.halt, self.began, self.did, self.thread, self.short = jobs(), False, 0, 0, None, []
        try:
            with open(os.path.join(home, "settings.json"), encoding="utf-8") as f:
                k = json.load(f)
            self.game = game_in(k.get("game") or "") or self.game if k.get("game") else self.game
            self.out, self.riders = k.get("out") or self.out, k.get("riders") if k.get("riders") in RIDERS else "all"
        except (OSError, ValueError, AttributeError):
            pass
        self.look()

    # ---- what is chosen ----
    def keep(self):
        with open(os.path.join(self.home, "settings.json"), "w", encoding="utf-8") as f:
            json.dump({"game": self.game, "out": self.out, "riders": self.riders}, f, indent=1)

    def look(self):
        self.short = missing(self.game) if self.game else []
        self.done = set()
        try:
            with open(self.path("builder-log", "done.txt"), encoding="utf-8") as f:
                self.done = {l.strip() for l in f}
        except OSError:
            pass
        self.done = {j["to"] for j in self.all if j["to"] in self.done and os.path.exists(self.data(j["to"]))}

    def path(self, *p):
        return os.path.join(self.out, *p)

    def data(self, to=""):
        return os.path.join(self.out, "reflex", *to.split("/")) if to else os.path.join(self.out, "reflex")

    def still(self):
        if self.running:
            raise ValueError("Stop the work first")

    def set_game(self, folder):
        self.still()
        g = game_in(os.path.expanduser(folder.strip().strip('"')))
        if not g:
            raise ValueError("The game is not there. Choose the folder MX vs ATV Reflex, the one with MXReflex.exe and Database in it")
        self.game = g
        self.look(); self.keep()

    def set_out(self, folder):
        self.still()
        d = os.path.abspath(os.path.expanduser(folder.strip().strip('"')))
        if os.path.basename(d) == "reflex" and os.path.exists(os.path.join(d, "ui.pack")):
            d = os.path.dirname(d)
        if self.game and (d + os.sep).startswith(self.game + os.sep):
            raise ValueError("Choose a folder outside the game's own")
        self.out = d
        self.look(); self.keep()

    def set_riders(self, r):
        self.still()
        if r in RIDERS:
            self.riders = r
            self.keep()

    # ---- the Photon App ID ----
    def has_id(self):
        try:
            with open(self.data("appid.txt"), encoding="utf-8", errors="replace") as f:
                return bool(APP_ID.fullmatch(f.read().strip()))
        except OSError:
            return False

    def set_id(self, text):
        t = text.strip()
        if t and not APP_ID.fullmatch(t):
            raise ValueError("That is not an App ID. It has 36 characters, like 01234567-89ab-cdef-0123-456789abcdef")
        os.makedirs(self.data(), exist_ok=True)
        with open(self.data("appid.txt"), "w", encoding="utf-8", newline="") as f:
            f.write(t + "\n" if t else "")

    # ---- the work ----
    def wanted(self):
        return [j for j in self.all if j["kind"] not in ("career", "arcade") or j["kind"] in RIDERS[self.riders]]

    def start(self):
        with self.lock:
            self.still()
            if not self.game:
                raise ValueError("Choose the game's folder first")
            self.look()
            if self.short:
                raise ValueError("%d of the game's files are missing, for example %s. In Steam: Properties, Installed Files, Verify integrity" % (len(self.short), self.short[0]))
            try:
                for d in ("", "game", "tracks", "dirt", "ai", "sound", "sound/music"):
                    os.makedirs(self.data(d), exist_ok=True)
                os.makedirs(self.path("builder-log"), exist_ok=True)
            except OSError as e:
                raise ValueError("Cannot write there: %s" % (e.strerror or e))
            todo = [j for j in self.wanted() if j["to"] not in self.done]
            if todo:
                share = sum(j["weight"] for j in todo) / sum(j["weight"] for j in self.wanted())
                room, need = shutil.disk_usage(self.out).free / 1e9, max(0.5, ROOM[self.riders] * (1 if any(j["kind"] in ("game", "track") for j in todo) else share))
                if room < need:
                    raise ValueError("Not enough room there: about %.0f GB are needed, %.1f GB are free" % (need, room))
            for d, half in (("", r".+\.pack\.new"), ("tracks", r".+\.new"), ("dirt", r".+\.new"), ("ai", r".+\.new"), ("sound", r"\.\d+\.(mp3|raw)|.+\.snd\.\d+")):   # left by a run that was ended
                for n in os.listdir(self.data(d)):
                    if re.fullmatch(half, n):
                        os.remove(os.path.join(self.data(d), n))
            for name, words in (("settings.txt", "\n".join(lines("settings.txt")) + "\n"), ("appid.txt", "")):
                if not os.path.exists(self.data(name)):
                    with open(self.data(name), "w", encoding="utf-8", newline="") as f:
                        f.write(words)
            self.running, self.halt, self.failed, self.said, self.began, self.did = True, False, [], "", time.time(), 0
            self.thread = threading.Thread(target=self.work, args=(todo,), daemon=True)
            self.thread.start()

    def work(self, todo):
        try:
            n = at_once()
            for part in (("game", "base", "sound0"), ("track", "dirt", "sound"), ("career",), ("arcade",)):   # the riders need bodies.pack, the levels' sounds the common ones first
                queue = sorted((j for j in todo if j["kind"] in part), key=lambda j: -j["weight"])
                if part[0] in ("career", "arcade") and queue and "bodies.pack" not in self.done:
                    break

                def go():
                    while not self.halt:
                        with self.lock:
                            if not queue:
                                return
                            j = queue.pop(0)
                        self.one(j)
                hands = [threading.Thread(target=go, daemon=True) for _ in range(n)]
                for h in hands:
                    h.start()
                for h in hands:
                    h.join()
            if self.halt:
                self.said = "Stopped. Start again to go on where it was."
            elif self.failed:
                self.said = "%d steps did not work. Start again to try them once more; what went wrong is in builder-log." % len(self.failed)
            else:
                self.said = "Finished."
        except Exception as e:   # the page has to hear of it
            self.said = "It stopped: %s" % e
        finally:
            self.live.clear()
            self.running = False

    def one(self, j):
        to, kind, what, extra, args = j["to"], j["kind"], j["what"][0], {}, []
        for a in j["what"][1:]:
            if a.startswith("RX_"):
                extra[a.split("=")[0]] = a.split("=")[1]
            else:
                args.append(a)
        name, target = os.path.basename(to), self.data(to)
        env = dict(os.environ, RX_GAME=self.game, RX_FILES=os.path.join(HERE, "files.txt"))
        ff = tool("ffmpeg")
        if ff:
            env["PATH"] = os.path.dirname(ff) + os.pathsep + env.get("PATH", "")
        cwd = self.data("sound") if what == "snd_bake" else self.data()
        part = to + ".new"
        ask = {"slim": [self.game, "game"], "snd_bake": ["."] + args, "record": args[:3] + [part] + args[3:]}.get(what, [part] + args)
        whole = what in ("slim", "snd_bake")   # these name their files themselves
        with self.lock:
            self.live[to] = KINDS[kind] + ": " + os.path.splitext(name)[0]
        ok, tail, began = False, "", time.time()
        for more in range(4 if kind == "career" else 1):   # as when they were first recorded: another race if one did not come to an end
            if "RX_SEED" in extra:
                env.update(extra, RX_SEED=str(int(extra["RX_SEED"]) + more))
            try:
                if whole and what != "slim" and os.path.exists(target):
                    os.remove(target)
                exe = tool(what)
                if not exe:
                    raise OSError(what + " is missing")
                p = subprocess.Popen(([] if WINDOWS else ["nice", "-n", "15"]) + [exe] + ask, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **QUIET)
                said = []
                reader = threading.Thread(target=lambda: said.append(p.stdout.read()), daemon=True)
                reader.start()
                while p.poll() is None:
                    if self.halt:
                        p.kill()
                    time.sleep(0.05)
                reader.join(5)
                tail = (said[0] if said else b"").decode("utf-8", "replace")[-3000:]
                there = self.data(part) if not whole else target
                good = p.returncode == 0 or (kind in ("career", "arcade") and p.returncode == 1)   # 1: nobody finished in time; the recording is still whole
                if not self.halt and good and os.path.exists(there) and (os.path.isdir(there) or os.path.getsize(there)):
                    if not whole:
                        os.replace(there, target)
                    ok = True
                    break
                tail += "\n[ended with %s]" % p.returncode
                if not whole and os.path.exists(there):
                    os.remove(there)
            except OSError as e:
                tail += "\n%s" % e
            if self.halt:
                break
        with self.lock:
            self.live.pop(to, None)
            if ok:
                self.done.add(to)
                self.did += j["weight"]
                with open(self.path("builder-log", "done.txt"), "a", encoding="utf-8") as f:
                    f.write(to + "\n")
                with open(self.path("builder-log", "times.txt"), "a", encoding="utf-8") as f:
                    f.write("%s\t%.1f\n" % (to, time.time() - began))
            elif not self.halt:
                self.failed.append(to)
                with open(self.path("builder-log", "problems.txt"), "a", encoding="utf-8") as f:
                    f.write("=== %s (%s)\n%s\n" % (to, " ".join(j["what"]), tail))

    def stop(self):
        self.halt = True

    def state(self):
        with self.lock:
            want = self.wanted()
            total, have = sum(j["weight"] for j in want), sum(j["weight"] for j in want if j["to"] in self.done)
            kinds = {}
            for j in want:
                k = kinds.setdefault(KINDS[j["kind"]], [0, 0])
                k[0] += j["to"] in self.done
                k[1] += 1
            spent, left = time.time() - self.began if self.running else 0, None
            if self.running and spent > 45 and self.did > 60:
                left = int((total - have) * spent / self.did)
            return {"game": self.game, "short": len(self.short), "example": self.short[0] if self.short else "", "out": self.out, "riders": self.riders, "running": self.running, "stopping": self.running and self.halt, "said": self.said, "failed": len(self.failed),
                    "share": have / total, "left": left, "kinds": [[k, v[0], v[1]] for k, v in kinds.items()], "live": sorted(self.live.values()), "ready": have == total, "id": self.has_id(), "need": "" if tool("ffmpeg") else "ffmpeg is missing. On a Mac: brew install ffmpeg"}


def show(path):
    subprocess.Popen(["open", path]) if MAC else os.startfile(path) if WINDOWS else subprocess.Popen(["xdg-open", path])


def page(b, port):
    key = secrets.token_urlsafe(18)
    hosts = {"127.0.0.1:%d" % port, "localhost:%d" % port}

    class Page(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def out(self, code, body, kind="application/json"):
            body = body if isinstance(body, bytes) else body.encode()
            self.send_response(code)
            for k, v in (("Content-Type", kind + "; charset=utf-8"), ("Content-Length", str(len(body))), ("Cache-Control", "no-store"), ("X-Frame-Options", "DENY"), ("Referrer-Policy", "no-referrer")):
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.headers.get("Host") not in hosts:
                return self.out(403, "{}")
            if self.path == "/":
                with open(os.path.join(HERE, "page.html"), encoding="utf-8") as f:
                    return self.out(200, f.read().replace("%KEY%", key), "text/html")
            if self.path == "/state" and self.headers.get("X-Key") == key:
                return self.out(200, json.dumps(b.state()))
            self.out(404, "{}")

        def do_POST(self):
            if self.headers.get("Host") not in hosts or self.headers.get("X-Key") != key:
                return self.out(403, "{}")
            try:
                n = int(self.headers.get("Content-Length", 0))
                if n > 65536:
                    raise ValueError("Too long")
                q = json.loads(self.rfile.read(n) or b"{}")
                if self.path == "/game":
                    w = q.get("path") or pick_folder("Choose the folder MX vs ATV Reflex")
                    w and b.set_game(str(w))
                elif self.path == "/out":
                    w = q.get("path") or pick_folder("Choose where the data files go")
                    w and b.set_out(str(w))
                elif self.path == "/riders":
                    b.set_riders(q.get("riders"))
                elif self.path == "/id":
                    b.set_id(str(q.get("id", "")))
                elif self.path == "/start":
                    b.start()
                elif self.path == "/stop":
                    b.stop()
                elif self.path == "/show":
                    show(b.data() if os.path.isdir(b.data()) else b.out)
                elif self.path == "/quit":
                    b.stop()
                    threading.Timer(0.3, self.server.shutdown).start()   # after the answer
                else:
                    return self.out(404, "{}")
                self.out(200, "{}")
            except (ValueError, OSError) as e:
                self.out(400, json.dumps({"error": str(e)}))

    class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
        daemon_threads = True
        allow_reuse_address = not WINDOWS   # there it would let a second one in
    return Server(("127.0.0.1", port), Page)


def main():
    home = os.path.join(os.environ.get("APPDATA") or os.path.expanduser("~"), "Reflex Data Builder") if WINDOWS else os.path.expanduser("~/Library/Application Support/Reflex Data Builder" if MAC else "~/.config/reflex-data-builder")
    p = argparse.ArgumentParser(description="Makes the Vita port's data files from your own copy of MX vs. ATV Reflex")
    p.add_argument("--home", default=home, help=argparse.SUPPRESS)
    p.add_argument("--game", help="the game's folder")
    p.add_argument("--out", help="where the data files go")
    p.add_argument("--riders", choices=list(RIDERS))
    p.add_argument("--go", action="store_true", help="make them now, without the page")
    p.add_argument("--page", type=int, default=47812, help="the page's port")
    p.add_argument("--no-browser", action="store_true")
    a = p.parse_args()
    where = "http://127.0.0.1:%d/" % a.page
    if not a.go:
        try:   # started twice: the one that runs shows its page
            with urllib.request.urlopen(where, timeout=3) as r:
                if b"<title>Reflex Data Builder</title>" in r.read():
                    a.no_browser or webbrowser.open(where)
                    return
        except OSError:
            pass
    b = Builder(a.home)
    try:
        a.game and b.set_game(a.game)
        a.out and b.set_out(a.out)
        a.riders and b.set_riders(a.riders)
        if a.go:
            b.start()
            while b.running:
                s = b.state()
                print("\r%3d%%  %s        " % (100 * s["share"], (s["live"] or [""])[0][:60]), end="", flush=True)
                time.sleep(1)
            sys.exit("\n" + b.said if b.failed else print("\n" + b.said))
        web = page(b, a.page)
    except (ValueError, OSError) as e:
        sys.exit(str(e))
    print("Reflex Data Builder is at %s  Ctrl+C ends it." % where, flush=True)
    if not a.no_browser:
        webbrowser.open(where)
    try:
        web.serve_forever()
    except KeyboardInterrupt:
        pass
    b.stop()
    if b.thread:
        b.thread.join(10)


if __name__ == "__main__":
    main()
