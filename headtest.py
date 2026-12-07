"""The head's own senses: touch, sound direction, and the sound follower.

Head register 9 carries both - bit 0 is touch, bits 1-3 are which of seven
directions a sound came from - and it CLEARS ON READ, so each poll reports
what happened since the last one.

Head register 8 is the head's basic-behaviour mask: bit 7 turns on the
sound follower, which makes the head turn toward a noise by itself.
"""
import json
import os
import time
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()

WHERE = {0: "nowhere", 1: "behind", 2: "far left", 3: "left",
         4: "straight ahead", 5: "right", 6: "far right", 7: "behind"}


def call(**p):
    try:
        with urllib.request.urlopen(
                "http://%s/api/cmd?%s" % (H, urllib.parse.urlencode(p)),
                timeout=30) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": type(e).__name__}


def reg(m, r):
    return (call(a="reg", m=m, r=r).get("values") or [None])[0]


print("head reg 8 (basic behaviour mask) :", reg(1, 8))
print("head reg 9 (touch + sound)        :", reg(1, 9))

cur = reg(1, 8) or 0
new = cur | 0x80 | 0x40          # sound follower + microphone input
print("\nenabling sound follower + mic: %s -> %s" % (cur, new))
print("  write:", call(a="reg", m=1, r=8, v=new).get("ok"))
print("  reads back:", reg(1, 8))

print("\nPolling for 20 seconds - CLAP or TOUCH THE HEAD now")
for i in range(20):
    v = reg(1, 9)
    if v:
        touched = bool(v & 1)
        where = WHERE.get((v >> 1) & 7, "?")
        if touched or where != "nowhere":
            print("  %2ds  raw=%-4s touched=%-5s sound from %s"
                  % (i, v, touched, where))
    time.sleep(1.0)
print("done")
