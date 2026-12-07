"""Which motors still work?

Everything else on the robot answers: programs run, registers read and
write, the camera shoots, both packs are full. Only motion is missing.
This drives each motor group on its own, with a pause and a label, so it
is obvious from watching which ones are dead and which are fine.
"""
import json
import os
import time
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()


def call(**p):
    try:
        with urllib.request.urlopen(
                "http://%s/api/cmd?%s" % (H, urllib.parse.urlencode(p)),
                timeout=30) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": type(e).__name__}


def step(n, what, **p):
    print("\n%d. %s" % (n, what))
    d = call(**p)
    print("   sent %s -> ok=%s %s" % (p, d.get("ok"), d.get("note") or ""))


print("WATCH THE ROBOT. Each step is labelled; note which ones actually move.")

step(1, "HEAD: pan left", a="pan", left=1, p=6)
time.sleep(2.5)
step(2, "HEAD: pan right back", a="pan", left=0, p=6)
time.sleep(2.5)
step(3, "HEAD: tilt up", a="tilt", up=1, p=3)
time.sleep(2.5)

step(4, "LEFT ARM: raise")
call(a="arm", left=1, p=2)
time.sleep(1.2)
call(a="arm", left=1, p=0)
time.sleep(1.5)

step(5, "RIGHT ARM: raise")
call(a="arm", left=0, p=2)
time.sleep(1.2)
call(a="arm", left=0, p=0)
time.sleep(1.5)

step(6, "HIP: sit", a="hip", v=8)
time.sleep(3.5)
step(7, "HIP: stand", a="hip", v=4)
time.sleep(3.5)

step(8, "WHEELS: spin clockwise", a="spin", cw=1, v=90)
time.sleep(3)
call(a="stop")
time.sleep(1)

step(9, "WHEELS: drive forward, speed 3", a="drive", f=1, s=3)
time.sleep(1.5)
call(a="stop")
time.sleep(1)

step(10, "WHEELS: drive backward, speed 3", a="drive", f=0, s=3)
time.sleep(1.5)
call(a="stop")

print("\ndone - which steps moved?")
