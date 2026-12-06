"""Read the robot's own C-like headers to see what a program must define."""
import json
import os
import sys
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()


def j(p):
    try:
        with urllib.request.urlopen("http://%s%s" % (H, p), timeout=90) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": type(e).__name__}


d = j("/api/dir?path=" + urllib.parse.quote("/idroid/include"))
names = sorted(e["name"] for e in d.get("entries", []) if e["name"] not in (".", ".."))
print("/idroid/include:", names)

want = sys.argv[1:] or ["c-like.h"]
for n in want:
    r = j("/api/get?path=" + urllib.parse.quote("/idroid/include/" + n))
    print("\n======== %s ========" % n)
    if not r.get("ok"):
        print("  unreadable:", (r.get("note") or "")[:60])
        continue
    txt = r.get("text", "")
    print("  (%d bytes)" % r.get("bytes", 0))
    for line in txt.splitlines():
        s = line.strip()
        if ("define" in s or "behavior" in s or "main" in s.lower()
                or s.startswith("#include") or "__" in s):
            print("   " + line[:115])
