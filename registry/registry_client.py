#!/usr/bin/env python3
"""N.A.A.G. Registry Client invoked by `nvm pkg` subcommands."""

import argparse
import base64
import json
import os
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request

from crypto_helper import pack_package, sign_archive, unpack_package, verify_archive, sha256_dir


def get_registry_url() -> str:
    url = os.environ.get("NAAG_REGISTRY_URL", "https://registry.naag-lang.org").rstrip("/")
    parsed = urllib.parse.urlparse(url)
    if parsed.scheme == "http":
        host = (parsed.hostname or "").lower()
        if host not in ("127.0.0.1", "localhost", "::1") and os.environ.get("NAAG_REGISTRY_ALLOW_HTTP") != "1":
            raise ValueError("Insecure HTTP registry rejected; use HTTPS (or 127.0.0.1 for local dev)")
    elif parsed.scheme != "https":
        raise ValueError(f"Unsupported registry URL scheme: {parsed.scheme}")
    return url


def creds_path() -> str:
    home = os.environ.get("NAAG_HOME") or os.path.expanduser("~")
    return os.path.join(home, ".naag", "credentials.json")


def load_token(registry_url: str) -> str:
    env_tok = os.environ.get("NAAG_REGISTRY_TOKEN", "").strip()
    if env_tok:
        return env_tok
    cp = creds_path()
    if os.path.isfile(cp):
        data = json.load(open(cp, "r", encoding="utf-8"))
        return data.get(registry_url, "")
    return ""


def save_token(registry_url: str, token: str) -> None:
    cp = creds_path()
    os.makedirs(os.path.dirname(cp), exist_ok=True)
    data = {}
    if os.path.isfile(cp):
        try:
            data = json.load(open(cp, "r", encoding="utf-8"))
        except Exception:
            data = {}
    if token:
        data[registry_url] = token
    else:
        data.pop(registry_url, None)
    with open(cp, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
    try:
        os.chmod(cp, 0o600)
    except Exception:
        pass


def http_json(method: str, url: str, payload: dict = None, token: str = "") -> dict:
    headers = {"Accept": "application/json"}
    data = None
    if payload is not None:
        data = json.dumps(payload).encode("utf-8")
        headers["Content-Type"] = "application/json"
    if token:
        headers["Authorization"] = f"Bearer {token}"
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=20) as resp:
            return json.loads(resp.read().decode("utf-8"))
    except urllib.error.HTTPError as e:
        raw = e.read().decode("utf-8", "replace")
        try:
            err_obj = json.loads(raw)
            msg = err_obj.get("error", raw)
        except Exception:
            msg = raw
        raise RuntimeError(f"Registry HTTP {e.code}: {msg}") from None


def cmd_login(args):
    reg = get_registry_url()
    if args.token:
        save_token(reg, args.token)
        print(f"Saved authentication token for {reg}.")
        return
    if not args.user or not args.password:
        raise ValueError("Provide --token OR --user and --password")
    resp = http_json("POST", f"{reg}/api/v1/auth/login", {"username": args.user, "password": args.password})
    tok = resp.get("token", "")
    if not tok:
        raise RuntimeError("Registry did not return a token")
    save_token(reg, tok)
    print(f"Logged in to {reg} as '{args.user}'.")


def cmd_logout(args):
    reg = get_registry_url()
    tok = load_token(reg)
    if tok:
        try:
            http_json("POST", f"{reg}/api/v1/auth/logout", {}, token=tok)
        except Exception:
            pass
    save_token(reg, "")
    print(f"Logged out from {reg}.")


def cmd_search(args):
    reg = get_registry_url()
    q = urllib.parse.quote(args.query)
    resp = http_json("GET", f"{reg}/api/v1/search?q={q}")
    results = resp.get("results", [])
    if not results:
        print("No packages found.")
        return
    for r in results:
        print(f"  {r['name']} ({r.get('latest', '')}) - {r.get('description', '')}")


def cmd_info(args):
    reg = get_registry_url()
    name = urllib.parse.quote(args.name, safe="")
    resp = http_json("GET", f"{reg}/api/v1/packages/{name}")
    print(json.dumps(resp, indent=2))


def cmd_install(args):
    reg = get_registry_url()
    spec = args.spec
    if "@" in spec and not spec.startswith("@"):
        name, version = spec.split("@", 1)
    elif spec.startswith("@") and "@" in spec[1:]:
        idx = spec.rfind("@")
        name, version = spec[:idx], spec[idx + 1:]
    else:
        name, version = spec, ""

    enc_name = urllib.parse.quote(name, safe="")
    meta = http_json("GET", f"{reg}/api/v1/packages/{enc_name}")
    versions = sorted(meta.get("versions", {}).keys())
    if not versions:
        raise RuntimeError(f"Package '{name}' has no published versions")
    if not version:
        version = versions[-1]
    if version not in meta["versions"]:
        raise RuntimeError(f"Version '{version}' of '{name}' not found")
    vrec = meta["versions"][version]
    if vrec.get("deprecated"):
        print(f"WARNING: {name}@{version} is deprecated: {vrec.get('deprecation_message', '')}", file=sys.stderr)

    dl = http_json("GET", f"{reg}/api/v1/packages/{enc_name}/{version}/download")
    keyring = http_json("GET", f"{reg}/api/v1/keys")

    tmp_dir = tempfile.mkdtemp(prefix="naag_dl_")
    try:
        ngpkg_path = os.path.join(tmp_dir, "pkg.ngpkg")
        sig_path = os.path.join(tmp_dir, "pkg.sig.json")
        kr_path = os.path.join(tmp_dir, "keyring.json")
        with open(ngpkg_path, "wb") as f:
            f.write(base64.b64decode(dl["archive_b64"]))
        with open(sig_path, "w", encoding="utf-8") as f:
            json.dump(dl["signature"], f)
        with open(kr_path, "w", encoding="utf-8") as f:
            json.dump(keyring, f)

        vinfo = verify_archive(ngpkg_path, sig_path, kr_path)
        pkg_dest = os.path.join(args.project_dir, "packages", name)
        unpack_package(ngpkg_path, pkg_dest)

        # Update naag.json and naag-lock.json (v2)
        manifest_path = os.path.join(args.project_dir, "naag.json")
        if os.path.isfile(manifest_path):
            pj = json.load(open(manifest_path, "r", encoding="utf-8"))
            pj.setdefault("dependencies", {})[name] = f"^{version}"
            with open(manifest_path, "w", encoding="utf-8") as f:
                json.dump(pj, f, indent=2)

        lock_path = os.path.join(args.project_dir, "naag-lock.json")
        lock = {"lockfile_version": 2, "packages": {}}
        if os.path.isfile(lock_path):
            try:
                lock = json.load(open(lock_path, "r", encoding="utf-8"))
            except Exception:
                pass
        lock["lockfile_version"] = 2
        lock.setdefault("packages", {})[name] = {
            "version": version,
            "source": f"registry:{reg}",
            "entry": vrec.get("entry", "src/main.ng"),
            "integrity": sha256_dir(pkg_dest),
            "archive_sha256": dl["signature"]["archive_sha256"],
            "key_id": vinfo["key_id"],
            "signature": dl["signature"]["signature"],
            "registry": reg,
        }
        with open(lock_path, "w", encoding="utf-8") as f:
            json.dump(lock, f, indent=2)
        print(f"Installed {name}@{version} (verified SHA-256 + Ed25519 key {vinfo['key_id']}).")
    finally:
        import shutil
        shutil.rmtree(tmp_dir, ignore_errors=True)


def cmd_publish(args):
    reg = get_registry_url()
    tok = load_token(reg)
    if not tok:
        raise RuntimeError("Authentication required. Run 'nvm pkg login' or set NAAG_REGISTRY_TOKEN.")
    priv_key = os.environ.get("NAAG_PUBLISHER_KEY", args.key or "")
    publisher = os.environ.get("NAAG_PUBLISHER", args.publisher or "")
    key_id = os.environ.get("NAAG_KEY_ID", args.key_id or "")
    if not priv_key or not publisher or not key_id:
        raise ValueError("Missing signing credentials (NAAG_PUBLISHER_KEY, NAAG_PUBLISHER, NAAG_KEY_ID)")

    tmp_dir = tempfile.mkdtemp(prefix="naag_pub_cli_")
    try:
        ngpkg_path = os.path.join(tmp_dir, "pkg.ngpkg")
        sig_path = os.path.join(tmp_dir, "pkg.sig.json")
        pack_package(args.project_dir, ngpkg_path)
        sig_doc = sign_archive(ngpkg_path, priv_key, publisher, key_id, sig_path)
        payload = {
            "archive_b64": base64.b64encode(open(ngpkg_path, "rb").read()).decode("ascii"),
            "signature": sig_doc,
        }
        resp = http_json("POST", f"{reg}/api/v1/packages/publish", payload, token=tok)
        print(f"Published {resp['name']}@{resp['version']} ({resp['archive_sha256']}).")
    finally:
        import shutil
        shutil.rmtree(tmp_dir, ignore_errors=True)


def cmd_owner(args):
    reg = get_registry_url()
    tok = load_token(reg)
    if not tok:
        raise RuntimeError("Authentication required.")
    enc_name = urllib.parse.quote(args.pkg, safe="")
    resp = http_json(
        "POST",
        f"{reg}/api/v1/packages/{enc_name}/owner",
        {"action": args.action, "username": args.username or ""},
        token=tok,
    )
    print(f"Owners for {args.pkg}: {', '.join(resp.get('owners', []))}")


def main():
    p = argparse.ArgumentParser(description="N.A.A.G. Registry Client")
    sub = p.add_subparsers(dest="cmd", required=True)

    p_li = sub.add_parser("login")
    p_li.add_argument("--token", default="")
    p_li.add_argument("--user", default="")
    p_li.add_argument("--password", default="")

    sub.add_parser("logout")

    p_sr = sub.add_parser("search")
    p_sr.add_argument("query")

    p_in = sub.add_parser("info")
    p_in.add_argument("name")

    p_is = sub.add_parser("install")
    p_is.add_argument("project_dir")
    p_is.add_argument("spec")

    p_pb = sub.add_parser("publish")
    p_pb.add_argument("project_dir")
    p_pb.add_argument("--key", default="")
    p_pb.add_argument("--publisher", default="")
    p_pb.add_argument("--key-id", default="")

    p_ow = sub.add_parser("owner")
    p_ow.add_argument("action", choices=["list", "add", "remove"])
    p_ow.add_argument("pkg")
    p_ow.add_argument("username", nargs="?", default="")

    args = p.parse_args()
    try:
        if args.cmd == "login":
            cmd_login(args)
        elif args.cmd == "logout":
            cmd_logout(args)
        elif args.cmd == "search":
            cmd_search(args)
        elif args.cmd == "info":
            cmd_info(args)
        elif args.cmd == "install":
            cmd_install(args)
        elif args.cmd == "publish":
            cmd_publish(args)
        elif args.cmd == "owner":
            cmd_owner(args)
    except Exception as e:
        print(f"Error: {e}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
