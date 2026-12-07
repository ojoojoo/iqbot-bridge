"""Does the motor rail sag when the big motors are asked to turn?

Head and arms move; the hip and the wheels do not. Those two are the base
module, and they are the robot's heaviest loads. The body gauge reads the
regulated buck output rather than the raw pack, so it shows full until the
pack can no longer hold the rail up - which is exactly the failure that
looks like "commands accepted, nothing moves".

Sampling the gauge through a drive attempt should show it dip if the pack
is the problem, and stay flat if it is not.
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
                timeout=20) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": type(e).__name__}


def batt():
    d = call(a="reg", m=3, r=8)
    v = (d.get("values") or [None])[0]
    return v


def line(tag, v):
    if v is None:
        print("  %-22s --" % tag)
        return
    print("  %-22s raw=%-4s %5.2f V  %s" % (tag, v, v * 11.5 / 255.0, "#" * (v // 8)))


print("idle, before any load")
for i in range(3):
    line("idle %d" % i, batt())
    time.sleep(0.8)

print("\ncommanding drive forward, sampling while it should be moving")
call(a="drive", f=1, s=3)
for i in range(6):
    line("driving %d" % i, batt())
    time.sleep(0.5)
call(a="stop")

print("\nafter stopping")
for i in range(3):
    line("recovered %d" % i, batt())
    time.sleep(0.8)

print("\ncommanding hip sit, sampling")
call(a="hip", v=8)
for i in range(5):
    line("hip %d" % i, batt())
    time.sleep(0.7)
call(a="hip", v=4)

print("\nA pack that cannot turn the motors shows a clear dip under load.")
print("A rail that stays flat means the power is fine and the fault is")
print("elsewhere in the base module.")
