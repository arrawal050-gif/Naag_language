# N.A.A.G. Ecosystem Roadmap

## Completed / Implemented
- **Phase 1:** Compiler, VM stack/recursion safety, `.ngc` deserializer bounds checks, HTTP server hardening, 73+ regression tests.
- **Phase 2:** `naag.json` projects, local-first `nvm pkg`, `naag-lock.json`, source module imports, Naag Studio IDE, VS Code extension + DAP.
- **Phase 3:** Optional static typing (`nvm check`), `ffi_box` C ABI FFI, `task_box` worker-VM concurrency, little-endian `.ngc` v1, peephole optimizer + profiler.
- **Phase 4 (Current):** Governance & spec, SHA-256 + Ed25519 package registry protocol & local server, developer website portal, sandboxed playground, portable/installer packaging, and community templates.

## Upcoming Milestones (Post-1.0.0-rc.1)
1. **Cross-Platform CI Verification:** Push Phase 3+4 commits to verify Linux (`ASan/UBSan`), macOS, and Windows x64 CI gates.
2. **Hosted Public Registry:** Deploy `registry/naag_registry.py` (or managed HTTPS backend) with persistent TLS and publisher onboarding.
3. **Release Signing Infrastructure:** Configure Windows Authenticode and GPG signing keys for official installers.
4. **WebAssembly Playground (`nvm.wasm`):** Compile core NVM to WebAssembly via Emscripten for zero-server in-browser execution.
5. **Cross-Platform Native GUI (`game`):** Implement X11/Wayland (Linux) and Cocoa (macOS) backends.
