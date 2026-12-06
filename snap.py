"""Take a photo with the robot's camera and pull it off, via the bridge.

    snap.py [outfile.jpg]

Brain register 3 takes 0x01 to shoot; register 5 then holds the index of
the newest file in pictures/. The file transfer capability does the rest,
so this needs no video streaming at all.
"""
import base64
import json
import os
import sys
import time
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()
OUT = sys.argv[1] if len(sys.argv) > 1 else "snap.jpg"


def j(path):
    with urllib.request.urlopen("http://%s%s" % (H, path), timeout=90) as r:
        return json.load(r)


before = j("/api/cmd?a=reg&m=0&r=5").get("values", [None])[0]
print("last picture index before:", before)

print("shooting...")
print("  trigger:", j("/api/cmd?a=reg&m=0&r=3"
                      if False else "/api/cmd?a=reg&m=0&r=3&v=1"))

idx = before
for _ in range(20):
    time.sleep(1.0)
    st = j("/api/cmd?a=reg&m=0&r=3").get("values", [None])[0]
    idx = j("/api/cmd?a=reg&m=0&r=5").get("values", [None])[0]
    print("   cmd status %s, picture index %s" % (st, idx))
    if st == 0 and idx != before:
        break

if idx in (None, before):
    print("no new picture appeared")
    sys.exit(1)

name = "pictures/pict%04d.jpg" % idx
print("fetching", name)

# /api/raw, never /api/get. The buffered endpoint builds the whole reply in
# RAM and closes the connection partway through a 30 kB photo; the streaming
# one hands out 512-byte chunks as they arrive and delivers it every time.
with urllib.request.urlopen(
        "http://%s/api/raw?path=%s" % (H, urllib.parse.quote(name)),
        timeout=180) as r:
    blob = r.read()

open(OUT, "wb").write(blob)
print("wrote %s, %d bytes, starts %s" % (OUT, len(blob), blob[:4].hex()))
print("valid JPEG:", blob[:2] == b"\xff\xd8" and blob[-2:] == b"\xff\xd9")
