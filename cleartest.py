"""Does clearing a picture free the robot's camera again?

Register 5 answers 254 for 'too many pictures'. The file protocol has no
delete, only truncate-to-zero, so the directory entry survives. This asks
whether the robot counts bytes or entries. Everything is archived first by
archivepics.py, so the picture sacrificed here is already on disk.
"""
import json
import os
import time
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()
VICTIM = "pict0030.jpg"


def j(path):
    with urllib.request.urlopen("http://%s%s" % (H, path), timeout=90) as r:
        return json.load(r)


def reg(m, r, v=None):
    q = "a=reg&m=%d&r=%d" % (m, r)
    if v is not None:
        q += "&v=%d" % v
    return j("/api/cmd?" + q)


def shoot():
    print("   shutter:", reg(0, 3, 1))
    for _ in range(15):
        time.sleep(1.5)
        st = reg(0, 3).get("values", [None])[0]
        ix = reg(0, 5).get("values", [None])[0]
        if st == 0:
            return ix
    return None


local = os.path.join(os.path.dirname(os.path.abspath(__file__)), "camera-roll", VICTIM)
print("archived copy of %s exists: %s (%s bytes)"
      % (VICTIM, os.path.exists(local),
         os.path.getsize(local) if os.path.exists(local) else 0))
if not os.path.exists(local):
    raise SystemExit("not archived - refusing to clear it")

print("\n1. before")
print("   picture index reg 0/5 :", reg(0, 5).get("values"))
d = j("/api/dir?path=pictures")
names = [e["name"] for e in d.get("entries", []) if e["name"] not in (".", "..")]
print("   files in pictures/    :", len(names))

print("\n2. shoot with the store full")
print("   index ->", shoot())

print("\n3. clearing %s" % VICTIM)
print("  ", j("/api/clear?confirm=1&path=" + urllib.parse.quote("pictures/" + VICTIM)))

d = j("/api/dir?path=pictures")
names = [e["name"] for e in d.get("entries", []) if e["name"] not in (".", "..")]
print("   files in pictures/ now:", len(names), "- entry still present:", VICTIM in names)

print("\n4. shoot again")
ix = shoot()
print("   index ->", ix)
if ix == 254:
    print("\nVERDICT: truncating does not free the camera. The robot counts")
    print("         directory entries, not bytes, and nothing we can send")
    print("         over this protocol removes an entry.")
elif ix is None:
    print("\nVERDICT: no clear answer - the command never reported ready.")
else:
    print("\nVERDICT: clearing works. The camera is usable again, picture %s." % ix)
