"""Poll the bridge until it answers, or give up."""
import json
import os
import time
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()

for attempt in range(1, 13):
    try:
        t = time.time()
        d = json.load(urllib.request.urlopen("http://%s/api/state" % H, timeout=20))
        print("answered in %.1fs" % (time.time() - t),
              {k: d.get(k) for k in ("fw", "linked", "heap", "uptime", "drops")})
        break
    except Exception as e:                      # noqa: BLE001
        print("attempt %d: %s" % (attempt, type(e).__name__), flush=True)
        time.sleep(8)
else:
    print("bridge never answered")
