"""Read one program slot off the robot through the bridge: getslot.py <n>"""
import json
import os
import sys
import urllib.parse
import urllib.request

host = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()
n = sys.argv[1] if len(sys.argv) > 1 else "1"
path = "programs/program%s.c" % n
url = "http://%s/api/get?path=%s" % (host, urllib.parse.quote(path))

with urllib.request.urlopen(url, timeout=60) as r:
    d = json.load(r)

print("ok:", d.get("ok"), "bytes:", d.get("bytes"), "note:", d.get("note", ""))
print("-" * 60)
sys.stdout.write(d.get("text", ""))
