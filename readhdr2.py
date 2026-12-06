"""Dump the behaviour header in full - it defines the program entry point."""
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


for sub in ("/idroid/include/lang", "/idroid/include/robot"):
    d = j("/api/dir?path=" + urllib.parse.quote(sub))
    names = sorted(e["name"] for e in d.get("entries", []) if e["name"] not in (".", ".."))
    print("%s: %s" % (sub, names))

for n in sys.argv[1:] or ["lang/behavior.h"]:
    r = j("/api/get?path=" + urllib.parse.quote("/idroid/include/" + n))
    print("\n======== %s (%s bytes) ========" % (n, r.get("bytes")))
    if not r.get("ok"):
        print("  unreadable:", (r.get("note") or "")[:60])
        continue
    print(r.get("text", ""))
