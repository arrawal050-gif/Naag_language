# N.A.A.G. Release Policy & Readiness Checklist

## 1. Release Stages
1. **Development (`dev`):** Active branch work; nightly/local builds only.
2. **Alpha (`-alpha.N`):** Feature-incomplete early preview for internal/early-tester feedback.
3. **Beta (`-beta.N`):** Feature-complete milestone undergoing stabilization and API freeze.
4. **Release Candidate (`-rc.N`):** Code-frozen candidate for public release; only critical regression/security fixes allowed.
5. **Stable (`X.Y.Z`):** Production release meeting every objective release gate below.

## 2. Objective 1.0 Release-Readiness Checklist
A release **MUST NOT** be tagged `1.0.0` stable until every gate below is verified with recorded evidence:

- [ ] **Windows Build & Tests:** `build.bat` succeeds and full `tests/run_tests.py` passes with 0 failures.
- [ ] **Linux Build & Sanitizers:** GitHub Actions Linux job passes with `-fsanitize=address,undefined` (and ThreadSanitizer where applicable).
- [ ] **macOS Build:** GitHub Actions macOS job passes cleanly.
- [ ] **Bytecode Compatibility:** Legacy `.ngc` v1 fixtures and golden little-endian fixtures execute with 0 regressions.
- [ ] **Package Security:** SHA-256 integrity, signature verification, tampered-archive rejection, and lockfile verification pass.
- [ ] **Clean Installation:** Fresh installer / archive install runs outside the build tree (`D:\Naag_language` not required).
- [ ] **Documentation Parity:** `Doc/LANGUAGE_SPEC.md`, CLI `--help`, and website docs match actual implemented behavior, with known limitations clearly stated.
- [ ] **Checksums Published:** `SHA256SUMS.txt` generated and verified for every downloadable release artifact.
- [ ] **Release Candidate Bake:** At least one `-rc` build verified against all compatibility checks prior to `1.0.0`.
