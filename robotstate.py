"""Commands return ok and nothing moves. Read the robot's actual state.

Nothing is actuating - not even a spin - so the base is being told and not
obeying. The things that can put it in that state: the hip sat down, a
sleep mode, a power mode, or a user program still running and holding the
module.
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


def reg(m, r):
    d = call(a="reg", m=m, r=r)
    return (d.get("values") or [None])[0] if d.get("ok") else "ERR:" + str(d.get("note"))


print("BRAIN   (module 0)")
print("  1 basic behaviour :", reg(0, 1))
print("  2 user program    :", reg(0, 2), " (write-only, may read oddly)")
print("  3 command         :", reg(0, 3))
print("  4 program index   :", reg(0, 4))
print("  6 version         :", reg(0, 6))
print(" 10 sleep           :", reg(0, 10))

print("\nHEAD    (module 1)")
print("  8 basic behaviour :", reg(1, 8))
print(" 10 sleep           :", reg(1, 10))

print("\nBASE    (module 2)")
print("  5 basic behaviour :", reg(2, 5), " (bit0 avoidance, bit1 sonar)")
print("  9 hip             :", reg(2, 9), " (4 = stand, 8 = sit)")

print("\nMOTHERBOARD (module 3)")
print("  7 battery mind    :", reg(3, 7))
print("  8 battery body    :", reg(3, 8))
print(" 10 power mode      :", reg(3, 10))

print("\n--- recovery attempts, WATCH THE ROBOT ---")

print("\n1. stop any running user program")
print("   ->", call(a="prog", act="stop"))
time.sleep(1.5)

print("\n2. stand up at the hip")
print("   ->", call(a="hip", v=4).get("ok"))
time.sleep(3)
print("   hip reads:", reg(2, 9))

print("\n3. clear base basic behaviour entirely (no avoidance, no sonar)")
print("   ->", call(a="reg", m=2, r=5, v=0).get("ok"))
time.sleep(0.5)
print("   base5 reads:", reg(2, 5))

print("\n4. spin now -- DOES IT TURN?")
print("   ->", call(a="spin", cw=1, v=90).get("ok"))
time.sleep(3)
call(a="stop")

print("\n5. drive forward 1.5s -- DOES IT ROLL?")
print("   ->", call(a="drive", f=1, s=3).get("ok"))
time.sleep(1.5)
call(a="stop")
