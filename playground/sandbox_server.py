#!/usr/bin/env python3
"""N.A.A.G. Sandboxed Playground Server.

Architecture note:
  Emscripten (emcc) is not assumed to be installed on all contributor machines,
  so this server provides a strictly isolated local execution sandbox on 127.0.0.1
  while serving the static website/ portal.

Security controls enforced:
  - Binds to 127.0.0.1 only (never exposes unrestricted public execution).
  - Source capped at 16 KB; output capped at 16 KB; wall-clock timeout 2.5s.
  - Blocks privileged modules (ffi_box, file_box, system, web, hardware, ai_box).
  - Blocks relative/external file imports (lao "./...", lao "../...", etc.).
  - Executes inside a fresh ephemeral temp directory with minimal empty env.
"""

import argparse
import functools
import http.server
import json
import os
import re
import shutil
import subprocess
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
NVM_BIN = os.path.join(ROOT, "bin", "nvm.exe" if os.name == "nt" else "nvm")
WEBSITE_DIR = os.path.join(ROOT, "website")

MAX_CODE_BYTES = 16 * 1024
MAX_OUTPUT_BYTES = 16 * 1024
EXEC_TIMEOUT_SEC = 2.5

BLOCKED_MODULES = {"ffi_box", "file_box", "system", "web", "hardware", "ai_box", "game"}
ALLOWED_MODULES = {"math_box", "text_box", "json_box", "table", "ml_box", "task_box", "awaz"}
LAO_RE = re.compile(r'lao\s+"([^"]+)"')


def validate_sandbox_source(code: str) -> str:
    if not isinstance(code, str) or not code.strip():
        return "Source code must be a non-empty string."
    if len(code.encode("utf-8")) > MAX_CODE_BYTES:
        return f"Source exceeds {MAX_CODE_BYTES} byte sandbox limit."
    for mod in LAO_RE.findall(code):
        if mod in BLOCKED_MODULES:
            return f"Sandbox policy blocked privileged module '{mod}'."
        if "/" in mod or "\\" in mod or mod.endswith(".ng") or mod.startswith("."):
            return f"Sandbox policy blocked filesystem module import '{mod}'."
        if mod not in ALLOWED_MODULES:
            return f"Sandbox policy rejected unknown module '{mod}'."
    return ""


def run_sandboxed(code: str, mode: str = "run") -> dict:
    err = validate_sandbox_source(code)
    if err:
        return {"ok": False, "error": err, "stdout": "", "stderr": err}

    if not os.path.exists(NVM_BIN):
        return {"ok": False, "error": "NVM binary not built.", "stdout": "", "stderr": "Missing bin/nvm"}

    tmp = tempfile.mkdtemp(prefix="naag_pg_")
    try:
        src_path = os.path.join(tmp, "main.ng")
        with open(src_path, "w", encoding="utf-8") as f:
            f.write(code)

        # Minimal isolated environment (no host secrets/credentials)
        safe_env = {"PATH": os.environ.get("SystemRoot", "") + "\\System32" if os.name == "nt" else "/usr/bin:/bin"}
        cmd = [NVM_BIN, "check", src_path] if mode == "compile" else [NVM_BIN, src_path]
        try:
            proc = subprocess.run(
                cmd,
                cwd=tmp,
                env=safe_env,
                capture_output=True,
                timeout=EXEC_TIMEOUT_SEC,
            )
        except subprocess.TimeoutExpired:
            return {
                "ok": False,
                "error": f"Execution timed out after {EXEC_TIMEOUT_SEC}s.",
                "stdout": "",
                "stderr": f"Sandbox timeout ({EXEC_TIMEOUT_SEC}s)",
            }

        stdout = proc.stdout[:MAX_OUTPUT_BYTES].decode("utf-8", "replace")
        if len(proc.stdout) > MAX_OUTPUT_BYTES:
            stdout += "\n...[output truncated at 16 KB sandbox limit]"
        stderr = proc.stderr[:MAX_OUTPUT_BYTES].decode("utf-8", "replace")
        return {
            "ok": proc.returncode == 0,
            "stdout": stdout if proc.returncode == 0 else "",
            "stderr": stderr,
        }
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


class PlaygroundHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, format, *args):
        return

    def _send_json(self, code: int, obj: dict):
        body = json.dumps(obj).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        if self.path not in ("/api/playground/run", "/api/playground/compile"):
            return self._send_json(404, {"ok": False, "error": "Unknown endpoint"})
        try:
            cl = int(self.headers.get("Content-Length", "0"))
            if cl <= 0 or cl > MAX_CODE_BYTES + 2048:
                return self._send_json(413, {"ok": False, "error": "Payload too large"})
            body = json.loads(self.rfile.read(cl).decode("utf-8"))
        except Exception as e:
            return self._send_json(400, {"ok": False, "error": f"Invalid JSON: {e}"})

        mode = "compile" if self.path.endswith("/compile") else "run"
        res = run_sandboxed(body.get("code", ""), mode=mode)
        return self._send_json(200 if res["ok"] else 400, res)


def main():
    p = argparse.ArgumentParser(description="N.A.A.G. Local Sandboxed Playground")
    p.add_argument("--port", type=int, default=8090)
    args = p.parse_args()
    handler = functools.partial(PlaygroundHandler, directory=WEBSITE_DIR)
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", args.port), handler)
    print(f"N.A.A.G. Website & Playground running at http://127.0.0.1:{args.port}/")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        srv.server_close()


if __name__ == "__main__":
    main()
