"""Tries a packed data builder through its page, as a person would: try.py <home> <game> <out> <seconds> <program...>. Prints what happens; ends the program."""
import json, os, re, subprocess, sys, time, urllib.request, urllib.error
home, game, out, limit, prog = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5:]
port = os.environ.get("TRY_PORT", "47822"); base = "http://127.0.0.1:%s" % port
t0 = time.time(); p = subprocess.Popen(prog + ["--home", home, "--page", port, "--no-browser"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
while True:
    try: html = urllib.request.urlopen(base + "/", timeout=3).read().decode(); break
    except OSError:
        if time.time() - t0 > 60: sys.exit("the page never came")
        time.sleep(0.3)
print("page after %.1f s" % (time.time() - t0)); key = re.search(r'KEY="([^"]+)"', html)[1]
def call(path, body=None):
    r = urllib.request.Request(base + path, None if body is None else json.dumps(body).encode(), {"X-Key": key})
    try: return json.load(urllib.request.urlopen(r, timeout=60))
    except urllib.error.HTTPError as e: return json.load(e)
try: urllib.request.urlopen(base + "/state"); print("WRONG: state without the key")
except urllib.error.HTTPError as e: print("without the key:", e.code)
print("wrong folder:", call("/game", {"path": home})); print("game:", call("/game", {"path": game})); print("out inside the game:", call("/out", {"path": game + "/Database"})); print("out:", call("/out", {"path": out})); print("riders:", call("/riders", {"riders": "none"}))
print("bad id:", call("/id", {"id": "hello"})); print("id:", call("/id", {"id": "00000000-0000-0000-0000-000000000000"})); s = call("/state"); print("id saved:", s["id"], "| missing files:", s["short"], "| need:", s["need"])
print("start:", call("/start", {})); time.sleep(12); print("folder while working:", call("/out", {"path": home})); print("stop:", call("/stop", {}))
while call("/state")["running"]: time.sleep(0.3)
s = call("/state"); print("stopped at %d%%: %s" % (100 * s["share"], s["said"])); print("go on:", call("/start", {}))
while time.time() - t0 < limit:
    s = call("/state")
    if not s["running"]: break
    time.sleep(1)
print("%.0f s: %d%% %s failed %d ready %s left %s %s" % (time.time() - t0, 100 * s["share"], s["said"], s["failed"], s["ready"], s["left"], s["kinds"]))
print("quit:", call("/quit", {})); print("ended with", p.wait(30))
