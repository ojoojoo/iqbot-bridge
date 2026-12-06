"""Read the Brain's Linux configuration, looking for why the UART is silent.

Read-only. Writes nothing to the robot. Everything here is a plain file
read through the bridge's existing /api/get, which escapes /mnt/disk when
given an absolute path.

What we are trying to settle:
  * is the RJ12 UART even attached to this processor, or to the 8-bit
    motherboard MCU whose firmware we cannot touch
  * is a serial console configured and disabled, or absent entirely
  * is the root filesystem writable, which decides whether enabling it is
    even possible
"""
import json
import os
import urllib.parse
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()

FILES = [
    ("/proc/cmdline", "kernel args - a console=ttyS0 here would be decisive"),
    ("/proc/cpuinfo", "what this processor actually is"),
    ("/proc/tty/drivers", "which tty drivers the kernel has"),
    ("/proc/mounts", "is the root filesystem read-only"),
    ("/etc/inittab", "a getty on a serial port, perhaps commented out"),
    ("/etc/fstab", ""),
    ("/etc/profile", ""),
    ("/etc/rc.local", ""),
    ("/proc/version", "kernel build"),
    ("/proc/interrupts", "is a serial irq registered and counting"),
]

DIRS = ["/", "/etc", "/dev", "/etc/init.d", "/idroid", "/var/log", "/proc/tty"]


def j(path):
    try:
        with urllib.request.urlopen("http://%s%s" % (H, path), timeout=90) as r:
            return json.load(r)
    except Exception as e:                      # noqa: BLE001
        return {"ok": False, "note": "%s: %s" % (type(e).__name__, e)}


st = j("/api/state")
print("bridge %s linked=%s" % (st.get("fw"), st.get("linked")))
if not st.get("linked"):
    print("not linked - switch the robot on first")
    raise SystemExit(1)

print("\n================ DIRECTORIES ================")
for d in DIRS:
    r = j("/api/dir?path=" + urllib.parse.quote(d))
    if r.get("ok"):
        names = sorted(e["name"] + ("/" if e.get("type") == 2 else "")
                       for e in r.get("entries", []) if e["name"] not in (".", ".."))
        print("\n%-14s %d entries" % (d, len(names)))
        print("   " + "  ".join(names[:40]))
    else:
        print("\n%-14s --  %s" % (d, (r.get("note") or "")[:70]))

print("\n================ FILES ================")
for f, why in FILES:
    r = j("/api/get?path=" + urllib.parse.quote(f))
    print("\n---- %s %s" % (f, ("(%s)" % why) if why else ""))
    if not r.get("ok"):
        print("     unreadable: %s" % (r.get("note") or "")[:70])
        continue
    text = (r.get("text") or "").strip()
    if not text:
        print("     empty")
        continue
    for line in text.splitlines()[:30]:
        print("     " + line[:120])
