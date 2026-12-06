"""Pull every picture off the robot to ./camera-roll before anything is cleared.

One at a time, because the link carries one transfer and a parallel fetch
only queues. Roughly twelve seconds each, so thirty is about six minutes.
Skips anything already downloaded with a sane size, so it is safe to rerun.
"""
import json
import os
import time
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()
DEST = os.path.join(os.path.dirname(os.path.abspath(__file__)), "camera-roll")
os.makedirs(DEST, exist_ok=True)


def j(path):
    with urllib.request.urlopen("http://%s%s" % (H, path), timeout=60) as r:
        return json.load(r)


# Sweep the index range, do NOT trust /api/dir here: the directory listing
# truncates at 30 entries, and the camera holds up to 50. Driving this loop
# from the listing is why pict0031-0050 sat unarchived for weeks while the
# robot looked, to every tool we had, like it held exactly thirty pictures.
names = ["pict%04d.jpg" % i for i in range(1, 51)]
print("sweeping picture slots 1-50", flush=True)

okc = emptyc = failc = skipc = 0
for i, n in enumerate(names, 1):
    dest = os.path.join(DEST, n)
    if os.path.exists(dest) and os.path.getsize(dest) > 1000:
        print("%2d/%d %-15s already have it" % (i, len(names), n), flush=True)
        skipc += 1
        continue
    url = "http://%s/api/raw?path=%s" % (H, urllib.parse.quote("pictures/" + n))
    t = time.time()
    try:
        raw = urllib.request.urlopen(url, timeout=180).read()
    except Exception as e:                      # noqa: BLE001
        print("%2d/%d %-15s FAILED %s" % (i, len(names), n, type(e).__name__), flush=True)
        failc += 1
        continue
    if not raw:
        print("%2d/%d %-15s empty stub" % (i, len(names), n), flush=True)
        emptyc += 1
        continue
    good = raw[:2] == b"\xff\xd8" and raw[-2:] == b"\xff\xd9"
    open(dest, "wb").write(raw)
    print("%2d/%d %-15s %6d B  %4.1fs  %s"
          % (i, len(names), n, len(raw), time.time() - t,
             "ok" if good else "TRUNCATED"), flush=True)
    okc += 1
    time.sleep(1.0)

print("\nsaved %d, empty %d, failed %d, skipped %d -> %s"
      % (okc, emptyc, failc, skipc, DEST))
