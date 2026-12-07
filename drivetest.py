"""Does the robot's own avoidance behaviour block commanded driving?

Enabling base register 5 bit 0 was meant to add a reflex. If the firmware
treats it as a mode that owns the base module, commanded drives will be
ignored while it is on. This drives forward briefly with avoidance on,
then with it off, and reports the sonar each time so a refusal can be told
apart from a command that was accepted and did nothing.

WATCH THE ROBOT. It moves for one second at a time.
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


def sensors():
    try:
        with urllib.request.urlopen("http://%s/api/sensors" % H, timeout=30) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": type(e).__name__}


def base5():
    return (call(a="reg", m=2, r=5).get("values") or [None])[0]


def attempt(label):
    s = sensors()
    print("  sonar l=%s c=%s r=%s   base5=%s" %
          (s.get("l"), s.get("c"), s.get("r"), base5()))
    d = call(a="drive", f=1, s=2)
    print("  drive command -> ok=%s %s" % (d.get("ok"), d.get("note") or ""))
    time.sleep(1.2)
    call(a="stop")
    print("  [%s] did it move?" % label)


print("=== avoidance ON (bit 1), sonar powered (bit 2) ===")
call(a="base5", bit=2, on=1)
call(a="base5", bit=1, on=1)
time.sleep(0.5)
attempt("avoidance ON")

time.sleep(2)

print("\n=== avoidance OFF, sonar still powered ===")
call(a="base5", bit=1, on=0)
time.sleep(0.5)
attempt("avoidance OFF")

time.sleep(2)

print("\n=== both bits OFF (how it ran yesterday) ===")
call(a="base5", bit=2, on=0)
time.sleep(0.5)
attempt("both OFF")

print("\nleaving base5 =", base5())
