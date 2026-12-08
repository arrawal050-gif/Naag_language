# N.A.A.G. Platform & Support Policy

## 1. Platform Support Tiers
| Platform / Target | Tier | Status & Notes |
|---|---|---|
| **Windows x64** (MinGW-w64 / Win32) | **Tier 1** | Full `nvm.exe`, `naag_idle.exe` (Naag Studio), FFI, Concurrency, Win32 GDI `game`, Inno Setup installer |
| **Linux x86_64** (GCC/Clang + CMake/Ninja) | **Tier 1 (CLI/VM)** | `nvm` compiler, VM, FFI (`dlopen`), Concurrency, POSIX HTTP server. Native GUI (`game`) **Deferred** |
| **macOS** (Apple Silicon / Intel) | **Tier 2 (CLI/VM)** | `nvm` compiler, VM, FFI (`dlopen`), Concurrency. Native Cocoa GUI (`game`) **Deferred** |
| **Browser Playground** | **Experimental** | Static UI + isolated sandbox runner (no filesystem, FFI, or unrestricted network) |

## 2. Privacy & Telemetry Policy
- **Zero Mandatory Telemetry:** `nvm`, `naag_idle.exe`, and `nvm pkg` collect **zero** telemetry, source code, or usage analytics by default.
- No network connections are made except when explicitly invoked by user code (`web` module), `ai_box`, or explicit registry commands (`nvm pkg search/install/publish`).

## 3. Lifecycle & Deprecation Windows
- Security and critical bug fixes target the current `1.x` minor release.
- Deprecated APIs emit warnings for at least one minor release before removal in a major release.
