#!/usr/bin/env python3
"""Reflex Data Builder: makes the PS Vita port's data files from someone's own copy of MX vs. ATV Reflex (PC).

  python3 app.py                                   the app: a page in the browser
  python3 app.py --game FOLDER --out FOLDER --go   without the page
The game's folder is only read. Nothing here connects to the internet: the page is served to this computer alone."""
import argparse, http.client, http.server, itertools, json, os, queue, re, secrets, shutil, socketserver, subprocess, sys, tempfile, threading, time, urllib.error, urllib.request, uuid, webbrowser

HERE = getattr(sys, "_MEIPASS", None) or os.path.dirname(os.path.abspath(__file__))
PACKED = getattr(sys, "frozen", False) or os.path.isfile(os.path.join(HERE, "python.exe"))   # the second: win/python.py
WINDOWS, MAC = os.name == "nt", sys.platform == "darwin"
QUIET = {"creationflags": 0x08000000 | 0x00004000} if WINDOWS else {}   # no window, below normal priority
SLOW = {"game": 1, "base": 5, "track": 10, "dirt": 15, "sound0": 1, "sound": 7, "career": 1.6, "arcade": 3}   # jobs.txt has the seconds a Mac took; how many times that a PC does, with a step on every thread
RIDERS = {"all": ("career", "arcade"), "career": ("career",), "none": ()}
KINDS = {"game": "Game files", "base": "Menus and bikes", "track": "Tracks", "dirt": "Sharp dirt", "sound0": "Sounds", "sound": "Sounds", "career": "Career riders", "arcade": "Arcade riders"}
ROOM = {"none": 5.6, "career": 7.6, "all": 9.6}   # GB, with some to spare
FIRST = {"sound": "sound/common.dat", "career": "bodies.pack", "arcade": "bodies.pack"}   # what has to be there before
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
        out.append({"kind": kind, "weight": int(weight) * (SLOW[kind] if WINDOWS else 1), "to": to, "what": what.split()})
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
    """How many steps, by the processor and the memory. They run below normal priority, so the computer stays usable."""
    if WINDOWS:   # a step takes 1.2 GB at the most, and two threads of a core do more than one
        cpu = os.cpu_count() or 2
        return max(1, min(cpu - max(1, cpu // 8), int((memory() - 3) / 1.2), 24))
    return max(1, min((os.cpu_count() or 2) // 2, int(memory() / 3), 8))


class Leash:
    """Windows: a program and all it starts, to be ended together; they also end when this one does, however that came about."""
    def __init__(self, p):
        self.p, self.job = p, None
        if WINDOWS:
            import ctypes
            from ctypes import wintypes as w
            k = self.k = ctypes.WinDLL("kernel32")
            k.CreateJobObjectW.restype, k.CreateJobObjectW.argtypes = w.HANDLE, [ctypes.c_void_p, w.LPCWSTR]
            k.SetInformationJobObject.argtypes, k.AssignProcessToJobObject.argtypes, k.TerminateJobObject.argtypes, k.CloseHandle.argtypes = [w.HANDLE, ctypes.c_int, ctypes.c_void_p, w.DWORD], [w.HANDLE, w.HANDLE], [w.HANDLE, w.UINT], [w.HANDLE]
            limits = (ctypes.c_ulonglong * 18)()   # JOBOBJECT_EXTENDED_LIMIT_INFORMATION
            ctypes.cast(ctypes.byref(limits, 16), ctypes.POINTER(w.DWORD))[0] = 0x2000   # KILL_ON_JOB_CLOSE
            self.job = k.CreateJobObjectW(None, None)
            if self.job:
                k.SetInformationJobObject(self.job, 9, limits, ctypes.sizeof(limits))
                k.AssignProcessToJobObject(self.job, w.HANDLE(int(p._handle)))
            try:   # full speed although it has no window: Windows 11 would keep it to the slow cores
                k.SetProcessInformation(w.HANDLE(int(p._handle)), 4, (w.DWORD * 3)(1, 1, 0), 12)
            except AttributeError:
                pass

    def kill(self):
        self.k.TerminateJobObject(self.job, 1) if self.job else self.p.kill()

    def done(self):
        if self.job:
            self.k.CloseHandle(self.job)
            self.job = None


def sweep():
    """Windows: the temporary files of a run that was cut off; they can be large. The file that a running one holds open cannot be removed."""
    top = tempfile.gettempdir()
    for n in os.listdir(top) if WINDOWS else ():
        if n.startswith("reflex-data-"):
            try:
                os.remove(os.path.join(top, n, "in-use"))
            except OSError:
                continue
            shutil.rmtree(os.path.join(top, n), ignore_errors=True)


def awake(on):
    """Windows: no sleep while it works."""
    if WINDOWS:
        import ctypes
        ctypes.windll.kernel32.SetThreadExecutionState(0x80000001 if on else 0x80000000)


def saving():
    """Windows: words about a setting that makes everything here take about twice as long, or nothing."""
    if not WINDOWS:
        return ""
    import ctypes
    try:
        b = (ctypes.c_ubyte * 12)()
        if ctypes.windll.kernel32.GetSystemPowerStatus(b) and b[0] == 0:
            return "This computer runs on its battery. Plug it in: it works faster then, and this takes long."
        p = ctypes.c_void_p()
        if ctypes.windll.powrprof.PowerGetActiveScheme(None, ctypes.byref(p)) == 0 and p:
            plan = ctypes.string_at(p, 16)
            ctypes.windll.kernel32.LocalFree(p)
            if plan == uuid.UUID("a1841308-3541-4fab-bc81-f71556f20b4a").bytes_le:
                return "Windows is set to save power, and works slowly. Control Panel, Power Options, Balanced makes this faster."
    except (OSError, AttributeError):
        pass
    return ""


def place(need):
    """Where the data files go if nobody says: the documents, or the disk with the most room if they do not fit there."""
    d = os.path.join(os.path.expanduser("~"), "Documents", "Reflex Vita data")
    if WINDOWS:
        import ctypes
        try:
            if shutil.disk_usage(os.path.expanduser("~")).free / 1e9 < need + 5:
                k = ctypes.windll.kernel32
                roots = [c + ":\\" for i, c in enumerate("ABCDEFGHIJKLMNOPQRSTUVWXYZ") if k.GetLogicalDrives() >> i & 1]
                roots = [r for r in roots if k.GetDriveTypeW(ctypes.c_wchar_p(r)) in (2, 3)]   # disks in it, and on it
                room = []
                for r in roots:
                    try:
                        room.append((shutil.disk_usage(r).free, r))
                    except OSError:
                        pass
                if room and max(room)[0] / 1e9 > need:
                    return max(room)[1] + "Reflex Vita data"
        except OSError:
            pass
    return d


class Builder:
    def __init__(self, home):
        self.home = home
        os.makedirs(home, exist_ok=True)
        self.lock = threading.RLock()
        self.game, self.out, self.riders, self.running, self.said, self.failed, self.live = find_game() or "", place(ROOM["all"]), "all", False, "", [], {}
        self.all, self.halt, self.began, self.did, self.thread, self.short, self.tmp = jobs(), False, 0, 0, None, [], None
        self.away, self.waiting, self.moves, self.mover, self.card, self.sent, self.took, self.made, self.full, self.turn = 0, 0, None, None, threading.Lock(), 0, 0.0, set(), "", itertools.count(1)
        self.since = {}   # when the running steps began   # made: finished, but not yet carried to their place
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
            for d, half in (("", r".+\.pack\.new"), ("tracks", r".+\.new"), ("dirt", r".+\.new"), ("ai", r".+\.new"), ("sound", r"\.\d+\.(mp3|raw)|.+\.snd\.\d+|.+\.new"), ("sound/music", r".+\.new")):   # left by a run that was ended
                for n in os.listdir(self.data(d)):
                    if re.fullmatch(half, n):
                        try:
                            os.remove(os.path.join(self.data(d), n))
                        except OSError:   # in use by another program: it is written anew or stays
                            pass
            for name, words in (("settings.txt", "\n".join(lines("settings.txt")) + "\n"), ("appid.txt", "")):
                if not os.path.exists(self.data(name)):
                    with open(self.data(name), "w", encoding="utf-8", newline="") as f:
                        f.write(words)
            self.running, self.halt, self.failed, self.said, self.began, self.did, self.full = True, False, [], "", time.time(), 0, ""
            self.made.clear()
            self.thread = threading.Thread(target=self.work, args=(todo,), daemon=True)
            self.thread.start()

    def work(self, todo):
        mine = None
        try:
            awake(True)
            sweep()
            self.tmp = tempfile.mkdtemp(prefix="reflex-data-")
            mine = open(os.path.join(self.tmp, "in-use"), "w")
            order = [("game", "base", "sound0"), ("track", "dirt", "sound"), ("career",), ("arcade",)]
            todo = sorted(todo, key=lambda j: ([j["kind"] in part for part in order].index(True), -j["weight"]))
            n, busy, large = at_once(), [0], [0]
            self.aside(True)

            def go():
                while not self.halt:
                    with self.lock:
                        full = self.away and self.waiting + 80e6 * (large[0] + 1) > self.away   # the disk is behind: riders are ridden meanwhile, their files are small
                        j = next((j for j in todo if (FIRST.get(j["kind"], "") in self.done or j["kind"] not in FIRST) and not (full and j["kind"] not in ("career", "arcade", "game"))), None)
                        big = j and j["kind"] not in ("career", "arcade", "game")
                        if j:
                            todo.remove(j)
                            busy[0] += 1
                            large[0] += big
                            threads = max(1, min(8, (os.cpu_count() or 2) // min(n, busy[0] + len(todo))))   # the last ones have the processor to themselves
                            if j["kind"] in ("base", "sound0"):   # the longest ones, and what others wait for
                                threads = max(threads, min(8, (os.cpu_count() or 2) // 4))
                        elif not todo or not (busy[0] or self.waiting):   # nothing left, or what the rest needs did not work
                            return
                    if not j:
                        time.sleep(0.1)
                        continue
                    try:
                        self.one(j, threads)
                    finally:
                        with self.lock:
                            busy[0] -= 1
                            large[0] -= big
            hands = [threading.Thread(target=go, daemon=True) for _ in range(n)]
            for h in hands:
                h.start()
            for h in hands:
                h.join()
            self.aside(False)
            if self.halt:
                self.said = "Stopped. Start again to go on where it was."
            elif self.failed and self.full:
                self.said = "The disk is full (%s). Make room there%s, then start again: it goes on where it was." % (os.path.splitdrive(self.full)[0] or self.full, " or choose another folder" if self.full == self.out else "")
            elif self.failed:
                self.said = "%s did not work. Start again to try once more; what went wrong is in builder-log." % ("One step" if len(self.failed) == 1 else "%d steps" % len(self.failed))
            else:
                self.said = "Finished."
        except Exception as e:   # the page has to hear of it
            self.said = "It stopped: %s" % e
        finally:
            awake(False)
            if self.mover:   # only after an error here
                self.halt = True
                self.aside(False)
            self.live.clear()
            self.since.clear()
            self.made.clear()
            if mine:
                mine.close()
                shutil.rmtree(self.tmp, ignore_errors=True)
            self.running = False

    def aside(self, on):
        """Windows: if the data goes to another disk than the temporary files, the steps write to those, and one thread carries them over: a card or a stick
        takes a tenth of its speed from a dozen programs that write at once. self.away: how many bytes may lie there; 0: the steps write to where the data goes."""
        if not on:
            if self.mover:
                self.moves.put((9, 0, None))
                self.mover.join()
            self.mover, self.away = None, 0
            return
        self.waiting, self.moves, self.mover, self.away, self.sent, self.took = 0, queue.PriorityQueue(), None, 0, 0, 0.0
        if WINDOWS and os.stat(self.tmp).st_dev != os.stat(self.out).st_dev:
            room = shutil.disk_usage(self.tmp).free - 1e9
            if room > 5e8:
                self.away, self.mover = min(room, 6e9), threading.Thread(target=self.carry, daemon=True)
                self.mover.start()

    def carry(self):
        room = memoryview(bytearray(4 << 20))
        while True:
            _, _, move = self.moves.get()
            if not move:
                return
            j, base, size, began = move
            wrong = ""
            try:
                with self.card:
                    t = time.time()
                    with self.lock:
                        self.live["-"] = "Writing " + os.path.basename(j["to"])
                    for d, _, names in os.walk(base):
                        for n in names:
                            here, there = os.path.join(d, n), self.data(os.path.relpath(os.path.join(d, n), base).replace(os.sep, "/"))
                            if self.halt or (re.search(r"-[0-9a-f]{4}\.snd$", n) and os.path.exists(there) and os.path.getsize(there) == os.path.getsize(here)):   # its name holds a sum of its contents
                                continue
                            with open(here, "rb") as a, open(there + ".new", "wb", buffering=0) as b:
                                while not self.halt:
                                    got = a.readinto(room)
                                    if not got:
                                        break
                                    if b.write(room[:got]) != got:
                                        raise OSError("The disk is full")
                                os.fsync(b.fileno())
                            if not self.halt:
                                os.replace(there + ".new", there)
                    self.sent, self.took = self.sent + size, self.took + time.time() - t
            except Exception as e:   # whatever it is: this thread has to go on, or all wait for it
                wrong = str(e)
            shutil.rmtree(base, ignore_errors=True)
            with self.lock:
                self.live.pop("-", None)
                if not self.halt:
                    self.over(j, not wrong, wrong, began)
                self.waiting -= size

    def over(self, j, ok, tail, took):
        """A step is at its end: noted, so that it is not done again, or as one that failed."""
        with self.lock:
            to = j["to"]
            self.made.discard(to)
            if ok:
                self.done.add(to)
                with open(self.path("builder-log", "done.txt"), "a", encoding="utf-8") as f:
                    f.write(to + "\n")
                with open(self.path("builder-log", "times.txt"), "a", encoding="utf-8") as f:
                    f.write("%s\t%.1f\n" % (to, took))
            else:
                self.failed.append(to)
                self.full = next((d for d in (self.out, self.tmp) if shutil.disk_usage(d).free < 100e6), self.full)
                with open(self.path("builder-log", "problems.txt"), "a", encoding="utf-8") as f:
                    f.write("=== %s (%s)\n%s\n" % (to, " ".join(j["what"]), tail))

    def one(self, j, threads=0):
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
        if threads and "RX_THREADS" not in env:
            env["RX_THREADS"] = str(threads)
        env["TMPDIR"] = env["TEMP"] = env["TMP"] = self.tmp   # not where the data goes: that may be a slow card
        cwd = self.data("sound") if what == "snd_bake" else self.data()
        part = to + ".new"
        base = os.path.join(self.tmp, "%d" % threading.get_ident()) if self.away and what != "slim" else ""   # written there first
        if base:
            shutil.rmtree(base, ignore_errors=True)
            os.makedirs(os.path.join(base, "sound", "music") if what == "snd_bake" else os.path.dirname(os.path.join(base, *to.split("/"))))
            target = part = os.path.join(base, *to.split("/"))
            cwd = os.path.join(base, "sound") if what == "snd_bake" else cwd
        ask = {"slim": [self.game, "game"], "snd_bake": ["."] + args, "record": args[:3] + [part] + args[3:]}.get(what, [part] + args)
        whole = what in ("slim", "snd_bake")   # these name their files themselves
        with self.lock:
            self.live[to], self.since[to] = KINDS[kind] + ": " + os.path.splitext(name)[0], time.time()
        ok, tail, began = False, "", time.time()
        for more in range(4 if kind == "career" else 1):   # as when they were first recorded: another race if one did not come to an end
            if "RX_SEED" in extra:
                env.update(extra, RX_SEED=str(int(extra["RX_SEED"]) + more))
            alone = what == "slim" and bool(self.away)   # too much to lie in between: straight to its place, one file after another, while the writer waits
            alone and self.card.acquire()
            try:
                if whole and what != "slim" and os.path.exists(target):
                    os.remove(target)
                exe = tool(what)
                if not exe:
                    raise OSError(what + " is missing")
                if alone:
                    env["RX_THREADS"] = "1"
                quiet = {"creationflags": 0x08000000} if WINDOWS and what == "slim" else QUIET   # it copies more than it reckons and others wait for the disk: not behind them
                p = subprocess.Popen(([] if WINDOWS else ["nice", "-n", "15"]) + [exe] + ask, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **quiet)
                leash, said = Leash(p), []
                reader = threading.Thread(target=lambda: said.append(p.stdout.read()), daemon=True)
                reader.start()
                while p.poll() is None:
                    if self.halt:
                        leash.kill()
                    time.sleep(0.05)
                reader.join(5)
                leash.done()
                tail = (said[0] if said else b"").decode("utf-8", "replace")[-3000:]
                there = target if whole or base else self.data(part)
                good = p.returncode == 0 or (kind in ("career", "arcade") and p.returncode == 1)   # 1: nobody finished in time; the recording is still whole
                if not self.halt and good and os.path.exists(there) and (os.path.isdir(there) or os.path.getsize(there)):
                    if not whole and not base:
                        os.replace(there, target)
                    ok = True
                    break
                tail += "\n[ended with %s]" % p.returncode
                if not whole and os.path.exists(there):
                    os.remove(there)
            except OSError as e:
                tail += "\n%s" % e
            finally:
                alone and self.card.release()
            if self.halt:
                break
        with self.lock:
            self.live.pop(to, None)
            self.since.pop(to, None)
            if ok and base and not self.halt:
                now = base + "-%d" % next(self.turn)   # this hand's next step has the folder's name again
                os.rename(base, now)
                size = sum(os.path.getsize(os.path.join(d, n)) for d, _, names in os.walk(now) for n in names)
                self.waiting += size
                self.made.add(to)
                self.did += j["weight"]
                self.moves.put((0 if to in FIRST.values() else 1, next(self.turn), (j, now, size, time.time() - began)))
            elif not self.halt or (ok and not base):
                self.did += j["weight"] if ok else 0
                self.over(j, ok, tail, time.time() - began)

    def stop(self):
        self.halt = True

    def tip(self):
        if time.time() > getattr(self, "asked", 0) + 10:
            self.asked, self.words = time.time(), saving()
        return self.words

    def state(self):
        with self.lock:
            want = self.wanted()
            total, have = sum(j["weight"] for j in want), sum(j["weight"] for j in want if j["to"] in self.done or j["to"] in self.made)
            ready, kinds = all(j["to"] in self.done for j in want), {}
            for j in want:
                k = kinds.setdefault(KINDS[j["kind"]], [0, 0])
                k[0] += j["to"] in self.done or j["to"] in self.made
                k[1] += 1
            spent, left = time.time() - self.began if self.running else 0, None
            part = sum(min(0.9 * j["weight"], time.time() - self.since[j["to"]]) for j in want if j["to"] in self.since)   # the running ones, as far as they may be
            have += part
            if self.running and spent > 45 and self.did + part > 60:
                left = int(max((total - have) * spent / (self.did + part), self.waiting * self.took / self.sent if self.sent else 0))   # reckoning and writing go on side by side
            return {"game": self.game, "short": len(self.short), "example": self.short[0] if self.short else "", "out": self.out, "riders": self.riders, "running": self.running, "stopping": self.running and self.halt, "said": self.said, "failed": len(self.failed),
                    "share": 1.0 if ready else min(have / total, 0.99), "left": left, "kinds": [[k, v[0], v[1]] for k, v in kinds.items()], "live": sorted(self.live.values()), "ready": ready, "id": self.has_id(), "tip": self.tip(), "need": "" if tool("ffmpeg") else "ffmpeg is missing. On a Mac: brew install ffmpeg"}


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


def beside(b, web, where):
    """What the small window of win/start.c shows; and it says when to end."""
    def hear():
        while sys.stdin.readline().strip() not in ("", "quit"):
            pass
        b.stop()
        web.shutdown()
    threading.Thread(target=hear, daemon=True).start()
    print("at " + where, flush=True)
    last = None
    while True:
        s = b.state()
        words = "%d%% done%s\n" % (100 * s["share"], ", %s left" % about(s["left"]) if s["left"] else "") + ", ".join(s["live"][:2]) if s["running"] else s["said"]
        now = "work %d %d %d %s" % (s["running"], 1000 * s["share"] if s["running"] else 0, s["ready"], words.replace("\n", "  "))
        if words and now != last:
            print(now, flush=True)
            last = now
        time.sleep(1)


def about(s):
    return "about a minute" if s < 90 else "about %d minutes" % round(s / 60) if s < 5400 else "about %.1f hours" % (s / 3600)


def main():
    home = os.path.join(os.environ.get("APPDATA") or os.path.expanduser("~"), "Reflex Data Builder") if WINDOWS else os.path.expanduser("~/Library/Application Support/Reflex Data Builder" if MAC else "~/.config/reflex-data-builder")
    p = argparse.ArgumentParser(prog="reflex-data-builder" if PACKED and WINDOWS else None, description="Makes the Vita port's data files from your own copy of MX vs. ATV Reflex")
    p.add_argument("--home", default=home, help=argparse.SUPPRESS)
    p.add_argument("--game", help="the game's folder")
    p.add_argument("--out", help="where the data files go")
    p.add_argument("--riders", choices=list(RIDERS))
    p.add_argument("--go", action="store_true", help="make them now, without the page")
    p.add_argument("--page", type=int, default=47812, help="the page's port")
    p.add_argument("--no-browser", action="store_true")
    p.add_argument("--window", action="store_true", help=argparse.SUPPRESS)   # started by win/start.c, which shows what is printed
    a = p.parse_args()
    ports = [a.page + i for i in range(10)]
    if not a.go:
        for port in ports:   # started twice: the one that runs shows its page
            where = "http://127.0.0.1:%d/" % port
            try:
                with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(where, timeout=3) as r:
                    if b"<title>Reflex Data Builder</title>" in r.read():
                        a.no_browser or webbrowser.open(where)
                        return
            except urllib.error.HTTPError:
                continue   # someone else's
            except (OSError, http.client.HTTPException) as e:
                if not isinstance(getattr(e, "reason", None), ConnectionRefusedError):
                    continue
            break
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
        for port in ports:
            try:
                web = page(b, port)
                break
            except OSError as e:   # another program has it, or Windows keeps it for itself
                if port == ports[-1]:
                    raise OSError("None of the ports %d to %d is free for the page (%s)" % (ports[0], port, e.strerror or e))
        where = "http://127.0.0.1:%d/" % port
    except (ValueError, OSError) as e:
        sys.exit(str(e))
    if a.window:
        threading.Thread(target=beside, args=(b, web, where), daemon=True).start()
    else:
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
