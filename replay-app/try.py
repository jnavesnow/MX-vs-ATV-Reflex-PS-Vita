"""try.py <folder of its own> <game files> <replay.rpl> <seconds> <program> [arguments]: starts a packed app, sends it a replay as the Vita does, waits for the film, quits it"""
import json, os, re, socket, struct, subprocess, sys, time, urllib.request, zlib
folder, packs, rpl, secs, cmd = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4]), sys.argv[5:]
port, web = 47910, 47911
p = subprocess.Popen(cmd + ["--port", str(port), "--address", "127.0.0.1", "--page", str(web), "--no-browser", "--folder", folder], stdin=subprocess.DEVNULL)
base, t0 = "http://127.0.0.1:%d" % web, time.time()
def ask(path, body=None, key=None):
    r = urllib.request.Request(base + path, data=None if body is None else body if isinstance(body, bytes) else json.dumps(body).encode(), headers={"X-Key": key} if key else {})
    try:
        with urllib.request.urlopen(r, timeout=30) as f: return f.read().decode()
    except urllib.error.HTTPError as e: return e.read().decode()
while True:
    try: page = ask("/"); break
    except OSError:
        if time.time() - t0 > 60 or p.poll() is not None: sys.exit("it did not start (%s)" % p.poll())
        time.sleep(0.3)
print("started after %.1f s" % (time.time() - t0)); key = re.search(r'KEY="([^"]+)"', page).group(1)
s = json.loads(ask("/state", key=key)); print("packs at first:", repr(s["packs"]), "need:", s["need"])
print("wrong folder:", ask("/packs", {"path": os.path.dirname(rpl)}, key)); up = packs if packs[1:2] == ":" else os.path.dirname(packs)
print("folder above:", ask("/packs", {"path": up}, key), json.loads(ask("/state", key=key))["packs"]); ask("/choose", {"size": "960x544"}, key)
u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.settimeout(5); u.sendto(b"RXQ1abcd", ("127.0.0.1", port)); a = u.recv(64); print("found as", a[:4], a[4:8] == b"abcd", struct.unpack_from("<H", a, 8)[0], len(a[10:].rstrip(b"\0")) > 0)
d = open(rpl, "rb").read(); c = socket.create_connection(("127.0.0.1", port)); c.settimeout(30); c.sendall(struct.pack("<4sII32s", b"RXS1", len(d), zlib.crc32(d), b"0001.rpl") + d); m, ok, say = struct.unpack("<4sI64s", c.recv(72)); print("sent:", m, ok, say.rstrip(b"\0"))
t1, r = time.time(), None
while time.time() - t1 < secs:
    r = json.loads(ask("/state", key=key))["replays"][0]
    if r["film"] or (r["job"] or {}).get("state") == "failed": break
    time.sleep(0.5)
print("%.0f s:" % (time.time() - t1), {k: r[k] for k in ("title", "seconds", "film", "job")}); q = subprocess.run(cmd + ["--port", str(port), "--address", "127.0.0.1", "--page", str(web), "--no-browser", "--folder", folder], timeout=60); print("started twice: ends with", q.returncode)
print("quit:", ask("/quit", {}, key)); print("ended with", p.wait(20))
