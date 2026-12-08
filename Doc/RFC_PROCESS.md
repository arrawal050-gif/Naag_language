# N.A.A.G. RFC (Request for Comments) Process

All non-trivial changes to N.A.A.G. syntax, compiler behavior, `.ngc` bytecode format, standard library modules, or package registry protocol require an accepted RFC before merging.

## When an RFC Is Required
- New Hinglish keywords, operators, or grammar constructs.
- New opcodes or `.ngc` bytecode format changes.
- Breaking changes to CLI flags, package manifests, or lockfile schemas.
- New standard library modules (`lao "..."`) or external dependencies.

## RFC Lifecycle
1. **Draft:** Copy `.github/RFC_TEMPLATE.md` to `Doc/rfcs/0000-short-title.md` and open a Pull Request.
2. **Community Review:** Discuss motivation, Hinglish ergonomics, alternatives, compatibility, performance, and security.
3. **Final Comment Period (FCP):** Maintainers announce intent to accept or reject.
4. **Accepted / Implemented:** Assigned an RFC number and linked to implementation PRs + tests.

## Required RFC Sections
- **Summary & Motivation**
- **Detailed Design**
- **Alternatives Considered**
- **Backward Compatibility & `.ngc` Impact**
- **Performance Implications**
- **Security Implications**
- **Implementation & Verification Plan**
