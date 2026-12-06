"""Is the bridge alive anywhere? Check DNS, ICMP, and the AP fallback.

For when the robot stops answering and you want to know which layer broke:
name resolution, the network, or the HTTP server on the ESP32.

The numeric address is resolved from IQBOT_HOST, or taken from IQBOT_IP if
you set it. Nothing about a particular home network is written down here.
"""
import json
import os
import socket
import subprocess
import sys
import urllib.request

H = (os.environ.get("IQBOT_HOST") or "iqbot.domain.local").strip()
AP = "192.168.4.1"          # the ESP32's own access point, same on every board

print("=== dns ===")
ip = (os.environ.get("IQBOT_IP") or "").strip()
try:
    resolved = socket.gethostbyname(H)
    print(" ", H, "->", resolved)
    ip = ip or resolved
except Exception as e:                          # noqa: BLE001
    print("  lookup failed:", e)

if not ip:
    print("  no address to try; set IQBOT_IP to probe one directly")

print("=== icmp ===")
if ip:
    flag = "-n" if sys.platform.startswith("win") else "-c"
    try:
        r = subprocess.run(["ping", flag, "2", ip],
                           capture_output=True, text=True, timeout=30)
        for line in r.stdout.splitlines():
            if any(k in line for k in ("Reply", "bytes from", "Lost",
                                       "loss", "unreachable")):
                print("  " + line.strip())
    except Exception as e:                      # noqa: BLE001
        print("  ping failed:", e)

print("=== http ===")
targets = ["http://%s/api/state" % H]
if ip:
    targets.append("http://%s/api/state" % ip)
targets.append("http://%s/api/state" % AP)

for target in targets:
    try:
        d = json.load(urllib.request.urlopen(target, timeout=8))
        print("  OK %-40s fw=%s linked=%s uptime=%s"
              % (target, d.get("fw"), d.get("linked"), d.get("uptime")))
    except Exception as e:                      # noqa: BLE001
        print("  -- %-40s %s" % (target, type(e).__name__))
