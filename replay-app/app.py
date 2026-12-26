#!/usr/bin/env python3
"""Reflex Replays: takes the replays a Vita sends over the local network and makes mp4 films of them.

  python3 app.py                       the app: a page in the browser, and the place the Vita sends to
  python3 app.py --make FILE.rpl       one film, without the page
Only Python's own library, ffmpeg, and build/render (build.sh). Nothing here ever connects to the internet: the page is served to this computer alone,
and a replay is taken only from an address of the local network."""
import argparse, http.server, ipaddress, json, os, re, secrets, shutil, socket, socketserver, struct, subprocess, sys, threading, time, urllib.request, webbrowser, zlib

PACKED = getattr(sys, "frozen", False)   # as an .exe or .app (pack.sh)
HERE = getattr(sys, "_MEIPASS", None) or os.path.dirname(os.path.abspath(__file__))
PORT = 47810          # UDP: "who is there?"; the replays come by TCP to the same number
MOST = 9 << 20        # no replay is larger
HEAD = struct.Struct("<9I9i64s64s24s64s16s")   # app/replay.h, replay_head
MAGIC, WINDOWS, MAC = 0x32505252, os.name == "nt", sys.platform == "darwin"
CAMERAS = ["As ridden", "Visual", "Gameplay", "User", "First person"]
SIZES = {"1920x1088": "Large (1920 x 1088)", "960x544": "As on the Vita (960 x 544)", "3840x2176": "Very large (3840 x 2176)"}
CHOICES = {"size": "1920x1088", "camera": 0, "hud": True, "sound": True, "auto": True}
QUIET = {"creationflags": 0x08000000} if WINDOWS else {}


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
    for d in [os.path.join(HERE, "build"), HERE] if name == "render" else [HERE, None, "/opt/homebrew/bin", "/usr/local/bin"]:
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


def pick_folder():
    """The computer's own window for choosing a folder; None if it was closed."""
    words = "Choose the folder with the game's files: the one that has ui.pack in it"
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


def make(packs, replay, film, choice, tell=lambda share, what: None, stop=lambda: False):
    """The film of a replay. The race is ridden again by the game's own core, which compares the bike's place with the recorded one as it goes: a race that turns out differently gives no film."""
    render, ffmpeg = tool("render"), tool("ffmpeg")
    if not render:
        raise Failed("build/render is missing: run build.sh first")
    if not ffmpeg:
        raise Failed("ffmpeg is missing (on a Mac: brew install ffmpeg)")
    if not packs:
        raise Failed("Choose the folder with the game's files first")
    size = choice["size"] if choice["size"] in SIZES else "1920x1088"
    pictures, sound, ready = film + ".pictures.mp4", film + ".sound", film + ".part.mp4"
    ask = [render, packs, replay, "--size", size, "--camera", str(int(choice["camera"]))] + ([] if choice["hud"] else ["--no-hud"]) + (["--sound", sound] if choice["sound"] else [])
    code = [ffmpeg, "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgba", "-s", size, "-r", "60", "-i", "-", "-vf", "vflip,scale=out_color_matrix=bt709:out_range=tv,format=yuv420p",
            "-c:v", "libx264", "-preset", "veryfast", "-crf", "22", "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv", pictures]
    said, wrong, total, checked = [], "", 0, ""
    try:
        a = subprocess.Popen(ask, stdout=subprocess.PIPE, stderr=subprocess.PIPE, **QUIET)
        b = subprocess.Popen(code, stdin=a.stdout, stderr=subprocess.PIPE, **QUIET)
        a.stdout.close()
        coder = []
        reader = threading.Thread(target=lambda: coder.append(b.stderr.read()), daemon=True)
        reader.start()
        for raw in a.stderr:
            line = raw.decode("utf-8", "replace").strip()
            if line.startswith("@start "):
                total = int(line.split()[1])
            elif line.startswith("@at ") and total:
                tell(int(line.split()[1]) / total, "Filming")
                if stop():
                    a.kill()
                    b.kill()
                    raise Failed("Stopped")
            elif line.startswith("@error "):
                wrong = line[7:]
            elif line.startswith("@done "):
                checked = line[6:]
            elif line.startswith("@note "):
                said.append(line[6:])
        a.wait(), b.wait(), reader.join()
        if wrong or a.returncode or not checked:
            raise Failed(wrong[:1].upper() + wrong[1:] if wrong else "The drawing program stopped (%s)" % a.returncode)
        if b.returncode:
            raise Failed("ffmpeg: " + (coder[0].decode("utf-8", "replace").strip().splitlines() or ["stopped"])[-1])
        tell(1, "Adding the sound")
        if choice["sound"] and os.path.exists(sound) and os.path.getsize(sound):
            r = subprocess.run([ffmpeg, "-v", "error", "-y", "-i", pictures, "-f", "s16le", "-ar", "44100", "-ac", "2", "-i", sound, "-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", ready], stdin=subprocess.DEVNULL, stderr=subprocess.PIPE, **QUIET)
        else:
            r = subprocess.run([ffmpeg, "-v", "error", "-y", "-i", pictures, "-c", "copy", "-movflags", "+faststart", ready], stdin=subprocess.DEVNULL, stderr=subprocess.PIPE, **QUIET)
        if r.returncode:
            raise Failed("ffmpeg: " + (r.stderr.decode("utf-8", "replace").strip().splitlines() or ["stopped"])[-1])
        os.replace(ready, film)
        return checked, said
    finally:
        for f in (pictures, sound, ready):
            try:
                os.remove(f)
            except OSError:
                pass


class App:
    def __init__(self, folder, packs):
        self.folder, self.packs, self.replays = folder, packs, os.path.join(folder, "replays")
        os.makedirs(self.replays, exist_ok=True)
        self.lock, self.new, self.work, self.known, self.listening, self.last = threading.Lock(), threading.Condition(), [], {}, "", ""
        self.jobs = {}          # name of the replay: {"state": waiting | making | failed, "share", "what"}
        self.stops = set()
        self.choice = dict(CHOICES)
        try:
            with open(os.path.join(folder, "settings.json"), encoding="utf-8") as f:
                kept = json.load(f)
            self.choose(kept, False)
            if not packs and isinstance(kept, dict) and isinstance(kept.get("packs"), str):
                self.packs = game_files(kept["packs"])
        except (OSError, ValueError):
            pass
        near = os.path.dirname(os.path.abspath(sys.executable)) if PACKED else os.path.join(HERE, "..", "build", "packs")
        self.packs = self.packs or game_files(near) or ""
        threading.Thread(target=self.worker, daemon=True).start()

    def files_at(self, folder):
        found = game_files(os.path.expanduser(folder.strip().strip('"')))
        if not found:
            raise ValueError("The game's files are not there. It is the folder that has ui.pack in it, as on the Vita in ux0:data/reflex")
        self.packs = found
        self.known.clear()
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
                json.dump(dict(self.choice, packs=self.packs), f, indent=1)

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
        return os.path.join(self.folder, n[:-4] + ".mp4")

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
            try:
                checked, notes = make(self.packs, os.path.join(self.replays, n), self.film(n), choice, lambda share, what: job.update(share=share, what=what), lambda: n in self.stops)
                print("%s: %s" % (n, checked))
                self.jobs.pop(n, None)
            except Exception as e:  # whatever it is, the next one gets its turn
                if n in self.stops:
                    self.jobs.pop(n, None)
                else:
                    print("%s: %s" % (n, e))
                    job.update(state="failed", what=str(e))

    def state(self):
        out = []
        for n in sorted((n for n in os.listdir(self.replays) if n.endswith(".rpl")), reverse=True):
            p = os.path.join(self.replays, n)
            try:
                key = (n, os.path.getmtime(p))
                if key not in self.known:
                    self.known[key] = self.info(p)
                h = self.known[key]
            except (OSError, ValueError):
                continue
            film = self.film(n)
            out.append(dict(name=n, title=h["title"], where=h["where"], activity=h["activity"], date=h["date"].replace(".", ":"), result=h["result"], place=h["place"], of=h["of"], seconds=h.get("seconds"), film=os.path.exists(film), job=self.jobs.get(n)))
        need = [w for t, w in (("render", "The drawing program is missing. Run build.sh in replay-app once."), ("ffmpeg", "ffmpeg is missing. On a Mac: brew install ffmpeg")) if not tool(t)]
        return {"replays": out, "packs": self.packs if self.packs and os.path.exists(os.path.join(self.packs, "ui.pack")) else "", "choice": self.choice, "listening": self.listening, "last": self.last, "folder": self.folder, "need": need}

    # ---- the Vita's side ----
    def answer(self, port):
        """UDP: a Vita asks everyone on the network, we say that we are there."""
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.bind(("", port))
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
                self.take(data, "from the Vita at %s" % who[0])
                ok, say = 1, "Received"
            except ValueError as e:
                ok, say = 0, str(e)
            print("from %s: %s" % (who[0], say))
            c.sendall(struct.pack("<4sI64s", b"RXA1", ok, say.encode("ascii", "replace")[:63]))
        except (OSError, ValueError, struct.error) as e:
            print("from %s: %s" % (who[0], e))
        finally:
            c.close()

    def listen(self, port):
        t = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        if not WINDOWS:
            t.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        t.bind(("", port))
        t.listen(4)

        def go():
            while True:
                try:
                    c, who = t.accept()
                    threading.Thread(target=self.receive, args=(c, who), daemon=True).start()
                except OSError:
                    time.sleep(0.2)
        threading.Thread(target=go, daemon=True).start()
        threading.Thread(target=self.answer, args=(port,), daemon=True).start()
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
                    show(app.folder)
                elif self.path == "/packs":
                    where = q.get("path") or pick_folder()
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


def main():
    home = os.path.join(os.path.expanduser("~"), "Movies" if MAC else "Videos", "Reflex Replays")
    p = argparse.ArgumentParser(description="Takes replays from the Vita over the local network and makes mp4 films of them")
    p.add_argument("--folder", default=home, help="where films and replays go (%(default)s)")
    p.add_argument("--packs", help="the game's files, as on the Vita in ux0:data/reflex")
    p.add_argument("--port", type=int, default=PORT, help=argparse.SUPPRESS)
    p.add_argument("--page", type=int, default=47811, help="the page's port")
    p.add_argument("--no-browser", action="store_true")
    p.add_argument("--make", metavar="FILE.rpl", help="make one film and end")
    p.add_argument("--out", help="with --make: the film's name")
    p.add_argument("--size", choices=list(SIZES), default="1920x1088")
    p.add_argument("--camera", type=int, choices=range(5), default=0, help="with --make: " + ", ".join("%d %s" % x for x in enumerate(CAMERAS)))
    p.add_argument("--no-hud", action="store_true")
    p.add_argument("--no-sound", action="store_true")
    a = p.parse_args()
    packs = os.path.abspath(a.packs) if a.packs else None
    if a.make:
        packs = packs or App(os.path.abspath(a.folder), None).packs
        out = a.out or os.path.splitext(os.path.basename(a.make))[0] + ".mp4"
        try:
            t = time.time()
            checked, notes = make(packs, a.make, out, {"size": a.size, "camera": a.camera, "hud": not a.no_hud, "sound": not a.no_sound}, lambda s, w: print("\r%s %3d%% " % (w, 100 * s), end="", flush=True))
            print("\n%s: %s, in %.0f s" % (out, "; ".join([checked] + notes), time.time() - t))
        except Failed as e:
            sys.exit("\n%s" % e)
        return
    app = App(os.path.abspath(a.folder), packs)
    try:
        app.listen(a.port)
        web = page(app, a.page)
    except OSError as e:
        try:   # started twice: the one that runs shows its page
            with urllib.request.urlopen("http://127.0.0.1:%d/" % a.page, timeout=3) as r:
                if b"<title>Reflex Replays</title>" in r.read():
                    a.no_browser or webbrowser.open("http://127.0.0.1:%d/" % a.page)
                    return
        except OSError:
            pass
        sys.exit("Port %d or %d is taken: is the app already running? (%s)" % (a.port, a.page, e))
    where = "http://127.0.0.1:%d/" % a.page
    print("Reflex Replays is at %s\nWaiting for the Vita as \"%s\". Films go to %s\nCtrl+C ends it." % (where, app.listening, app.folder), flush=True)
    if not a.no_browser:
        webbrowser.open(where)
    try:
        web.serve_forever()
    except KeyboardInterrupt:
        pass
    app.stops.update(app.jobs)
    for _ in range(30):   # a film being made is given up, its half files removed
        if not any(j["state"] == "making" for j in list(app.jobs.values())):
            break
        time.sleep(0.1)


if __name__ == "__main__":
    main()
