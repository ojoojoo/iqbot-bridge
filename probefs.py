"""List the robot's filesystem, looking for where recorded messages land."""
import json
import os
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()


def j(path):
    try:
        with urllib.request.urlopen("http://%s%s" % (H, path), timeout=60) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": str(e)}


st = j("/api/state")
print("linked:", st.get("linked"), " fw:", st.get("fw"), " uptime:", st.get("uptime"))
if not st.get("linked"):
    print("not linked - trying connect")
    print(j("/api/connect"))

for p in ("", "/", "messages", "msg", "sounds", "audio", "voice",
          "programs", "pictures", "photo", "images"):
    d = j("/api/dir?path=" + urllib.parse.quote(p))
    if d.get("ok"):
        names = [e["name"] + ("/" if e.get("type") == 2 else "")
                 for e in d.get("entries", []) if e["name"] not in (".", "..")]
        print("%-10s OK   %s" % (repr(p), names[:24] if names else "(empty)"))
    else:
        print("%-10s --   %s" % (repr(p), (d.get("note") or "")[:60]))
