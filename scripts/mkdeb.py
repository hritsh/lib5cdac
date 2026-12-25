#!/usr/bin/env python3
"""Build the daemon's .deb: mkdeb.py VERSION OUT.deb. The program goes to /var; the nearly full
/ only gets a small launchd plist."""
import io, os, sys, tarfile, time
version, out = sys.argv[1:3]
now = int(time.time())
files = {"var/lib5cdac/5cdacd": ("build/5cdacd", 0o755),
         "Library/LaunchDaemons/io.github.hritsh.5cdacd.plist": ("package/io.github.hritsh.5cdacd.plist", 0o644)}

def add(t, name, data=b"", mode=0o644, kind=tarfile.REGTYPE):
    i = tarfile.TarInfo("./" + name)
    i.size, i.mode, i.type, i.mtime = len(data), mode, kind, now
    i.uname, i.gname = "root", "wheel"
    t.addfile(i, io.BytesIO(data))

def tar(fill):
    b = io.BytesIO()
    with tarfile.open(fileobj=b, mode="w:gz", format=tarfile.GNU_FORMAT) as t:
        fill(t)
    return b.getvalue()

def data(t):
    for d in ("var", "var/lib5cdac", "Library", "Library/LaunchDaemons"):
        add(t, d, mode=0o755, kind=tarfile.DIRTYPE)
    for name, (src, mode) in files.items():
        add(t, name, open(src, "rb").read(), mode)

def control(t):
    size = sum(os.path.getsize(s) for s, _ in files.values()) // 1024 + 1
    add(t, "control", open("package/control").read().replace("@VERSION@", version).replace("@SIZE@", str(size)).encode())
    for s in ("postinst", "prerm"):
        add(t, s, open("package/" + s, "rb").read(), 0o755)

with open(out, "wb") as f:
    f.write(b"!<arch>\n")
    for name, body in (("debian-binary", b"2.0\n"), ("control.tar.gz", tar(control)), ("data.tar.gz", tar(data))):
        f.write(f"{name:<16}{now:<12}{0:<6}{0:<6}{'100644':<8}{len(body):<10}`\n".encode() + body + (b"\n" if len(body) % 2 else b""))
