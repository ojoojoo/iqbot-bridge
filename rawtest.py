"""Fire two overlapping /api/raw reads and check the second is refused."""
import json
import os
import threading
import time
import urllib.error
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()
out = {}


def grab(tag, name, delay):
    time.sleep(delay)
    url = "http://%s/api/raw?path=%s" % (H, urllib.parse.quote("pictures/" + name))
    t = time.time()
    try:
        r = urllib.request.urlopen(url, timeout=120)
        d = r.read()
        out[tag] = "%s %s  %d bytes in %.1fs  jpeg=%s" % (
            r.status, r.headers.get("Content-Type"), len(d),
            time.time() - t, d[:2] == b"\xff\xd8" and d[-2:] == b"\xff\xd9")
    except urllib.error.HTTPError as e:
        out[tag] = "%s  %s" % (e.code, e.read().decode("utf-8", "replace")[:70])
    except Exception as e:                      # noqa: BLE001
        out[tag] = "ERR %s" % type(e).__name__


a = threading.Thread(target=grab, args=("first ", "pict0002.jpg", 0.0))
b = threading.Thread(target=grab, args=("second", "pict0003.jpg", 1.0))
a.start(); b.start(); a.join(); b.join()

for k in ("first ", "second"):
    print(" %s: %s" % (k, out.get(k)))

s = json.load(urllib.request.urlopen("http://%s/api/state" % H, timeout=20))
print(" bridge after:", {k: s.get(k) for k in ("fw", "linked", "heap", "uptime", "drops")})
