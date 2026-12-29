#!/usr/bin/env python3
"""Reflex Replays: takes the replays a Vita sends over the local network and makes mp4 films of them.

  python3 app.py                       the app: a page in the browser, and the place the Vita sends to
  python3 app.py --make FILE.rpl       one film, without the page
Only Python's own library, ffmpeg, and build/render (build.sh). Nothing here ever connects to the internet: the page is served to this computer alone,
and a replay is taken only from an address of the local network."""
import argparse, http.client, http.server, ipaddress, json, os, re, secrets, shutil, socket, socketserver, struct, subprocess, sys, tempfile, threading, time, urllib.error, urllib.request, webbrowser, zlib

HERE = getattr(sys, "_MEIPASS", None) or os.path.dirname(os.path.abspath(__file__))
PACKED = getattr(sys, "frozen", False) or os.path.isfile(os.path.join(HERE, "python.exe"))   # as an .exe or .app (pack-win.sh, pack-mac.sh)
PORT = 47810          # UDP: "who is there?"; the replays come by TCP to the same number
MOST = 9 << 20        # no replay is larger
HEAD = struct.Struct("<9I9i64s64s24s64s16s")   # app/replay.h, replay_head
MAGIC, WINDOWS, MAC = 0x32505252, os.name == "nt", sys.platform == "darwin"
CAMERAS = ["As ridden", "Visual", "Gameplay", "User", "First person"]
SIZES = {"1920x1088": "Large (1920 x 1088)", "960x544": "As on the Vita (960 x 544)", "3840x2176": "Very large (3840 x 2176)"}
CHOICES = {"size": "1920x1088", "camera": 0, "hud": True, "sound": True, "auto": True}
QUIET = {"creationflags": 0x08000000 | 0x00004000} if WINDOWS else {}   # no window, below normal priority


def text(b):
    return b.split(b"\0")[0].decode("ascii", "replace")


def head(data):
    """What a replay says of itself, or ValueError."""
    if len(data) < HEAD.size or len(data) > MOST:
        raise ValueError("This is not a replay")
    v = HEAD.unpack_from(data)
    if v[0] != MAGIC:
        raise ValueError("This is not a replay")
    if v[8] != len(data) - HEAD.size:
        raise ValueError("The replay is not complete")
    return {"build": v[1], "steps": v[4], "place": v[11], "of": v[12], "date": "%04d-%02d-%02d %02d.%02d" % v[13:18], "title": text(v[18]), "where": text(v[19]), "activity": text(v[20]), "level": text(v[21]), "result": text(v[22])}


def tool(name):
    for d in [os.path.join(HERE, "build"), os.path.join(HERE, "build", "win"), HERE] if name == "render" else [HERE, None, "/opt/homebrew/bin", "/usr/local/bin"]:
        p = shutil.which(name, path=d) if d else shutil.which(name)
        if p:
            return p
    return None


def game_files(folder):
    """The folder with the game's files in or a little below the one that was named, or None."""
    for below in ("", "reflex", "data/reflex", "ux0_data/reflex", "ux0_data", "ux0/data/reflex"):
        d = os.path.join(folder, *below.split("/")) if below else folder
        if os.path.exists(os.path.join(d, "ui.pack")) and os.path.isdir(os.path.join(d, "game")):
            return os.path.abspath(d)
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


def is_local(address):
    try:
        a = ipaddress.ip_address(address)
        return a.is_private or a.is_loopback or a.is_link_local
    except ValueError:
        return False


class Failed(Exception):
    pass


class Leash:
    """Windows: a program that ends when this one does, however that came about."""
    def __init__(self, p):
        self.p, self.job = p, None
        if WINDOWS:
            import ctypes
            from ctypes import wintypes as w
            k = self.k = ctypes.WinDLL("kernel32")
            k.CreateJobObjectW.restype, k.CreateJobObjectW.argtypes = w.HANDLE, [ctypes.c_void_p, w.LPCWSTR]
            k.SetInformationJobObject.argtypes, k.AssignProcessToJobObject.argtypes, k.CloseHandle.argtypes = [w.HANDLE, ctypes.c_int, ctypes.c_void_p, w.DWORD], [w.HANDLE, w.HANDLE], [w.HANDLE]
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

    def done(self):
        """It has ended or is made to, and lets go of its files."""
        if self.p.poll() is None:
            self.p.kill()
        self.p.wait()
        if self.job:
            self.k.CloseHandle(self.job)
            self.job = None


def awake(on):
    """Windows: no sleep while a film is made."""
    if WINDOWS:
        import ctypes
        ctypes.windll.kernel32.SetThreadExecutionState(0x80000001 if on else 0x80000000)


def videos():
    """Where films go if nobody says."""
    d = os.path.join(os.path.expanduser("~"), "Movies" if MAC else "Videos", "Reflex Replays")
    if WINDOWS and not os.path.isdir(os.path.join(d, "replays")):   # the user's Videos can be anywhere
        import ctypes
        try:
            at, kind = ctypes.c_wchar_p(), (ctypes.c_ubyte * 16)(0x1D, 0x9B, 0x98, 0x18, 0xB5, 0x99, 0x5B, 0x45, 0x84, 0x1C, 0xAB, 0x7C, 0x74, 0xE4, 0xDD, 0xFC)   # FOLDERID_Videos
            if ctypes.windll.shell32.SHGetKnownFolderPath(kind, 0, None, ctypes.byref(at)) == 0 and at.value:
                d = os.path.join(at.value, "Reflex Replays")
        except (OSError, AttributeError):
            pass
    return d


SOFT = ["-c:v", "libx264", "-preset", "veryfast", "-crf", "22"]
FAST = ["-c:v", "h264_nvenc", "-preset", "p4", "-tune", "hq", "-rc", "vbr", "-cq", "29", "-b:v", "0", "-bf", "2"]   # as large and as good as SOFT, in two thirds of the time
_coder = []


def coder():
    """How ffmpeg packs the pictures: on Windows an NVIDIA chip does it where there is one that can, tried out once."""
    if not _coder:
        ok = False
        if WINDOWS:
            try:
                ok = not subprocess.run([tool("ffmpeg"), "-v", "error", "-f", "lavfi", "-i", "color=black:s=960x544:r=60", "-frames:v", "3", "-pix_fmt", "nv12"] + FAST + ["-f", "null", "-"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=20, **QUIET).returncode
            except (OSError, subprocess.SubprocessError):
                pass
        _coder.append(FAST if ok else SOFT)
    return _coder[0]


def at_once():
    """How many races are ridden side by side: each takes a thread and 0.6 GB for a few seconds."""
    many, room = (os.cpu_count() or 2) * 5 // 8, 8.0
    if WINDOWS:
        import ctypes

        class M(ctypes.Structure):
            _fields_ = [("n", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [(k, ctypes.c_ulonglong) for k in ("all", "free", "pages", "pages_free", "own", "own_free", "more")]
        m = M()
        m.n = ctypes.sizeof(M)
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)):
            room = min(m.free, m.pages_free) / 1e9
    return max(1, min(many, int((room - 1) / 0.6), 12))


def find(packs, replay, stop=lambda: False, tell=lambda share, what: None):
    """What else the drawing program has to be told for this replay, or None if the race does not come out the same with anything.
    How many random numbers the revs at the start line took is not in the replay (render.c, drawn). One more or less, and all that follow are others: the bike on its springs shows it at once, or not before it falls much later. So the
    race is ridden without drawing, again and again: as if the Vita's sound was off, or with some numbers more or less, after the last place that fits while it stands there, or else from the moment the race begins, until every place that was kept fits."""
    from concurrent.futures import ThreadPoolExecutor
    end, many, tried = time.monotonic() + 120, at_once(), []

    def ride(more):   # the first step that differs, and the one the race began at (0: it had not); None: every place fits
        if stop() or time.monotonic() > end:
            return 0, 0
        tried.append(more)
        if len(tried) > 2:
            tell(0, "Matching the start of the race, try %d" % len(tried))
        p = subprocess.Popen([tool("render"), packs, replay, "--dry"] + more, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, **QUIET)
        held = Leash(p)
        r = p.communicate()[1].decode("utf-8", "replace")
        held.done()
        wrong = re.search(r"^@wrong (\d+) (\d+)", r, re.M)
        return (int(wrong[1]), int(wrong[2])) if wrong else (None if "\n@done " in r else 0, 0)

    def words(draws):
        return ["--draw", ",".join("%d:%d" % d for d in draws)]

    def search(draws, far, began):   # with these it is the same up to `far`
        last = draws[-1][0] if draws else 0
        if began:   # after the last rev, but well before the gate drops: what the numbers do in between counts later on
            tries = [(at, n) for some in ((1, 2), (3, 4), (5, 6)) for at in (began - 200, began - 320, began - 80, began) for k in some for n in (k, -k)]
        else:
            tries = [(at, n) for at in (far - 65, far - 97, far - 33, far - 129) for k in range(1, 9) for n in (k, -k)]
        tries = [draws + [t] for t in tries if t[0] > last and len(draws) < 6]
        for i in range(0, len(tries), many):
            further = []
            for t, (f, b) in zip(tries[i:i + many], pool.map(lambda t: ride(words(t)), tries[i:i + many])):
                if f is None:
                    return words(t)
                if f > far and not began:   # one that has begun fits to its end, or is not the one
                    further.append((f, b, t))
            for f, b, t in sorted(further, reverse=True):
                found = search(t, f, b)
                if found:
                    return found
        return None

    with ThreadPoolExecutor(many) as pool:
        far, began = ride([])
        if far is None:
            return []
        return ["--mute"] if ride(["--mute"])[0] is None else search([], far, began) if far else None


def make(packs, replay, film, choice, tell=lambda share, what: None, stop=lambda: False, start=None):
    """The film of a replay, and what find() said (start: that, from an earlier time). The race is ridden again by the game's own core, which compares the bike's place with the recorded one as it goes: a race that turns out
    differently gives no film."""
    render, ffmpeg = tool("render"), tool("ffmpeg")
    if not render:
        raise Failed("The drawing program is missing: run build.sh first" if not PACKED else "The drawing program is gone. An antivirus program may have taken it away")
    if not ffmpeg:
        raise Failed("ffmpeg is missing (on a Mac: brew install ffmpeg)")
    if not packs:
        raise Failed("Choose the folder with the game's files first")
    try:
        os.makedirs(os.path.dirname(os.path.abspath(film)), exist_ok=True)
    except OSError as e:
        raise Failed("The folder for the films cannot be used: %s (%s)" % (os.path.dirname(film), e.strerror or e))
    if start is None:
        tell(0, "Riding the race")
        start = find(packs, replay, stop, tell)
        if stop():
            raise Failed("Stopped")
    size = choice["size"] if choice["size"] in SIZES else "1920x1088"
    pictures, sound, ready = (film + x for x in HALVES)
    ask = [render, packs, replay, "--size", size, "--camera", str(int(choice["camera"]))] + (start or []) + ([] if choice["hud"] else ["--no-hud"]) + (["--sound", sound] if choice["sound"] else []) + (["--nv12"] if WINDOWS else [])
    look, given = [], ["-pix_fmt", "nv12"] if WINDOWS else ["-pix_fmt", "rgba"]
    if not WINDOWS:   # elsewhere ffmpeg turns the pictures over and into a film's colours
        look = ["-vf", "vflip,scale=out_color_matrix=bt709:out_range=tv,format=yuv420p"]
    how = coder()
    code = [ffmpeg, "-v", "error", "-y", "-f", "rawvideo"] + given + ["-s", size, "-r", "60", "-i", "-"] + look + how + ["-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv", pictures]
    said, wrong, total, checked, held = [], "", 0, "", []

    def run(cmd, **k):
        p = subprocess.Popen(cmd, **k, **QUIET)
        held.append(Leash(p))
        return p
    try:
        tell(0, "Loading the race")
        a = run(ask, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        b = run(code, stdin=a.stdout, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        a.stdout.close()
        words = []
        reader = threading.Thread(target=lambda: words.append(b.stderr.read()), daemon=True)
        reader.start()
        for raw in a.stderr:
            line = raw.decode("utf-8", "replace").strip()
            if line.startswith("@start "):
                total = int(line.split()[1])
                enough(film, total, size)
            elif line.startswith("@at ") and total:
                tell(int(line.split()[1]) / total, "Filming")
            elif line.startswith("@error "):
                wrong = line[7:]
            elif line.startswith("@done "):
                checked = line[6:]
            elif line.startswith("@note "):
                said.append(line[6:])
            if stop():
                raise Failed("Stopped")
        a.wait(), b.wait(), reader.join()
        words = (words[0].decode("utf-8", "replace").strip().splitlines() if words else []) or ["stopped"]
        broke = b.returncode and (not wrong or wrong.startswith("the pictures cannot be written"))   # ffmpeg, not the drawing
        if broke and how is FAST:   # the chip gave up on it: without
            _coder[:] = [SOFT]
            for h in held:
                h.done()
            return make(packs, replay, film, choice, tell, stop, start or [])
        if broke:
            raise Failed(full(film) or "ffmpeg: " + words[-1])
        if wrong or a.returncode or not checked:
            raise Failed(wrong[:1].upper() + wrong[1:] if wrong else "The drawing program stopped (%s)" % a.returncode)
        tell(1, "Adding the sound")
        with_sound = choice["sound"] and os.path.exists(sound) and os.path.getsize(sound)
        c = run([ffmpeg, "-v", "error", "-y", "-i", pictures] + (["-f", "s16le", "-ar", "44100", "-ac", "2", "-i", sound, "-c:v", "copy", "-c:a", "aac", "-b:a", "192k"] if with_sound else ["-c", "copy"]) + ["-movflags", "+faststart", ready], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        words = c.communicate()[1].decode("utf-8", "replace").strip().splitlines() or ["stopped"]
        if c.returncode:
            raise Failed(full(film) or "ffmpeg: " + words[-1])
        try:
            os.replace(ready, film)
        except PermissionError:
            raise Failed("The film cannot be replaced: it is open in another program. Close it there and make it again")
        return checked, said, start or []
    finally:
        for h in held:
            h.done()
        for f in (pictures, sound, ready):
            try:
                os.remove(f)
            except OSError:
                pass


HALVES = ".pictures.mp4", ".sound", ".part.mp4"   # what lies beside a film while it is made


def enough(film, pictures, size):
    """Failed if the disk cannot hold the film: 12 Mbit/s at 1920 x 1088, more than most need, and all of it twice for a moment."""
    w, h = map(int, size.split("x"))
    need = 2 * pictures / 60 * (1.5e6 * w * h / (1920 * 1088) + 176400) + 50e6
    try:
        room = shutil.disk_usage(os.path.dirname(os.path.abspath(film))).free
    except OSError:
        return
    if room < need:
        raise Failed("Not enough room on the disk for the film: %.1f GB are free, about %.1f GB are needed while it is made" % (room / 1e9, need / 1e9))


def full(film):
    try:
        return "The disk is full" if shutil.disk_usage(os.path.dirname(os.path.abspath(film))).free < 20e6 else ""
    except OSError:
        return "The disk with the films is gone"


class App:
    def __init__(self, folder, packs):
        self.folder, self.packs, self.replays, self.films = folder, packs, os.path.join(folder, "replays"), folder
        os.makedirs(self.replays, exist_ok=True)
        self.lock, self.new, self.work, self.known, self.listening, self.last, self.deaf, self.came = threading.Lock(), threading.Condition(), [], {}, "", "", "", False
        self.jobs = {}          # name of the replay: {"state": waiting | making | failed, "share", "what"}
        self.stops, self.starts = set(), {}   # starts: what find() said, so that it is asked once
        self.choice = dict(CHOICES)
        try:
            with open(os.path.join(folder, "settings.json"), encoding="utf-8") as f:
                kept = json.load(f)
            self.choose(kept, False)
            if isinstance(kept, dict):
                if not packs and isinstance(kept.get("packs"), str):
                    self.packs = game_files(kept["packs"])
                if isinstance(kept.get("films"), str) and kept["films"]:
                    self.films = kept["films"]
                self.starts = {k: v for k, v in kept["starts"].items() if isinstance(v, list)} if isinstance(kept.get("starts"), dict) else {}
        except (OSError, ValueError):
            pass
        self.packs = self.packs or next(filter(None, map(game_files, self.near())), "")
        self.sweep()
        threading.Thread(target=self.worker, daemon=True).start()

    def near(self):
        """Where the game's files may be if nobody has said."""
        yield os.path.dirname(os.path.abspath(sys.executable)) if PACKED else os.path.join(HERE, "..", "build", "packs")
        if WINDOWS:   # where the data builder has put them
            try:
                with open(os.path.join(os.environ.get("APPDATA", ""), "Reflex Data Builder", "settings.json"), encoding="utf-8") as f:
                    yield str(json.load(f)["out"])
            except (OSError, ValueError, KeyError, TypeError):
                pass
            yield os.path.join(os.path.expanduser("~"), "Documents", "Reflex Vita data")

    def sweep(self):
        """The halves of films that were being made when the computer or the app was cut off."""
        for n in os.listdir(self.replays):
            for x in HALVES if n.endswith(".rpl") else ():
                try:
                    os.remove(self.film(n) + x)
                except OSError:
                    pass

    def files_at(self, folder):
        found = game_files(os.path.expanduser(folder.strip().strip('"')))
        if not found:
            raise ValueError("The game's files are not there. It is the folder that has ui.pack in it, as on the Vita in ux0:data/reflex")
        self.packs = found
        self.known.clear()
        self.choose({})

    def films_at(self, folder):
        d = os.path.abspath(os.path.expanduser(folder.strip().strip('"')))
        try:
            os.makedirs(d, exist_ok=True)
            with tempfile.TemporaryFile(dir=d):
                pass
        except OSError as e:
            raise ValueError("Nothing can be written there (%s)" % (e.strerror or e))
        self.films = d
        self.choose({})

    def choose(self, c, keep=True):
        if not isinstance(c, dict):
            return
        if c.get("size") in SIZES:
            self.choice["size"] = c["size"]
        if isinstance(c.get("camera"), int) and 0 <= c["camera"] < len(CAMERAS):
            self.choice["camera"] = c["camera"]
        for k in ("hud", "sound", "auto"):
            if isinstance(c.get(k), bool):
                self.choice[k] = c[k]
        if keep:
            with open(os.path.join(self.folder, "settings.json"), "w", encoding="utf-8") as f:
                json.dump(dict(self.choice, packs=self.packs, films=self.films if self.films != self.folder else "", starts=self.starts), f, indent=1)

    def info(self, path):
        """The head, with the words the game has for its keys."""
        with open(path, "rb") as f:
            h = head(f.read(MOST + 1))
        render = tool("render")
        if render and self.packs:
            try:
                r = subprocess.run([render, self.packs, path, "--info"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=20, **QUIET)
                for line in r.stderr.decode("utf-8", "replace").splitlines():
                    if line.startswith("@info "):
                        v = line[6:].split("\t")
                        h.update(title=v[0] or h["level"], where=v[1], result=v[2], seconds=float(v[3]))
                    elif line.startswith("@error "):
                        h["bad"] = line[7:]
            except (OSError, ValueError, subprocess.SubprocessError):
                pass
        if h["title"].startswith("STR_"):
            h["title"] = h["level"]
        return h

    def take(self, data, source):
        """A replay that has arrived or was opened: kept once, however often it is sent. Its name in the folder."""
        h = head(data)
        with self.lock:
            for n in os.listdir(self.replays):
                p = os.path.join(self.replays, n)
                if n.endswith(".rpl") and os.path.getsize(p) == len(data):
                    with open(p, "rb") as f:
                        if f.read() == data:
                            self.last = "%s was already here" % n[:-4]
                            self.film_if_asked(n)
                            return n
            part = os.path.join(self.replays, "arriving.part")
            with open(part, "wb") as f:
                f.write(data)
            h = self.info(part)
            if h.get("bad"):
                os.remove(part)
                raise ValueError(h["bad"][:1].upper() + h["bad"][1:])
            base = re.sub(r"[^A-Za-z0-9 ,.'()_-]", "", "%s %s" % (h["date"], h["title"].title().replace("'S", "'s"))).strip(" .") or "Replay"
            n, k = base + ".rpl", 2
            while os.path.exists(os.path.join(self.replays, n)):
                n, k = "%s (%d).rpl" % (base, k), k + 1
            os.replace(part, os.path.join(self.replays, n))
            self.last = "%s came %s" % (n[:-4], source)
        self.film_if_asked(n)
        return n

    def film_if_asked(self, n):
        if self.choice["auto"] and not os.path.exists(self.film(n)):
            self.ask(n)

    def film(self, n):
        return os.path.join(self.films, n[:-4] + ".mp4")

    def ask(self, n):
        with self.new:
            if self.jobs.get(n, {}).get("state") in ("waiting", "making") or not os.path.exists(os.path.join(self.replays, n)):
                return
            self.stops.discard(n)
            self.jobs[n] = {"state": "waiting", "share": 0, "what": "Waiting"}
            self.work.append((n, dict(self.choice)))
            self.new.notify()

    def worker(self):
        while True:
            with self.new:
                while not self.work:
                    self.new.wait()
                n, choice = self.work.pop(0)
            job = self.jobs[n]
            if n in self.stops:
                self.jobs.pop(n, None)
                continue
            job.update(state="making", what="Loading the race")
            awake(True)
            try:
                checked, notes, start = make(self.packs, os.path.join(self.replays, n), self.film(n), choice, lambda share, what: job.update(share=share, what=what), lambda: n in self.stops, self.starts.get(n))
                print("%s: %s" % (n, "; ".join([checked] + notes)), flush=True)
                self.jobs.pop(n, None)
                if self.starts.get(n) != start:
                    self.starts[n] = start
                    self.choose({})
            except Exception as e:  # whatever it is, the next one gets its turn
                if n in self.stops:
                    self.jobs.pop(n, None)
                else:
                    print("%s: %s" % (n, e), flush=True)
                    job.update(state="failed", what=str(e))
            finally:
                awake(False)

    def state(self):
        out, until = [], time.monotonic() + 1   # many replays: the words of the later ones come with the next time it is asked
        for n in sorted((n for n in os.listdir(self.replays) if n.endswith(".rpl")), reverse=True):
            p = os.path.join(self.replays, n)
            try:
                key = (n, os.path.getmtime(p))
                if key not in self.known and time.monotonic() < until:
                    self.known[key] = self.info(p)
                h = self.known.get(key)
                if not h:
                    with open(p, "rb") as f:
                        h = head(f.read(MOST + 1))
                    h["title"] = h["level"] if h["title"].startswith("STR_") else h["title"]
            except (OSError, ValueError):
                continue
            film = self.film(n)
            out.append(dict(name=n, title=h["title"], where=h["where"], activity=h["activity"], date=h["date"].replace(".", ":"), result=h["result"], place=h["place"], of=h["of"], seconds=h.get("seconds"), film=os.path.exists(film), job=self.jobs.get(n)))
        need = [w for t, w in (("render", "The drawing program is missing. Run build.sh in replay-app once."), ("ffmpeg", "ffmpeg is missing. On a Mac: brew install ffmpeg")) if not tool(t)]
        return {"replays": out, "packs": self.packs if self.packs and os.path.exists(os.path.join(self.packs, "ui.pack")) else "", "choice": self.choice, "listening": self.listening, "last": self.last, "folder": self.films, "need": need + ([self.deaf] if self.deaf else []), "wall": WINDOWS and not self.came and not self.deaf}

    def status(self):
        """For win/start.c: whether a film is being made, how far it is (0 to 1), and words."""
        for n, j in list(self.jobs.items()):
            if j["state"] == "making":
                more = sum(x["state"] == "waiting" for x in list(self.jobs.values()))
                return 1, j["share"], "%s  %s%s%s" % (n[:-4], j["what"], " %d%%" % (100 * j["share"]) if j["share"] else "", ", %d more after it" % more if more else "")
        return 0, 0, self.last or ("Waiting for the Vita as \"%s\". On the Vita: Replays, then Triangle.  Keep this window open." % self.listening if self.listening else "The page is open in your browser. Replay files can be opened there.")

    # ---- the Vita's side ----
    def answer(self, s, port):
        """UDP: a Vita asks everyone on the network, we say that we are there."""
        name = re.sub(r"[^A-Za-z0-9 ._'-]", "", socket.gethostname().split(".")[0])[:31].encode()
        while True:
            try:
                q, who = s.recvfrom(64)
                if len(q) == 8 and q[:4] == b"RXQ1" and is_local(who[0]):
                    s.sendto(b"RXR1" + q[4:8] + struct.pack("<H", port) + name.ljust(32, b"\0"), who)
            except OSError:
                time.sleep(0.2)

    def receive(self, c, who):
        c.settimeout(10)

        def get(n):
            b = b""
            while len(b) < n:
                k = c.recv(min(n - len(b), 65536))
                if not k:
                    raise ValueError("The connection broke off")
                b += k
            return b
        try:
            if not is_local(who[0]):
                return
            magic, size, crc = struct.unpack("<4sII", get(12))
            get(32)  # its name on the Vita
            if magic != b"RXS1":
                return
            try:
                if size > MOST:
                    raise ValueError("Too large for a replay")
                data = get(size)
                if zlib.crc32(data) != crc:
                    raise ValueError("It arrived damaged")
                self.came = True
                self.take(data, "from the Vita at %s" % who[0])
                ok, say = 1, "Received"
            except ValueError as e:
                ok, say = 0, str(e)
            print("from %s: %s" % (who[0], say), flush=True)
            c.sendall(struct.pack("<4sI64s", b"RXA1", ok, say.encode("ascii", "replace")[:63]))
        except (OSError, ValueError, struct.error) as e:
            print("from %s: %s" % (who[0], e), flush=True)
        finally:
            c.close()

    def listen(self, port, address=""):
        t = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        if not WINDOWS:
            t.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            t.bind((address, port))
            u.bind((address, port))
            t.listen(4)
        except OSError:
            t.close(), u.close()
            raise

        def go():
            while True:
                try:
                    c, who = t.accept()
                    threading.Thread(target=self.receive, args=(c, who), daemon=True).start()
                except OSError:
                    time.sleep(0.2)
        threading.Thread(target=go, daemon=True).start()
        threading.Thread(target=self.answer, args=(u, port), daemon=True).start()
        self.listening = socket.gethostname().split(".")[0]


def show(path, reveal=False):
    if MAC:
        subprocess.Popen(["open"] + (["-R"] if reveal else []) + [path])
    elif WINDOWS:
        subprocess.Popen(["explorer", "/select,", path]) if reveal else os.startfile(path)
    else:
        subprocess.Popen(["xdg-open", os.path.dirname(path) if reveal else path])


def page(app, port):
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
                    return self.out(200, f.read().replace("%KEY%", key).replace("%CAMERAS%", json.dumps(CAMERAS)).replace("%SIZES%", json.dumps(SIZES)), "text/html")
            if self.path == "/state" and self.headers.get("X-Key") == key:
                return self.out(200, json.dumps(app.state()))
            self.out(404, "{}")

        def do_POST(self):
            if self.headers.get("Host") not in hosts or self.headers.get("X-Key") != key:
                return self.out(403, "{}")
            try:
                n = int(self.headers.get("Content-Length", 0))
                if n > MOST:
                    raise ValueError("Too large for a replay")
                body = self.rfile.read(n)
                if self.path == "/add":
                    return self.out(200, json.dumps({"name": app.take(body, "from a file")}))
                q = json.loads(body or b"{}")
                if self.path == "/choose":
                    app.choose(q)
                elif self.path == "/folder":
                    os.makedirs(app.films, exist_ok=True)
                    show(app.films)
                elif self.path == "/films":
                    where = q.get("path") or pick_folder("Choose the folder for the films")
                    if where:
                        app.films_at(str(where))
                elif self.path == "/packs":
                    where = q.get("path") or pick_folder("Choose the folder with the game's files: the one that has ui.pack in it")
                    if where:
                        app.files_at(str(where))
                elif self.path == "/quit":
                    app.stops.update(app.jobs)
                    threading.Timer(0.3, self.server.shutdown).start()   # after the answer
                else:
                    name = str(q.get("name", ""))
                    if name not in os.listdir(app.replays) or not name.endswith(".rpl"):
                        raise ValueError("That replay is gone")
                    if self.path == "/make":
                        app.ask(name)
                    elif self.path == "/stop":
                        app.stops.add(name)
                    elif self.path in ("/play", "/reveal") and os.path.exists(app.film(name)):
                        show(app.film(name), self.path == "/reveal")
                self.out(200, "{}")
            except (ValueError, OSError) as e:
                self.out(400, json.dumps({"error": str(e)}))

    class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
        daemon_threads = True
        allow_reuse_address = not WINDOWS   # there it would let a second one in
    return Server(("127.0.0.1", port), Page)


def beside(app, web, where):
    """What the small window of data-builder/win/start.c shows; and it says when to end."""
    def hear():
        while sys.stdin.readline().strip() not in ("", "quit"):
            pass
        app.stops.update(app.jobs)
        web.shutdown()
    threading.Thread(target=hear, daemon=True).start()
    print("at " + where, flush=True)
    last = None
    while True:
        busy, share, words = app.status()
        now = "work %d %d 0 %s" % (busy, 1000 * share, words)
        if now != last:
            print(now, flush=True)
            last = now
        time.sleep(0.5)


def main():
    p = argparse.ArgumentParser(prog="replay-exporter" if PACKED and WINDOWS else None, description="Takes replays from the Vita over the local network and makes mp4 films of them")
    p.add_argument("--folder", default=videos(), help="where films and replays go (%(default)s)")
    p.add_argument("--packs", help="the game's files, as on the Vita in ux0:data/reflex")
    p.add_argument("--port", type=int, default=PORT, help=argparse.SUPPRESS)
    p.add_argument("--address", default="", help=argparse.SUPPRESS)   # 127.0.0.1: heard on this computer alone (try.py)
    p.add_argument("--page", type=int, default=47811, help="the page's port")
    p.add_argument("--no-browser", action="store_true")
    p.add_argument("--make", metavar="FILE.rpl", help="make one film and end")
    p.add_argument("--out", help="with --make: the film's name")
    p.add_argument("--size", choices=list(SIZES), default="1920x1088")
    p.add_argument("--camera", type=int, choices=range(5), default=0, help="with --make: " + ", ".join("%d %s" % x for x in enumerate(CAMERAS)))
    p.add_argument("--no-hud", action="store_true")
    p.add_argument("--no-sound", action="store_true")
    p.add_argument("--window", action="store_true", help=argparse.SUPPRESS)   # started by win/start.c, which shows what is printed
    a = p.parse_args()
    packs = os.path.abspath(a.packs) if a.packs else None
    if a.make:
        packs = packs or App(os.path.abspath(a.folder), None).packs
        out = a.out or os.path.splitext(os.path.basename(a.make))[0] + ".mp4"
        try:
            t = time.time()
            checked, notes, start = make(packs, a.make, out, {"size": a.size, "camera": a.camera, "hud": not a.no_hud, "sound": not a.no_sound}, lambda s, w: print("\r%-20s %3d%% " % (w, 100 * s), end="", flush=True))
            print("\n%s: %s, in %.0f s" % (out, "; ".join([checked] + notes), time.time() - t))
        except Failed as e:
            sys.exit("\n%s" % e)
        return
    ports = [a.page] + [a.page + 20 + i for i in range(9)]   # the data builder has the ones between
    for port in ports:   # started twice: the one that runs shows its page
        where = "http://127.0.0.1:%d/" % port
        try:
            with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(where, timeout=3) as r:
                if b"<title>Reflex Replays</title>" in r.read():
                    a.no_browser or webbrowser.open(where)
                    return
        except urllib.error.HTTPError:
            continue   # someone else's
        except (OSError, http.client.HTTPException) as e:
            if not isinstance(getattr(e, "reason", None), ConnectionRefusedError):
                continue
        break
    try:
        app = App(os.path.abspath(a.folder), packs)
    except OSError as e:
        sys.exit("The folder for the replays cannot be used: %s (%s)" % (a.folder, e.strerror or e))
    try:
        app.listen(a.port, a.address)
    except OSError as e:
        app.deaf = "The Vita cannot send to this computer now: another program has port %d (%s). Replay files can still be opened here." % (a.port, e.strerror or e)
    for port in ports:
        try:
            web = page(app, port)
            break
        except OSError as e:   # another program has it, or Windows keeps it for itself
            if port == ports[-1]:
                sys.exit("None of the ports %d to %d is free for the page (%s)" % (ports[0], port, e.strerror or e))
    where = "http://127.0.0.1:%d/" % port
    if a.window:
        threading.Thread(target=beside, args=(app, web, where), daemon=True).start()
    else:
        print("Reflex Replays is at %s\n%s Films go to %s\nCtrl+C ends it." % (where, app.deaf or "Waiting for the Vita as \"%s\"." % app.listening, app.films), flush=True)
    if not a.no_browser:
        webbrowser.open(where)
    try:
        web.serve_forever()
    except KeyboardInterrupt:
        pass
    app.stops.update(app.jobs)
    for _ in range(50):   # a film being made is given up, its half files removed
        if not any(j["state"] == "making" for j in list(app.jobs.values())):
            break
        time.sleep(0.1)


if __name__ == "__main__":
    main()
