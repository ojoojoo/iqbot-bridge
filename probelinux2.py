"""Second pass: what runs at boot, and is there a writable hook into it."""
import json
import os
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()


def j(path):
    try:
        with urllib.request.urlopen("http://%s%s" % (H, path), timeout=90) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": "%s: %s" % (type(e).__name__, e)}


for d in ["/etc/rc.d", "/proc/tty/driver", "/idroid", "/idroid/firmware",
          "/bin", "/sbin", "/mnt", "/mnt/disk"]:
    r = j("/api/dir?path=" + urllib.parse.quote(d))
    if r.get("ok"):
        names = sorted(e["name"] + ("/" if e.get("type") == 2 else "")
                       for e in r.get("entries", []) if e["name"] not in (".", ".."))
        print("\n%-18s %d entries" % (d, len(names)))
        print("   " + "  ".join(names[:50]))
    else:
        print("\n%-18s --  %s" % (d, (r.get("note") or "")[:60]))

print("\n================ FILES ================")
for f in ["/etc/rc.d/rcS", "/proc/tty/driver/ttyMX", "/etc/securetty",
          "/etc/passwd", "/idroid/compile_up", "/etc/modules.conf"]:
    r = j("/api/get?path=" + urllib.parse.quote(f))
    print("\n---- %s" % f)
    if not r.get("ok"):
        print("     unreadable: %s" % (r.get("note") or "")[:60])
        continue
    text = (r.get("text") or "")
    if not text.strip():
        print("     empty")
        continue
    for line in text.splitlines()[:40]:
        print("     " + line[:120])
