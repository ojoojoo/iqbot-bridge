"""Upload a C-like source file into a program slot, through the bridge.

    putslot.py <slot> <file> [--overwrite]

Without --overwrite an occupied slot is refused by the bridge and nothing
is written, which is what keeps the existing programs safe.
"""
import json
import os
import sys
import urllib.parse
import urllib.request

host = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()
slot = sys.argv[1]
src_file = sys.argv[2]
over = 1 if "--overwrite" in sys.argv[3:] else 0

body = open(src_file, "rb").read()
path = "programs/program%s.c" % slot
url = "http://%s/api/put?path=%s&overwrite=%d" % (host, urllib.parse.quote(path), over)

req = urllib.request.Request(url, data=body, method="POST")
req.add_header("Content-Type", "text/plain")
with urllib.request.urlopen(req, timeout=90) as r:
    print("PUT ", json.load(r))
