"""Compile and run a program slot, then show the robot's build log.

    runslot.py 9            compile, wait, report
    runslot.py 9 --run      compile, then start it
    runslot.py 9 --runonly  just start it
"""
import json
import os
import sys
import time
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()
SLOT = sys.argv[1] if len(sys.argv) > 1 else "9"


def j(p):
    try:
        with urllib.request.urlopen("http://%s%s" % (H, p), timeout=120) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": "%s: %s" % (type(e).__name__, e)}


def reg(m, r, v=None):
    q = "a=reg&m=%d&r=%d" % (m, r)
    if v is not None:
        q += "&v=%d" % v
    return j("/api/cmd?" + q)


def show(path):
    r = j("/api/get?path=" + urllib.parse.quote(path))
    if not r.get("ok"):
        print("   (%s unreadable: %s)" % (path, (r.get("note") or "")[:50]))
        return
    txt = (r.get("text") or "").strip()
    print("   %s: %d bytes" % (path, r.get("bytes", 0)))
    for line in txt.splitlines()[:25]:
        print("     " + line[:118])


def built():
    d = j("/api/dir?path=programs")
    names = [e["name"] for e in d.get("entries", [])]
    return ("program" + SLOT) in names


if "--runonly" not in sys.argv:
    print("compiling slot %s" % SLOT)
    print("  ", j("/api/cmd?a=prog&act=compile&slot=" + SLOT))
    for i in range(20):
        time.sleep(6)
        ok = built()
        print("   %3ds  binary present: %s" % ((i + 1) * 6, ok))
        if ok:
            break
    print("\nbuild log:")
    show("programs/build.log")

if "--run" in sys.argv or "--runonly" in sys.argv:
    print("\nstarting slot %s" % SLOT)
    print("  ", j("/api/cmd?a=prog&act=run&slot=" + SLOT))
    time.sleep(6)
    print("\nttytest.log after 6s:")
    show("ttytest.log")
