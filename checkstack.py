"""Report what the local AI stack looks like: Ollama, and the studio app's version."""
import json
import os
import urllib.request

print("=== OLLAMA ===")
for p in ("/api/version", "/api/tags"):
    try:
        d = json.load(urllib.request.urlopen("http://localhost:11434" + p, timeout=20))
        if p == "/api/tags":
            for m in d.get("models", []):
                print("   %-42s %6.1f GB  %s" % (
                    m.get("name"), m.get("size", 0) / 1e9,
                    (m.get("details") or {}).get("parameter_size", "")))
        else:
            print("   version:", d.get("version"))
    except Exception as e:
        print("  ", p, "ERR", e)

APP = r"I:\Uncensored-Local-Studio-main"
print()
print("=== STUDIO APP ===")
print("   exists:", os.path.isdir(APP))
if os.path.isdir(APP):
    print("   top level:", sorted(os.listdir(APP))[:25])
    for rel in ("package.json", "app/package.json", "src-tauri/tauri.conf.json",
                "app/src-tauri/tauri.conf.json", "README.md", "app/README.md"):
        p = os.path.join(APP, rel)
        if not os.path.isfile(p):
            continue
        try:
            txt = open(p, encoding="utf-8", errors="replace").read()
        except OSError:
            continue
        print("   --", rel)
        if rel.endswith(".json"):
            try:
                j = json.loads(txt)
                for k in ("name", "version", "productName", "repository", "homepage"):
                    if k in j:
                        print("      %s = %s" % (k, j[k]))
                pkg = j.get("package") or {}
                for k in ("productName", "version"):
                    if k in pkg:
                        print("      package.%s = %s" % (k, pkg[k]))
            except Exception as e:
                print("      (unparsed)", e)
        else:
            for line in txt.splitlines()[:12]:
                if line.strip():
                    print("      ", line.strip()[:110])
