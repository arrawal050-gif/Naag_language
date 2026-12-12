#!/usr/bin/env python3
"""N.A.A.G. Release Packager & SHA-256 Checksum Generator.

Builds reproducible portable archives from compiled binaries and writes
release/SHA256SUMS.txt + release/RELEASE_MANIFEST.json.
"""

import hashlib
import json
import os
import platform
import zipfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
RELEASE_DIR = os.path.join(ROOT, "release")
VERSION = "1.0.0-rc.1"


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def add_tree(zf: zipfile.ZipFile, src_dir: str, arc_prefix: str):
    if not os.path.isdir(src_dir):
        return
    for root, dirs, files in os.walk(src_dir):
        dirs[:] = sorted(d for d in dirs if d not in ("__pycache__", ".git", "node_modules"))
        for fn in sorted(files):
            if fn.endswith((".ngc", ".o", ".obj")):
                continue
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, src_dir).replace("\\", "/")
            arc = f"{arc_prefix}/{rel}"
            zi = zipfile.ZipInfo(filename=arc, date_time=(2026, 12, 8, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            with open(full, "rb") as f:
                zf.writestr(zi, f.read())


def build_win64_portable() -> str:
    os.makedirs(RELEASE_DIR, exist_ok=True)
    out_zip = os.path.join(RELEASE_DIR, f"naag-{VERSION}-win64-portable.zip")
    nvm = os.path.join(ROOT, "bin", "nvm.exe")
    studio = os.path.join(ROOT, "bin", "naag_idle.exe")
    if not os.path.isfile(nvm) or not os.path.isfile(studio):
        raise FileNotFoundError("Missing bin/nvm.exe or bin/naag_idle.exe. Run build.bat first.")

    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for exe_name, exe_path in [("bin/nvm.exe", nvm), ("bin/naag_idle.exe", studio)]:
            zi = zipfile.ZipInfo(filename=exe_name, date_time=(2026, 12, 8, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            zf.writestr(zi, open(exe_path, "rb").read())
        add_tree(zf, os.path.join(ROOT, "Doc"), "Doc")
        add_tree(zf, os.path.join(ROOT, "assets"), "assets")
        add_tree(zf, os.path.join(ROOT, "examples"), "examples")
        add_tree(zf, os.path.join(ROOT, "resources"), "resources")
        add_tree(zf, os.path.join(ROOT, "website"), "website")
        add_tree(zf, os.path.join(ROOT, "vscode-naag"), "vscode-naag")
        for extra in ("README.md", "LICENSE.txt"):
            ep = os.path.join(ROOT, extra)
            if os.path.isfile(ep):
                zi = zipfile.ZipInfo(filename=extra, date_time=(2026, 12, 8, 0, 0, 0))
                zi.compress_type = zipfile.ZIP_DEFLATED
                zf.writestr(zi, open(ep, "rb").read())
    return out_zip


def write_checksums():
    sums = []
    artifacts = []
    for fn in sorted(os.listdir(RELEASE_DIR)):
        if fn in ("SHA256SUMS.txt", "RELEASE_MANIFEST.json"):
            continue
        fp = os.path.join(RELEASE_DIR, fn)
        if os.path.isfile(fp):
            digest = sha256_file(fp)
            sums.append(f"{digest}  {fn}")
            artifacts.append({
                "file": fn,
                "size_bytes": os.path.getsize(fp),
                "sha256": digest,
            })
    with open(os.path.join(RELEASE_DIR, "SHA256SUMS.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(sums) + "\n")
    manifest = {
        "version": VERSION,
        "build_host": platform.system(),
        "signing_status": "unsigned (Authenticode/GPG release signing certificate not configured locally)",
        "artifacts": artifacts,
    }
    with open(os.path.join(RELEASE_DIR, "RELEASE_MANIFEST.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(manifest, f, indent=2)
    print(f"Generated {len(artifacts)} release artifact checksum(s) in release/SHA256SUMS.txt")


if __name__ == "__main__":
    if os.name == "nt":
        build_win64_portable()
    write_checksums()
