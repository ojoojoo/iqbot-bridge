"""The drive command is accepted but the robot does not move. Why?

Four candidates, checked in order of how likely they are to be the answer:
battery under the motors' threshold, the firmware's own avoidance refusing
to drive into something, the hip being sat down, or the speed value.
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


def reg(m, r):
    return (call(a="reg", m=m, r=r).get("values") or [None])[0]


s = sensors()
mind, body = s.get("mind"), s.get("body")
print("BATTERY")
print("  mind (logic)  raw=%s  %s%%   thresholds: min 140 low 150 good 160"
      % (mind, s.get("mindpc")))
print("  body (motors) raw=%s  %s%%   thresholds: min 115 low 135 good 150"
      % (body, s.get("bodypc")))
if isinstance(body, int):
    if body < 115:
        print("  >>> MOTOR PACK IS BELOW MINIMUM. It cannot drive. Charge it.")
    elif body < 135:
        print("  >>> motor pack is LOW. Logic still runs; motors may not turn.")
    else:
        print("  motor pack looks adequate.")
if isinstance(mind, int) and isinstance(body, int):
    print("  approx volts: mind %.2f V, body %.2f V"
          % (mind * 6.3 / 255.0, body * 11.5 / 255.0))

print("\nSONAR  l=%s c=%s r=%s   (0 = nothing in range)"
      % (s.get("l"), s.get("c"), s.get("r")))
print("base reg 5 =", reg(2, 5), " (bit0 avoidance, bit1 sonar power)")
print("temperature:", s.get("temp"))

print("\nTEST 1: avoidance OFF, full speed, 1.5s  -- WATCH THE WHEELS")
call(a="base5", bit=1, on=0)
time.sleep(0.4)
print("  base5 now", reg(2, 5))
print("  drive ->", call(a="drive", f=1, s=3).get("ok"))
time.sleep(1.5)
call(a="stop")

time.sleep(2)

print("\nTEST 2: avoidance ON, full speed, 1.5s  -- WATCH THE WHEELS")
call(a="base5", bit=1, on=1)
time.sleep(0.4)
print("  base5 now", reg(2, 5))
print("  drive ->", call(a="drive", f=1, s=3).get("ok"))
time.sleep(1.5)
call(a="stop")

time.sleep(2)

print("\nTEST 3: spin in place, to prove the motors work at all")
print("  spin ->", call(a="spin", cw=1, v=90).get("ok"))
time.sleep(2.5)
call(a="stop")

print("\nleaving avoidance ON, base5 =", reg(2, 5))
