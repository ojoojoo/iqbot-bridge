"""What do the sonar numbers actually mean?

Zero means nothing in range; the bridge establishes that much. What is NOT
established is which way the scale runs - whether a bigger number means
nearer or further. The guard refuses to drive on ANY non-zero reading,
which is why an empty room still blocks it.

Runs for 36 seconds and prints a reading a second with the elapsed time,
so a hand put in front partway through shows up as a step in the numbers.
"""
import json
import os
import time
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()
SECONDS = 36


def sensors():
    try:
        with urllib.request.urlopen("http://%s/api/sensors" % H, timeout=20) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": type(e).__name__}


start = time.time()
rows = []
while time.time() - start < SECONDS:
    t = time.time() - start
    s = sensors()
    l, c, r = s.get("l"), s.get("c"), s.get("r")
    rows.append((t, l, c, r))
    bar = "#" * (c // 4) if isinstance(c, int) else ""
    print("  %5.1fs  l=%-4s c=%-4s r=%-4s  %s" % (t, l, c, r, bar), flush=True)
    time.sleep(1.0)

cs = [c for _, _, c, _ in rows if isinstance(c, int)]
if cs:
    print("\ncentre over the whole run: min=%d max=%d mean=%.1f"
          % (min(cs), max(cs), sum(cs) / len(cs)))
    print("non-zero on %d of %d samples" % (sum(1 for c in cs if c), len(cs)))
