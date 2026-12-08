#!/usr/bin/env python3
"""N.A.A.G. Package Registry Server (API v1).

Provides local development/mock and self-hosted registry endpoints:
  GET  /api/v1/health
  GET  /api/v1/search?q=<query>
  GET  /api/v1/packages/<name>
  GET  /api/v1/packages/<name>/<version>/download
  POST /api/v1/packages/publish
  POST /api/v1/packages/<name>/owner
  POST /api/v1/packages/<name>/<version>/deprecate
  GET  /api/v1/keys
  POST /api/v1/keys/revoke
  POST /api/v1/auth/login
  POST /api/v1/auth/logout
"""

import argparse
import base64
import hashlib
import hmac
import http.server
import json
import os
import re
import secrets
import shutil
import tempfile
import threading
import time
import urllib.parse
import zipfile

from crypto_helper import verify_archive, sha256_file

PKG_NAME_RE = re.compile(r"^(@[a-z0-9_-]+/)?[a-zA-Z0-9_-]+$")
SEMVER_RE = re.compile(r"^\d+\.\d+\.\d+$")


class RegistryStore:
    def __init__(self, data_dir: str, rate_limit_per_min: int = 120):
        self.data_dir = os.path.abspath(data_dir)
        self.blobs_dir = os.path.join(self.data_dir, "blobs")
        self.index_path = os.path.join(self.data_dir, "index.json")
        self.keyring_path = os.path.join(self.data_dir, "keyring.json")
        self.lock = threading.Lock()
        self.rate_limit_per_min = rate_limit_per_min
        self.rate_buckets = {}
        os.makedirs(self.blobs_dir, exist_ok=True)

        if not os.path.exists(self.index_path):
            self._save_json(self.index_path, {"packages": {}, "users": {}, "tokens": {}})
        if not os.path.exists(self.keyring_path):
            self._save_json(self.keyring_path, {"keys": {}, "revoked_keys": []})

    def _load_json(self, path: str) -> dict:
        with open(path, "r", encoding="utf-8") as f:
            return json.load(f)

    def _save_json(self, path: str, data: dict) -> None:
        tmp = path + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(data, f, indent=2)
        os.replace(tmp, path)

    def check_rate_limit(self, client_ip: str) -> bool:
        now = time.time()
        with self.lock:
            hits = [t for t in self.rate_buckets.get(client_ip, []) if now - t < 60.0]
            if len(hits) >= self.rate_limit_per_min:
                self.rate_buckets[client_ip] = hits
                return False
            hits.append(now)
            self.rate_buckets[client_ip] = hits
            return True

    def register_user_and_key(self, username: str, password: str, key_id: str, public_key_pem: str) -> None:
        salt = secrets.token_hex(16)
        pw_hash = hashlib.pbkdf2_hmac("sha256", password.encode("utf-8"), salt.encode("ascii"), 100000).hex()
        with self.lock:
            idx = self._load_json(self.index_path)
            idx["users"][username] = {"salt": salt, "pw_hash": pw_hash}
            self._save_json(self.index_path, idx)
            kr = self._load_json(self.keyring_path)
            kr["keys"][key_id] = {"publisher": username, "public_key_pem": public_key_pem}
            self._save_json(self.keyring_path, kr)

    def login(self, username: str, password: str, ttl_seconds: int = 3600) -> str:
        with self.lock:
            idx = self._load_json(self.index_path)
            user = idx["users"].get(username)
            if not user:
                return ""
            cand = hashlib.pbkdf2_hmac("sha256", password.encode("utf-8"), user["salt"].encode("ascii"), 100000).hex()
            if not hmac.compare_digest(cand, user["pw_hash"]):
                return ""
            token = "naag_" + secrets.token_urlsafe(32)
            tok_hash = hashlib.sha256(token.encode("utf-8")).hexdigest()
            idx["tokens"][tok_hash] = {"user": username, "expires_at": time.time() + ttl_seconds}
            self._save_json(self.index_path, idx)
            return token

    def authenticate(self, auth_header: str) -> str:
        if not auth_header or not auth_header.startswith("Bearer "):
            return ""
        token = auth_header[7:].strip()
        if not token:
            return ""
        tok_hash = hashlib.sha256(token.encode("utf-8")).hexdigest()
        with self.lock:
            idx = self._load_json(self.index_path)
            rec = idx["tokens"].get(tok_hash)
            if not rec:
                return ""
            if rec["expires_at"] < time.time():
                del idx["tokens"][tok_hash]
                self._save_json(self.index_path, idx)
                return ""
            return rec["user"]

    def logout(self, auth_header: str) -> bool:
        if not auth_header or not auth_header.startswith("Bearer "):
            return False
        token = auth_header[7:].strip()
        tok_hash = hashlib.sha256(token.encode("utf-8")).hexdigest()
        with self.lock:
            idx = self._load_json(self.index_path)
            if tok_hash in idx["tokens"]:
                del idx["tokens"][tok_hash]
                self._save_json(self.index_path, idx)
                return True
            return False

    def revoke_key(self, key_id: str) -> None:
        with self.lock:
            kr = self._load_json(self.keyring_path)
            if key_id not in kr["revoked_keys"]:
                kr["revoked_keys"].append(key_id)
                self._save_json(self.keyring_path, kr)

    def safe_blob_dir(self, name: str, version: str) -> str:
        safe_name = name.replace("@", "_at_").replace("/", "__")
        return os.path.join(self.blobs_dir, safe_name, version)

    def publish_package(self, user: str, payload: dict) -> tuple:
        ngpkg_b64 = payload.get("archive_b64", "")
        sig_doc = payload.get("signature", {})
        if not ngpkg_b64 or not isinstance(sig_doc, dict):
            return 400, {"error": "Missing archive_b64 or signature object"}

        tmp_dir = tempfile.mkdtemp(prefix="naag_pub_")
        try:
            ngpkg_path = os.path.join(tmp_dir, "pkg.ngpkg")
            sig_path = os.path.join(tmp_dir, "pkg.sig.json")
            try:
                raw = base64.b64decode(ngpkg_b64, validate=True)
            except Exception:
                return 400, {"error": "Invalid base64 archive"}
            if len(raw) > 32 * 1024 * 1024:
                return 413, {"error": "Archive exceeds 32 MB limit"}
            with open(ngpkg_path, "wb") as f:
                f.write(raw)
            with open(sig_path, "w", encoding="utf-8") as f:
                json.dump(sig_doc, f)

            try:
                with zipfile.ZipFile(ngpkg_path, "r") as zf:
                    manifest = json.loads(zf.read("naag-package.json").decode("utf-8"))
            except Exception as e:
                return 400, {"error": f"Invalid .ngpkg archive or manifest: {e}"}

            name = manifest.get("name", "")
            version = manifest.get("version", "")
            if not PKG_NAME_RE.match(name) or not SEMVER_RE.match(version):
                return 400, {"error": "Invalid package name or semver"}

            if name.startswith("@"):
                scope = name[1:].split("/", 1)[0]
                # Scope must match publisher username unless user already owns package
                with self.lock:
                    idx_check = self._load_json(self.index_path)
                    existing_owners = idx_check["packages"].get(name, {}).get("owners", [])
                if scope != user and user not in existing_owners:
                    return 403, {"error": f"User '{user}' cannot publish to scope '@{scope}'"}

            if sig_doc.get("name") != name or sig_doc.get("version") != version or sig_doc.get("publisher") != user:
                return 400, {"error": "Signature metadata mismatch with manifest or publisher"}

            try:
                verify_archive(ngpkg_path, sig_path, self.keyring_path)
            except Exception as e:
                return 403, {"error": f"Signature verification failed: {e}"}

            digest = sha256_file(ngpkg_path)
            with self.lock:
                idx = self._load_json(self.index_path)
                pkg_rec = idx["packages"].get(name)
                if pkg_rec:
                    if user not in pkg_rec["owners"]:
                        return 403, {"error": "Not an owner of this package"}
                    if version in pkg_rec["versions"]:
                        return 409, {"error": f"Version {version} already exists (immutable)"}
                else:
                    pkg_rec = {
                        "name": name,
                        "description": manifest.get("description", ""),
                        "owners": [user],
                        "versions": {},
                    }
                    idx["packages"][name] = pkg_rec

                dest_dir = self.safe_blob_dir(name, version)
                os.makedirs(dest_dir, exist_ok=True)
                shutil.copy2(ngpkg_path, os.path.join(dest_dir, "package.ngpkg"))
                shutil.copy2(sig_path, os.path.join(dest_dir, "package.sig.json"))

                pkg_rec["description"] = manifest.get("description", pkg_rec["description"])
                pkg_rec["versions"][version] = {
                    "version": version,
                    "entry": manifest.get("entry", "src/main.ng"),
                    "dependencies": manifest.get("dependencies", {}),
                    "archive_sha256": digest,
                    "key_id": sig_doc.get("key_id", ""),
                    "publisher": user,
                    "deprecated": False,
                    "deprecation_message": "",
                    "published_at": int(time.time()),
                }
                self._save_json(self.index_path, idx)
            return 201, {"status": "published", "name": name, "version": version, "archive_sha256": digest}
        finally:
            shutil.rmtree(tmp_dir, ignore_errors=True)


def make_handler(store: RegistryStore):
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, format, *args):
            # Never log Authorization headers or tokens
            return

        def _send_json(self, code: int, obj: dict):
            body = json.dumps(obj).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def _read_json(self) -> dict:
            cl = int(self.headers.get("Content-Length", "0"))
            if cl <= 0 or cl > 40 * 1024 * 1024:
                raise ValueError("Invalid Content-Length")
            raw = self.rfile.read(cl)
            return json.loads(raw.decode("utf-8"))

        def do_GET(self):
            if not store.check_rate_limit(self.client_address[0]):
                return self._send_json(429, {"error": "Rate limit exceeded"})
            parsed = urllib.parse.urlparse(self.path)
            path = parsed.path
            qs = urllib.parse.parse_qs(parsed.query)

            if path == "/api/v1/health":
                return self._send_json(200, {"status": "ok", "api_version": "v1"})

            if path == "/api/v1/keys":
                with store.lock:
                    kr = store._load_json(store.keyring_path)
                return self._send_json(200, kr)

            if path == "/api/v1/search":
                q = (qs.get("q", [""])[0]).lower()
                with store.lock:
                    idx = store._load_json(store.index_path)
                hits = []
                for name, rec in sorted(idx["packages"].items()):
                    if not q or q in name.lower() or q in rec.get("description", "").lower():
                        vers = sorted(rec["versions"].keys())
                        hits.append({
                            "name": name,
                            "description": rec.get("description", ""),
                            "latest": vers[-1] if vers else "",
                            "versions": vers,
                        })
                return self._send_json(200, {"results": hits})

            if path.startswith("/api/v1/packages/"):
                rest = urllib.parse.unquote(path[len("/api/v1/packages/"):])
                if rest.endswith("/download"):
                    core = rest[:-len("/download")]
                    if "/" not in core:
                        return self._send_json(400, {"error": "Missing version"})
                    name, version = core.rsplit("/", 1)
                    if not PKG_NAME_RE.match(name) or not SEMVER_RE.match(version):
                        return self._send_json(400, {"error": "Invalid package or version"})
                    blob_dir = store.safe_blob_dir(name, version)
                    ngpkg_path = os.path.join(blob_dir, "package.ngpkg")
                    sig_path = os.path.join(blob_dir, "package.sig.json")
                    if not os.path.isfile(ngpkg_path) or not os.path.isfile(sig_path):
                        return self._send_json(404, {"error": "Package version not found"})
                    return self._send_json(200, {
                        "name": name,
                        "version": version,
                        "archive_b64": base64.b64encode(open(ngpkg_path, "rb").read()).decode("ascii"),
                        "signature": json.load(open(sig_path, "r", encoding="utf-8")),
                    })
                else:
                    name = rest.strip("/")
                    with store.lock:
                        idx = store._load_json(store.index_path)
                    rec = idx["packages"].get(name)
                    if not rec:
                        return self._send_json(404, {"error": "Package not found"})
                    return self._send_json(200, rec)

            return self._send_json(404, {"error": "Unknown endpoint"})

        def do_POST(self):
            if not store.check_rate_limit(self.client_address[0]):
                return self._send_json(429, {"error": "Rate limit exceeded"})
            parsed = urllib.parse.urlparse(self.path)
            path = parsed.path
            try:
                body = self._read_json()
            except Exception as e:
                return self._send_json(400, {"error": f"Invalid JSON request: {e}"})

            if path == "/api/v1/auth/login":
                tok = store.login(body.get("username", ""), body.get("password", ""), int(body.get("ttl", 3600)))
                if not tok:
                    return self._send_json(401, {"error": "Invalid credentials"})
                return self._send_json(200, {"token": tok})

            if path == "/api/v1/auth/logout":
                store.logout(self.headers.get("Authorization", ""))
                return self._send_json(200, {"status": "logged_out"})

            user = store.authenticate(self.headers.get("Authorization", ""))
            if not user:
                return self._send_json(401, {"error": "Authentication required or token expired"})

            if path == "/api/v1/packages/publish":
                code, resp = store.publish_package(user, body)
                return self._send_json(code, resp)

            if path == "/api/v1/keys/revoke":
                key_id = body.get("key_id", "")
                with store.lock:
                    kr = store._load_json(store.keyring_path)
                krec = kr["keys"].get(key_id)
                if not krec or krec.get("publisher") != user:
                    return 403 if krec else 404, self._send_json(403, {"error": "Cannot revoke key not owned by user"})
                store.revoke_key(key_id)
                return self._send_json(200, {"status": "revoked", "key_id": key_id})

            if path.startswith("/api/v1/packages/"):
                rest = urllib.parse.unquote(path[len("/api/v1/packages/"):])
                if rest.endswith("/owner"):
                    name = rest[:-len("/owner")]
                    action = body.get("action", "list")
                    target = body.get("username", "")
                    with store.lock:
                        idx = store._load_json(store.index_path)
                        rec = idx["packages"].get(name)
                        if not rec:
                            return self._send_json(404, {"error": "Package not found"})
                        if user not in rec["owners"]:
                            return self._send_json(403, {"error": "Owner permission required"})
                        if action == "add" and target and target not in rec["owners"]:
                            rec["owners"].append(target)
                        elif action == "remove" and target in rec["owners"] and len(rec["owners"]) > 1:
                            rec["owners"].remove(target)
                        self._save_json(store.index_path, idx)
                        return self._send_json(200, {"owners": rec["owners"]})
                if rest.endswith("/deprecate"):
                    core = rest[:-len("/deprecate")]
                    if "/" not in core:
                        return self._send_json(400, {"error": "Missing version"})
                    name, version = core.rsplit("/", 1)
                    with store.lock:
                        idx = store._load_json(store.index_path)
                        rec = idx["packages"].get(name)
                        if not rec or version not in rec["versions"]:
                            return self._send_json(404, {"error": "Package version not found"})
                        if user not in rec["owners"]:
                            return self._send_json(403, {"error": "Owner permission required"})
                        rec["versions"][version]["deprecated"] = True
                        rec["versions"][version]["deprecation_message"] = body.get("message", "Deprecated")
                        self._save_json(store.index_path, idx)
                        return self._send_json(200, {"status": "deprecated", "name": name, "version": version})

            return self._send_json(404, {"error": "Unknown endpoint"})

    return Handler


def main():
    p = argparse.ArgumentParser(description="N.A.A.G. Local/Self-Hosted Package Registry")
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--port", type=int, default=8787)
    p.add_argument("--data-dir", required=True)
    args = p.parse_args()

    store = RegistryStore(args.data_dir)
    srv = http.server.ThreadingHTTPServer((args.host, args.port), make_handler(store))
    print(f"N.A.A.G. Registry v1 listening on http://{args.host}:{args.port}")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        srv.server_close()


if __name__ == "__main__":
    main()
