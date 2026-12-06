"""Keep asking the bridge to reconnect until the robot answers."""
import json
import os
import time
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()


def j(p):
    try:
        with urllib.request.urlopen("http://%s%s" % (H, p), timeout=60) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": type(e).__name__}


for attempt in range(1, 9):
    s = j("/api/state")
    if s.get("linked"):
        print("linked on attempt %d (uptime %s)" % (attempt, s.get("uptime")))
        break
    r = j("/api/connect")
    print("attempt %d: %s" % (attempt, (r.get("note") or "ok")[:60]))
    time.sleep(6)
else:
    print("still not linked")
