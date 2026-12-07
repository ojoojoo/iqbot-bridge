"""Prove each capability on the real robot before exposing it to the model.

Nothing here is guesswork: every call matches a handler in IqbotBridge.ino.
"""
import json
import os
import time
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()


def call(label, **params):
    q = urllib.parse.urlencode(params)
    try:
        with urllib.request.urlopen(
                "http://%s/api/cmd?%s" % (H, q), timeout=30) as r:
            d = json.load(r)
    except Exception as e:                      # noqa: BLE001
        d = {"ok": False, "note": type(e).__name__}
    print("  %-34s %-28s %s" % (label, q, "OK" if d.get("ok") else "FAIL " + str(d.get("note"))))
    return d


print("chassis / nav lights")
call("body lights ON", a="lights", v=1)
time.sleep(2.5)
call("body lights OFF", a="lights", v=2)
time.sleep(1)
call("body lights ON again", a="lights", v=1)

print("\neye and ear LEDs")
call("everything on", a="led", m=255, mode="on")
time.sleep(2)
call("blink both ears", a="led", m=17, mode="blink")
time.sleep(2)

print("\ntool power")
call("left tool ON", a="tool", left=1, on=1)
time.sleep(2)
call("right tool ON", a="tool", left=0, on=1)
time.sleep(2)
call("left tool OFF", a="tool", left=1, on=0)
call("right tool OFF", a="tool", left=0, on=0)

print("\nsonar power and the robot's own obstacle avoidance")
call("sonar power ON  (bit 2)", a="base5", bit=2, on=1)
call("avoidance ON    (bit 1)", a="base5", bit=1, on=1)
d = call("read base reg 5", a="reg", m=2, r=5)
print("     base5 value now:", (d.get("values") or [None])[0])

print("\nhip")
call("sit", a="hip", v=8)
time.sleep(3)
call("stand", a="hip", v=4)

print("\nlcd backlight control")
call("lcd on", a="lcdctl", v=16)
