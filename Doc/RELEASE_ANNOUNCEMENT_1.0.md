# [DRAFT — DO NOT PUBLISH WITHOUT AUTHORIZATION] N.A.A.G. 1.0.0-rc.1 Release Announcement

**Code Naturally. Build Limitlessly.**

A.R. Labs is preparing **N.A.A.G. (`1.0.0-rc.1`)** — *Native, Accessible, Adaptive, General-purpose*, a Hinglish-first compiled programming language implemented in C++17 with its own compiler, little-endian `.ngc` bytecode, standalone stack-based VM (`nvm`), and native Windows IDE (`naag_idle.exe`).

## Key Capabilities
- **Natural Hinglish Syntax:** `shuru`/`khatam`, `agar`/`nahi_to`/`warna`, `jab_tak`, `har_ek`, `kaam`/`wapas`, `try`/`pakdo`.
- **Optional Static Typing:** Compile-time checking via `nvm check` with `list<T>` and `dict<K, V>` support.
- **Controlled C ABI FFI (`ffi_box`) & Isolated Concurrency (`task_box`).**
- **Cryptographically Verified Packages (`nvm pkg`):** SHA-256 content digests, Ed25519 publisher signatures, key revocation, and `naag-lock.json` v2 (with full v1 compatibility).
- **Rich Tooling:** Naag Studio IDE, VS Code extension with DAP debugging, and an isolated local playground.

## Supported Platforms
- **Windows x64:** Native installer (`NaagSetup-1.0.0-win64.exe`) and portable archive (`naag-1.0.0-rc.1-win64-portable.zip`).
- **Linux x86_64 & macOS:** Supported via CMake/Ninja and source builds (remote CI verification pending branch push).
