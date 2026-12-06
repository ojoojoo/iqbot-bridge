"""Watch free heap across repeated picture reads, looking for a leak."""
import json
import os
import time
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()


def heap():
    d = json.load(urllib.request.urlopen("http://%s/api/state" % H, timeout=25))
    return d.get("heap"), d.get("uptime")


def grab(name):
    url = "http://%s/api/raw?path=%s" % (H, urllib.parse.quote("pictures/" + name))
    t = time.time()
    d = urllib.request.urlopen(url, timeout=150).read()
    return len(d), time.time() - t


h, u = heap()
print("idle before      : heap %s  uptime %s" % (h, u))
time.sleep(5)
h, u = heap()
print("after 5s settle  : heap %s" % h)

for i, name in enumerate(("pict0004.jpg", "pict0005.jpg", "pict0006.jpg"), 1):
    n, secs = grab(name)
    time.sleep(4)
    h, u = heap()
    print("read %d (%5d B, %4.1fs) -> heap %s" % (i, n, secs, h))

time.sleep(15)
h, u = heap()
print("after 15s settle : heap %s  uptime %s" % (h, u))
