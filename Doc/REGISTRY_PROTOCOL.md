# N.A.A.G. Package Registry Protocol & Trust Model (API v1)

> [!NOTE]
> A local/self-hosted development registry server (`registry/naag_registry.py`) and cryptographic helper (`registry/crypto_helper.py`) are included in the repository. No public internet registry instance is claimed to be live until deployed and verified against production infrastructure.

## 1. CLI Commands
- `nvm pkg search <query>` — Search registry packages
- `nvm pkg info <name>` — Inspect metadata, owners, and versions
- `nvm pkg install <name>[@<version>]` — Download, verify SHA-256 + Ed25519 signature, extract atomically, and update `naag-lock.json`
- `nvm pkg publish` — Pack `.ngpkg`, sign with Ed25519, and upload
- `nvm pkg owner <list|add|remove> <pkg> [user]` — Manage package ownership
- `nvm pkg login [--token <tok> | --user <u> --password <p>]` / `nvm pkg logout`
- `nvm pkg verify` — Verify installed packages against `naag-lock.json` (v1 `fnv1a64:` and v2 `sha256:`)

## 2. Trust Model
1. **Content Integrity (`sha256:...`):** Computed with OpenSSL-backed SHA-256 over canonical archive bytes and directory entries.
2. **Publisher Authenticity (`Ed25519`):** Signed over canonical JSON `{algorithm, archive_sha256, key_id, name, publisher, version}` and verified against `/api/v1/keys` (checking `revoked_keys`).
3. **Runtime Safety:** A valid signature **does not** mean package code is harmless. N.A.A.G. never executes install-time scripts, and users should only run untrusted packages inside an isolated sandbox.

## 3. `.ngpkg` Archive Security
- Excludes `.git`, `build`, `build_cmake`, `packages`, `naag_packages`, `.env`, `credentials.json`, `naag-lock.json`, and native binaries (`.exe`, `.dll`, `.so`, `.dylib`, `.ngc`).
- Atomic temp-directory staging on extraction.
- Rejects path traversal (`..`), absolute paths, symlinks, duplicate entries, >500 files, >10 MB/file, and >32 MB total uncompressed size.

## 4. API v1 Endpoints (`/api/v1/...`)
- `GET /api/v1/health`
- `GET /api/v1/search?q=<query>`
- `GET /api/v1/packages/<name>`
- `GET /api/v1/packages/<name>/<version>/download`
- `POST /api/v1/packages/publish`
- `POST /api/v1/packages/<name>/owner`
- `POST /api/v1/packages/<name>/<version>/deprecate`
- `GET /api/v1/keys` & `POST /api/v1/keys/revoke`
- `POST /api/v1/auth/login` & `POST /api/v1/auth/logout`

## 5. Lockfile Compatibility
- Legacy `lockfile_version: 1` (`fnv1a64:...`) remains readable and verifiable.
- Registry installs write `lockfile_version: 2` with `integrity: "sha256:..."`, `archive_sha256`, `key_id`, `signature`, and `registry` origin.
