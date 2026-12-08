# N.A.A.G. Versioning & Compatibility Policy

N.A.A.G. follows **Semantic Versioning 2.0.0** (`MAJOR.MINOR.PATCH[-PRERELEASE]`) for the language toolchain (`nvm`), standard library, and package ecosystem.

## 1. Version Components
- **MAJOR (`X.0.0`):** Incompatible syntax changes, breaking standard-library removals/signature changes, or breaking `.ngc` bytecode major bumps.
- **MINOR (`1.X.0`):** Backward-compatible new keywords/builtins, new standard-library modules, optimizer improvements, or additive `.ngc` metadata.
- **PATCH (`1.0.X`):** Bug fixes, security patches, diagnostics improvements, and performance fixes that preserve backward compatibility.
- **Pre-release Identifiers:** `-dev.<n>`, `-alpha.<n>`, `-beta.<n>`, `-rc.<n>` (e.g., `1.0.0-rc.1`).

## 2. Bytecode Compatibility Policy
- `.ngc` v1 (`NAAG\x01`) is **frozen** for all `1.x` releases.
- Existing `.ngc` v1 binaries compiled under Phase 1–3 **must continue to execute** cleanly on `nvm` `1.x`.
- Any future bytecode format change (`.ngc` v2+) must increment the header version byte and retain a documented v1 loader or explicit diagnostic rather than silently misinterpreting v1 bytecode.

## 3. Standard Library & CLI Compatibility
- Built-in modules (`math_box`, `file_box`, `table`, `web`, `json_box`, `system`, `text_box`, `ml_box`, `ai_box`, `awaz`, `hardware`, `ffi_box`, `task_box`) remain backward-compatible across `1.x`.
- Experimental modules (`game`) may evolve across `1.x` minor releases until declared stable.
- Deprecations require at least one full `MINOR` release warning period before removal in the next `MAJOR` release.
