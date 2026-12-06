"""Did the ttyMX2 probe run, and what did it say?"""
import json
import os
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()


def j(p):
    try:
        with urllib.request.urlopen("http://%s%s" % (H, p), timeout=90) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": "%s" % type(e).__name__}


s = j("/api/state")
print("linked=%s fw=%s uptime=%s" % (s.get("linked"), s.get("fw"), s.get("uptime")))

d = j("/api/dir?path=")
names = sorted(e["name"] for e in d.get("entries", []) if e["name"] not in (".", ".."))
print("/mnt/disk:", names)

r = j("/api/get?path=" + urllib.parse.quote("ttytest.log"))
print("\nttytest.log:", "ok" if r.get("ok") else (r.get("note") or "")[:60])
if r.get("ok"):
    print(r.get("text", ""))

print("\nUART counters now:")
t = j("/api/get?path=" + urllib.parse.quote("/proc/tty/driver/ttyMX"))
if t.get("ok"):
    print(t.get("text", ""))
else:
    print("  unreadable:", (t.get("note") or "")[:60])
