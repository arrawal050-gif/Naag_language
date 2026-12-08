# Contributing to N.A.A.G.

Thank you for helping grow N.A.A.G. (*Native, Accessible, Adaptive, General-purpose*)!

## 1. Getting Started
1. Clone the repository and build locally:
   - **Windows (MinGW):** `build.bat`
   - **Cross-platform (CMake):** `cmake -B build_cmake -G Ninja && cmake --build build_cmake`
2. Run the full automated test suite before and after your changes:
   ```bash
   python tests/run_tests.py
   ```
3. Check formatting and whitespace hygiene:
   ```bash
   git diff --check
   ```

## 2. Contribution Guidelines
- Preserve C++17 compatibility across Windows, Linux, and macOS.
- Preserve `.ngc` v1 bytecode backward compatibility.
- Do not introduce external runtime dependencies without discussion via an RFC.
- Every bug fix or language change must include permanent automated tests in `tests/run_tests.py` (or `tests/<suite>/`).
- Never weaken existing test assertions.

## 3. Pull Request Checklist
- [ ] `git diff --check` passes with 0 warnings/errors.
- [ ] `python tests/run_tests.py` passes with 0 failures.
- [ ] Documentation (`Doc/LANGUAGE_SPEC.md`, CLI help, or tutorials) updated if user-facing behavior changed.
- [ ] Significant syntax, bytecode, or stdlib changes reference an accepted RFC.
