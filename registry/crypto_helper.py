#!/usr/bin/env python3
"""N.A.A.G. Cryptographic Package Integrity & Signing Helper.

Uses maintained OpenSSL/cryptography primitives (SHA-256 and Ed25519).
Never implements cryptographic algorithms from scratch.
"""

import argparse
import base64
import hashlib
import json
import os
import posixpath
import shutil
import stat
import sys
import tempfile
import zipfile

try:
    from cryptography.exceptions import InvalidSignature
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric.ed25519 import (
        Ed25519PrivateKey,
        Ed25519PublicKey,
    )
    HAS_CRYPTOGRAPHY = True
except ImportError:
    HAS_CRYPTOGRAPHY = False


def _require_cryptography():
    if not HAS_CRYPTOGRAPHY:
        raise RuntimeError(
            "Python 'cryptography' package is required for Ed25519 signing/verification. "
            "Install with: python -m pip install cryptography"
        )

EXCLUDED_DIRS = {
    ".git",
    ".hg",
    ".svn",
    "build",
    "build_cmake",
    "packages",
    "naag_packages",
    "__pycache__",
    "node_modules",
    ".vs",
    ".vscode",
}
EXCLUDED_EXTS = {".ngc", ".exe", ".dll", ".so", ".dylib", ".o", ".obj", ".a", ".lib", ".pdb"}
EXCLUDED_FILES = {".env", ".env.local", "credentials.json", "naag-lock.json"}

MAX_ARCHIVE_FILES = 500
MAX_FILE_BYTES = 10 * 1024 * 1024       # 10 MB per file
MAX_TOTAL_BYTES = 32 * 1024 * 1024      # 32 MB total uncompressed


def sha256_bytes(data: bytes) -> str:
    return "sha256:" + hashlib.sha256(data).hexdigest()


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return "sha256:" + h.hexdigest()


def is_safe_archive_member(name: str) -> bool:
    if not name or "\\" in name or name.startswith("/") or ":" in name:
        return False
    norm = posixpath.normpath(name)
    if norm.startswith("..") or norm == "." or norm.startswith("/"):
        return False
    parts = norm.split("/")
    if any(p in ("", ".", "..") for p in parts):
        return False
    return True


def iter_package_files(pkg_dir: str):
    pkg_abs = os.path.abspath(pkg_dir)
    collected = []
    for root, dirs, files in os.walk(pkg_abs, followlinks=False):
        dirs[:] = sorted(d for d in dirs if d not in EXCLUDED_DIRS and not os.path.islink(os.path.join(root, d)))
        for fn in sorted(files):
            if fn in EXCLUDED_FILES:
                continue
            _, ext = os.path.splitext(fn)
            if ext.lower() in EXCLUDED_EXTS:
                continue
            full = os.path.join(root, fn)
            if os.path.islink(full):
                continue
            rel = os.path.relpath(full, pkg_abs).replace("\\", "/")
            if not is_safe_archive_member(rel):
                continue
            collected.append((rel, full))
    collected.sort(key=lambda x: x[0])
    return collected


def sha256_dir(pkg_dir: str) -> str:
    h = hashlib.sha256()
    for rel, full in iter_package_files(pkg_dir):
        h.update(rel.encode("utf-8"))
        h.update(b"\x00")
        with open(full, "rb") as f:
            data = f.read()
        h.update(str(len(data)).encode("ascii"))
        h.update(b"\x00")
        h.update(data)
        h.update(b"\n")
    return "sha256:" + h.hexdigest()


def pack_package(pkg_dir: str, out_ngpkg: str) -> dict:
    manifest_path = os.path.join(pkg_dir, "naag-package.json")
    if not os.path.isfile(manifest_path):
        raise ValueError("Missing naag-package.json in package directory")
    manifest = json.load(open(manifest_path, "r", encoding="utf-8"))
    files = iter_package_files(pkg_dir)
    if len(files) > MAX_ARCHIVE_FILES:
        raise ValueError(f"Package exceeds max file count ({MAX_ARCHIVE_FILES})")

    total = 0
    file_hashes = {}
    with zipfile.ZipFile(out_ngpkg, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for rel, full in files:
            sz = os.path.getsize(full)
            if sz > MAX_FILE_BYTES:
                raise ValueError(f"File '{rel}' exceeds max size ({MAX_FILE_BYTES} bytes)")
            total += sz
            if total > MAX_TOTAL_BYTES:
                raise ValueError(f"Package exceeds max uncompressed size ({MAX_TOTAL_BYTES} bytes)")
            data = open(full, "rb").read()
            file_hashes[rel] = sha256_bytes(data)
            zi = zipfile.ZipInfo(filename=rel, date_time=(2026, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = 0o644 << 16
            zf.writestr(zi, data)

    digest = sha256_file(out_ngpkg)
    return {
        "name": manifest.get("name", ""),
        "version": manifest.get("version", ""),
        "archive_sha256": digest,
        "dir_sha256": sha256_dir(pkg_dir),
        "file_count": len(files),
    }


def unpack_package(ngpkg_path: str, dest_dir: str) -> None:
    if not os.path.isfile(ngpkg_path):
        raise ValueError(f"Archive not found: {ngpkg_path}")

    parent = os.path.dirname(os.path.abspath(dest_dir))
    os.makedirs(parent, exist_ok=True)
    stage_dir = tempfile.mkdtemp(prefix=".naag_stage_", dir=parent)
    try:
        with zipfile.ZipFile(ngpkg_path, "r") as zf:
            infos = zf.infolist()
            if len(infos) > MAX_ARCHIVE_FILES:
                raise ValueError("Archive exceeds maximum allowed file count")
            seen = set()
            total_uncompressed = 0
            for info in infos:
                if info.is_dir():
                    continue
                if not is_safe_archive_member(info.filename):
                    raise ValueError(f"Unsafe archive entry path rejected: {info.filename}")
                if info.filename in seen:
                    raise ValueError(f"Duplicate archive entry rejected: {info.filename}")
                seen.add(info.filename)

                mode = (info.external_attr >> 16) & 0o170000
                if mode == stat.S_IFLNK:
                    raise ValueError(f"Symlink archive entry rejected: {info.filename}")

                if info.file_size > MAX_FILE_BYTES:
                    raise ValueError(f"Archive entry too large: {info.filename}")
                total_uncompressed += info.file_size
                if total_uncompressed > MAX_TOTAL_BYTES:
                    raise ValueError("Archive exceeds maximum total uncompressed size (zip bomb guard)")

                target = os.path.abspath(os.path.join(stage_dir, info.filename))
                if not target.startswith(os.path.abspath(stage_dir) + os.sep):
                    raise ValueError(f"Archive extraction escape detected: {info.filename}")
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with zf.open(info, "r") as src, open(target, "wb") as dst:
                    written = 0
                    while True:
                        chunk = src.read(65536)
                        if not chunk:
                            break
                        written += len(chunk)
                        if written > MAX_FILE_BYTES:
                            raise ValueError(f"Actual uncompressed size exceeded limit: {info.filename}")
                        dst.write(chunk)

        if not os.path.isfile(os.path.join(stage_dir, "naag-package.json")):
            raise ValueError("Extracted archive missing naag-package.json")

        backup_dir = None
        dest_abs = os.path.abspath(dest_dir)
        if os.path.exists(dest_abs):
            backup_dir = tempfile.mkdtemp(prefix=".naag_bak_", dir=parent)
            shutil.rmtree(backup_dir)
            os.replace(dest_abs, backup_dir)
        try:
            os.replace(stage_dir, dest_abs)
            if backup_dir and os.path.exists(backup_dir):
                shutil.rmtree(backup_dir, ignore_errors=True)
        except Exception:
            if backup_dir and os.path.exists(backup_dir) and not os.path.exists(dest_abs):
                os.replace(backup_dir, dest_abs)
            raise
    finally:
        if os.path.exists(stage_dir):
            shutil.rmtree(stage_dir, ignore_errors=True)


def keygen(publisher_id: str, out_dir: str) -> dict:
    _require_cryptography()
    os.makedirs(out_dir, exist_ok=True)
    priv = Ed25519PrivateKey.generate()
    pub = priv.public_key()
    priv_pem = priv.private_bytes(
        encoding=serialization.Encoding.PEM,
        format=serialization.PrivateFormat.PKCS8,
        encryption_algorithm=serialization.NoEncryption(),
    )
    pub_pem = pub.public_bytes(
        encoding=serialization.Encoding.PEM,
        format=serialization.PublicFormat.SubjectPublicKeyInfo,
    )
    key_id = "ed25519-" + hashlib.sha256(pub_pem).hexdigest()[:16]
    priv_path = os.path.join(out_dir, f"{publisher_id}.key")
    pub_path = os.path.join(out_dir, f"{publisher_id}.pub")
    with open(priv_path, "wb") as f:
        f.write(priv_pem)
    with open(pub_path, "wb") as f:
        f.write(pub_pem)
    return {"publisher": publisher_id, "key_id": key_id, "private_key": priv_path, "public_key": pub_path}


def canonical_signing_payload(name: str, version: str, archive_sha256: str, publisher: str, key_id: str) -> bytes:
    obj = {
        "algorithm": "Ed25519",
        "archive_sha256": archive_sha256,
        "key_id": key_id,
        "name": name,
        "publisher": publisher,
        "version": version,
    }
    return json.dumps(obj, sort_keys=True, separators=(",", ":")).encode("utf-8")


def sign_archive(ngpkg_path: str, priv_key_path: str, publisher: str, key_id: str, out_sig: str) -> dict:
    _require_cryptography()
    with zipfile.ZipFile(ngpkg_path, "r") as zf:
        manifest = json.loads(zf.read("naag-package.json").decode("utf-8"))
    name = manifest["name"]
    version = manifest["version"]
    digest = sha256_file(ngpkg_path)
    payload = canonical_signing_payload(name, version, digest, publisher, key_id)

    priv = serialization.load_pem_private_key(open(priv_key_path, "rb").read(), password=None)
    if not isinstance(priv, Ed25519PrivateKey):
        raise ValueError("Private key is not an Ed25519 key")
    sig_b64 = base64.b64encode(priv.sign(payload)).decode("ascii")
    sig_doc = {
        "name": name,
        "version": version,
        "archive_sha256": digest,
        "publisher": publisher,
        "key_id": key_id,
        "algorithm": "Ed25519",
        "signature": sig_b64,
    }
    with open(out_sig, "w", encoding="utf-8") as f:
        json.dump(sig_doc, f, indent=2)
    return sig_doc


def verify_archive(ngpkg_path: str, sig_path: str, keyring_path: str) -> dict:
    _require_cryptography()
    sig_doc = json.load(open(sig_path, "r", encoding="utf-8"))
    keyring = json.load(open(keyring_path, "r", encoding="utf-8"))

    actual_digest = sha256_file(ngpkg_path)
    if actual_digest != sig_doc.get("archive_sha256"):
        raise ValueError(f"Archive SHA-256 mismatch: expected {sig_doc.get('archive_sha256')}, got {actual_digest}")

    key_id = sig_doc.get("key_id", "")
    revoked = set(keyring.get("revoked_keys", []))
    if key_id in revoked:
        raise ValueError(f"Publisher key '{key_id}' has been REVOKED")

    keys = keyring.get("keys", {})
    if key_id not in keys:
        raise ValueError(f"Untrusted or unknown key_id '{key_id}'")

    pub_pem = keys[key_id]["public_key_pem"].encode("utf-8")
    pub = serialization.load_pem_public_key(pub_pem)
    if not isinstance(pub, Ed25519PublicKey):
        raise ValueError("Keyring entry is not an Ed25519 public key")

    payload = canonical_signing_payload(
        sig_doc["name"], sig_doc["version"], actual_digest, sig_doc["publisher"], key_id
    )
    try:
        pub.verify(base64.b64decode(sig_doc["signature"]), payload)
    except InvalidSignature as exc:
        raise ValueError("Invalid Ed25519 signature") from exc
    return {"verified": True, "name": sig_doc["name"], "version": sig_doc["version"], "key_id": key_id}


def main():
    p = argparse.ArgumentParser(description="N.A.A.G. Registry Crypto Helper")
    sub = p.add_subparsers(dest="cmd", required=True)

    p_sd = sub.add_parser("sha256-dir")
    p_sd.add_argument("dir")

    p_sf = sub.add_parser("sha256-file")
    p_sf.add_argument("file")

    p_pk = sub.add_parser("pack")
    p_pk.add_argument("pkg_dir")
    p_pk.add_argument("out_ngpkg")

    p_up = sub.add_parser("unpack")
    p_up.add_argument("ngpkg")
    p_up.add_argument("dest_dir")

    p_kg = sub.add_parser("keygen")
    p_kg.add_argument("publisher")
    p_kg.add_argument("out_dir")

    p_sg = sub.add_parser("sign")
    p_sg.add_argument("ngpkg")
    p_sg.add_argument("priv_key")
    p_sg.add_argument("publisher")
    p_sg.add_argument("key_id")
    p_sg.add_argument("out_sig")

    p_vf = sub.add_parser("verify")
    p_vf.add_argument("ngpkg")
    p_vf.add_argument("sig_json")
    p_vf.add_argument("keyring_json")

    args = p.parse_args()
    try:
        if args.cmd == "sha256-dir":
            print(sha256_dir(args.dir))
        elif args.cmd == "sha256-file":
            print(sha256_file(args.file))
        elif args.cmd == "pack":
            print(json.dumps(pack_package(args.pkg_dir, args.out_ngpkg)))
        elif args.cmd == "unpack":
            unpack_package(args.ngpkg, args.dest_dir)
            print("OK")
        elif args.cmd == "keygen":
            print(json.dumps(keygen(args.publisher, args.out_dir)))
        elif args.cmd == "sign":
            print(json.dumps(sign_archive(args.ngpkg, args.priv_key, args.publisher, args.key_id, args.out_sig)))
        elif args.cmd == "verify":
            print(json.dumps(verify_archive(args.ngpkg, args.sig_json, args.keyring_json)))
    except Exception as e:
        print(f"ERROR: {e}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
