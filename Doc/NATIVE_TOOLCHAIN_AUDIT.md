# N.A.A.G. Native Toolchain Audit & Migration Architecture (Milestone 5.2)

## 1. Complete Python & Node.js Dependency Inventory

| File / Component | Runtime | Classification | Current Role | Migration Plan (M5.2) |
|---|---|---|---|---|
| `src/pkg.cpp` → `registry/crypto_helper.py` | Python 3 + `cryptography` | **Production runtime dependency** | `sha256-dir` lockfile v2 integrity check (`nvm pkg verify`), `.ngpkg` zip pack/unpack, Ed25519 signing/verification | **Migrate to C++17** (`src/native_crypto.cpp`) |
| `src/pkg.cpp` → `registry/registry_client.py` | Python 3 + `urllib` + `crypto_helper.py` | **Production runtime dependency** | `nvm pkg search/info/install/publish/owner/login/logout` | **Migrate to C++17** (`src/native_registry.cpp`) |
| `registry/naag_registry.py` | Python 3 + `crypto_helper.py` | **Server deployment dependency** | Self-hosted / mock package registry HTTP API v1 server | Retained as server-side service (see Section 4) |
| `playground/sandbox_server.py` | Python 3 | **Server deployment dependency** | Hosted web playground HTTP sandbox | Retained as optional web service |
| `tests/run_tests.py` | Python 3 | **Testing dependency** | Automated 189+ regression test runner | Retained (dev/CI only) |
| `benchmarks/bench_suite.py` | Python 3 | **Developer-only tooling** | Performance benchmark harness | Retained (dev only) |
| `packaging/package_release.py` | Python 3 | **Build-time dependency** | Release `.zip` & `SHA256SUMS.txt` generator | Updated to omit Python client requirement for end users |
| `vscode-naag/extension.js` | Node.js (VS Code host) | **Optional integration** | VS Code extension (runs inside VS Code's own Electron/Node host) | Retained (not required by `nvm`/`naag_idle`) |
| `website/app.js`, `examples/ar_labs_naag/public/app.js` | Browser JS | **Optional integration** | Static website / example client-side JS | Browser-only (no Node.js runtime required) |

**Conclusion:** For an ordinary N.A.A.G. developer (`nvm`, `naag_idle.exe`, compiler, VM, local & remote `nvm pkg`), **100% of Python runtime dependencies** live in two places in `src/pkg.cpp`:
1. `pkgVerify()` calling `python registry/crypto_helper.py sha256-dir`
2. `runRegistryCli()` calling `python registry/registry_client.py ...`

---

## 2. Exact Existing Signing, Digest & Lockfile Formats (Compatibility Spec)

### 2.1 Directory Integrity Digest (`sha256_dir`)
- Walk package directory recursively (`followlinks=False`), skipping excluded directories (`.git`, `.hg`, `.svn`, `build`, `build_cmake`, `packages`, `naag_packages`, `__pycache__`, `node_modules`, `.vs`, `.vscode`), excluded files (`.env`, `.env.local`, `credentials.json`, `naag-lock.json`), excluded extensions (`.ngc`, `.exe`, `.dll`, `.so`, `.dylib`, `.o`, `.obj`, `.a`, `.lib`, `.pdb`), and any symlink/junction.
- Sort entries lexicographically by POSIX relative path (`rel`, using `/` separators).
- Feed into SHA-256 for each entry:
  `rel_utf8 || 0x00 || decimal_ascii(len(data)) || 0x00 || data || 0x0A`
- Format: `"sha256:" + lowercase_hex(digest)`.

### 2.2 Package Archive (`.ngpkg`)
- Standard DEFLATE ZIP archive containing safe relative POSIX paths (`naag-package.json` required at root).
- Safety limits: `MAX_ARCHIVE_FILES = 500`, `MAX_FILE_BYTES = 10 MiB`, `MAX_TOTAL_BYTES = 32 MiB`, no `\`, `:`, leading `/`, `..`, duplicate entries, or symlinks.

### 2.3 Ed25519 Key Format & `key_id`
- Private key: PKCS#8 PEM (`-----BEGIN PRIVATE KEY-----`), ASN.1 OID `1.3.101.112` wrapping 32-byte raw Ed25519 seed (`04 22 04 20 <32-byte-seed>`).
- Public key: SubjectPublicKeyInfo PEM (`-----BEGIN PUBLIC KEY-----`), 12-byte SPKI header `30 2a 30 05 06 03 2b 65 70 03 21 00` + 32-byte raw Ed25519 public key.
- `key_id`: `"ed25519-" + lowercase_hex(sha256(pub_pem_utf8_bytes))[:16]`.

### 2.4 Canonical Signing Payload & `.sig.json`
- Canonical JSON (UTF-8, sorted keys, compact `separators=(",",":")`):
  `{"algorithm":"Ed25519","archive_sha256":"sha256:<hex>","key_id":"<id>","name":"<pkg>","publisher":"<pub>","version":"<ver>"}`
- Signature: Base64-encoded 64-byte Ed25519 signature over the canonical JSON bytes.

### 2.5 Lockfile Formats (`naag-lock.json`)
- **v1:** `{"lockfile_version": 1, "packages": { "<name>": { "version", "source", "entry", "integrity" } } }`
- **v2:** `{"lockfile_version": 2, "packages": { "<name>": { "version", "source", "entry", "integrity", "archive_sha256", "key_id", "signature", "registry" } } }`

---

## 3. Native C++ Architecture Plan

1. **Native Cryptography (`include/native_crypto.hpp`, `src/native_crypto.cpp`):**
   - **SHA-256:** Windows CNG (`bcrypt.h` `BCRYPT_SHA256_ALGORITHM`) on Windows; OpenSSL EVP (`-lcrypto`) or SHA-256 on Linux/macOS (or Monocypher/RFC6234-verified implementation if OpenSSL absent—wait: on Windows, OS CNG is zero-dependency; for Ed25519 we bundle **Monocypher** (`third_party/monocypher/monocypher-ed25519.c` + `monocypher.c`, dual-licensed CC0/BSD-2-Clause, audited C99) or OpenSSL EVP where available, giving 100% static zero-DLL Ed25519 + SHA-512 on Windows/Linux/macOS!).
   - **ZIP / `.ngpkg`:** **miniz** (`third_party/miniz/miniz.c/.h`, MIT, single-file maintained C ZIP/DEFLATE library) for native `.ngpkg` packing/unpacking with all zip-bomb, path-traversal, duplicate, and symlink checks.
2. **Native HTTPS Client & Auth (`include/native_registry.hpp`, `src/native_registry.cpp`):**
   - **HTTPS:** Windows **WinHTTP** (`winhttp.h` / `-lwinhttp`, native OS TLS 1.2/1.3, OS root certificate store & hostname verification, timeouts, response size caps, safe redirects) on Windows; **libcurl** (`curl/curl.h`) on Linux/macOS.
   - **Credential Storage:** Windows Credential Manager (`wincred.h` `CredWriteW`/`CredReadW`/`CredDeleteW` under target `NAAG_Registry:<url>`, plus `NAAG_REGISTRY_TOKEN` env var override and `~/.naag/credentials.json` fallback when `NAAG_HOME` is explicitly isolated for tests/automation).
3. **Long-Term Registry Server Roadmap:**
   - Currently `registry/naag_registry.py` is a server-side Python service. End users never run it; only registry operators do. Long-term, the registry server can be ported to C++ (or behind a standard reverse proxy) using the same REST API v1 and `native_crypto` verification primitives without breaking any native `nvm` client.
