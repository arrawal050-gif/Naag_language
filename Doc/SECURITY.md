# N.A.A.G. Security Policy

## 1. Supported Versions
Security fixes are prioritized for the latest `1.x` stable release and active `-rc` branches.

## 2. Trust Model & Boundaries
N.A.A.G. distinguishes three independent security properties:
1. **Content Integrity (SHA-256):** Confirms a `.ngpkg` archive or release binary has not been modified in transit or storage.
2. **Publisher Authenticity (Ed25519 / HMAC-Keyed Signatures):** Confirms a package was signed by a specific publisher key identity (and checks key revocation status).
3. **Runtime Safety:** A valid signature **does not** guarantee a package is harmless. N.A.A.G. never runs install-time scripts, but executing downloaded code still requires user trust unless run inside a sandboxed environment.

### Key Protections Implemented
- **Bytecode Deserializer:** Bounds-checks magic, version, string lengths, jump targets, call indices, and stack/collection sizes before execution.
- **FFI (`ffi_box`):** Optional `NAAG_FFI_ALLOWED_DIR` canonical path containment prevents loading arbitrary libraries outside an allowlisted directory.
- **Package Installer:** Rejects path traversal (`..`), absolute paths, symlinks/junctions, duplicate manifest entries, circular dependencies, oversized archives, and tampering.
- **HTTP Server (`site_chalao`):** Enforces 4 MB body limit (`413`), header limits (`431`), and malformed `Content-Length` rejection (`400`).

## 3. Vulnerability Disclosure Process
If you discover a security vulnerability in N.A.A.G., `nvm`, Naag Studio, or the package registry:
1. **Do not** open a public GitHub issue with exploit details.
2. Report privately to **A.R. Labs Security** (via private security advisory on GitHub or direct maintainer contact).
3. Include affected version, OS/architecture, minimal `.ng` / `.ngc` / `.ngpkg` reproduction, and impact assessment.
4. Maintainers will acknowledge receipt within **72 hours**, coordinate a fix, and publish an advisory alongside the patched release.
