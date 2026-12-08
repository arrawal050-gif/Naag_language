# N.A.A.G. Language Specification (v1.0 Draft)

**Language:** N.A.A.G. (*Native, Accessible, Adaptive, General-purpose*)  
**Organization:** A.R. Labs — Developer: Anuj Rawal  
**Positioning:** *"Code Naturally. Build Limitlessly."*  
**Implementation:** C++17 Compiler + Stack-Based NVM (Naag Virtual Machine)  
**File Extensions:** `.ng` (source), `.ngc` (compiled bytecode)

> [!IMPORTANT]
> This specification describes **only** the language features implemented in the current C++17 compiler and NVM runtime. Planned or future features are explicitly marked as **Unsupported** or **Deferred**.

---

## 1. Feature Maturity Matrix

| Feature Area | Status | Notes |
|---|---|---|
| Core Hinglish syntax, expressions, control flow | **Fully Supported** | `shuru` / `khatam`, `agar` / `nahi_to` / `warna`, `jab_tak`, `har_ek ... in`, `bar_bar` / `repeat`, `bas_kar`, `agla` |
| Functions & recursion (`kaam`, `wapas`) | **Fully Supported** | Recursion bounded by `kMaxCallDepth = 1000` |
| Dynamic data types (`number`, `text`, `bool`, `khali`, `list`, `dict`) | **Fully Supported** | IEEE-754 `double` numbers, UTF-8 strings, dynamic lists/dicts |
| Optional static type annotations (`x: number`, `-> text`, `list<T>`, `dict<K, V>`) | **Partially Supported** | Checked at compile time via `nvm check` / compile; nested generics (e.g. `list<list<number>>`) are **Unsupported** |
| Exception handling (`try` / `pakdo`) | **Fully Supported** | Catch variable optional or named (`pakdo e { ... }`), safe across nested loops |
| Built-in & Standard Library modules (`lao "..."`) | **Fully Supported** | `math_box`, `file_box`, `table`, `web`, `json_box`, `system`, `text_box`, `ml_box`, `ai_box`, `awaz`, `hardware`, `ffi_box`, `task_box` |
| Source & Package modules (`lao "./mod.ng"`, `lao "pkg"`) | **Fully Supported** | Circular import detection and isolated package/module resolution |
| Controlled C ABI FFI (`ffi_box`) | **Fully Supported** | `i32`, `f64`, `str`, `bool`, `void`; optional `NAAG_FFI_ALLOWED_DIR` sandboxing |
| Isolated Worker-VM concurrency (`task_box`) | **Fully Supported** | Each task executes in an isolated `NVM` instance |
| Little-endian `.ngc` v1 bytecode & peephole optimizer | **Fully Supported** | `NAAG\x01`, explicit LE serialization, `try/pakdo`-safe constant folding |
| Native GUI (`game` module) | **Experimental / Platform-Limited** | Win32 GDI backend implemented; Linux (X11/Wayland) and macOS (Cocoa) backends are **Deferred** |
| Classes / OOP inheritance / async-await syntax | **Unsupported** | Not implemented in current grammar |

---

## 2. Lexical Conventions

- **Encoding:** UTF-8 source files; an optional leading UTF-8 BOM (`0xEF 0xBB 0xBF`) is stripped automatically.
- **Whitespace:** Space (`' '`), horizontal tab (`'\t'`), carriage return (`'\r'`), and newline (`'\n'`). Statements are newline-delimited or block-delimited (`{ ... }`).
- **Comments:** Single-line comments begin with `//` and extend to the end of the line. Block comments (`/* ... */`) are **not** supported.
- **Identifiers:** Begin with an ASCII letter or `_`, followed by ASCII letters, digits, or `_`. Case-sensitive.

### Keywords
- **Program / Structure:** `shuru`, `khatam`, `kaam`, `wapas`, `lao`
- **Declarations & I/O:** `maan_lo` (optional prefix), `dikhao` / `dikha` (parentheses optional), `pucho` / `puch` (parentheses optional)
- **Control Flow:** `agar`, `toh` (optional), `nahi_to`, `warna`, `jab_tak`, `har_ek`, `in`, `bar_bar` (alias `repeat`), `rok_do` / `bas_kar`, `aage_badho` / `agla`
- **Exceptions:** `koshish` / `try`, `pakdo`
- **Constants & Logic:** `sahi` (`true`), `galat` (`false`), `khali` (`null`), `and`, `or`, `not`
- **Built-in Statements / Expressions:** `dikha`, `puch`, `number`, `text`, `lambai`, `jodo`, `random_num`, `ruko`, `saaf_karo`, `sort_karo`

---

## 3. Literals & Data Types

1. **Number (`number`):** 64-bit IEEE-754 floating-point (`double`). Supports integer and decimal literals (e.g., `42`, `3.14`).
2. **String (`text`):** Double-quoted UTF-8 string (`"namaste"`). Supports `\n`, `\t`, `\"`, `\\` escapes.
3. **Boolean (`bool`):** `sahi` (true) and `galat` (false).
4. **Null (`khali`):** Represents absence of a value.
5. **List (`list`):** Ordered heterogeneous dynamic array `[1, "a", sahi]`. Zero-indexed (`xs[0]`).
6. **Dictionary (`dict`):** String-keyed associative map `{"name": "Anuj", "role": "dev"}`.

---

## 4. Variables, Optional Static Typing & Inference

Variables are declared on first assignment:
```naag
x = 10
naam: text = "N.A.A.G."
items: list<number> = [1, 2, 3]
```

- **Optional Type Annotations:** Supported on variable declarations (`name: Type = expr`), function parameters (`kaam f(a: number) -> text`), and return types (`-> Type`).
- **Nullable Types:** `Type?` allows `khali` in addition to `Type`.
- **Generic Collections:** Single-level `list<T>` and `dict<K, V>` are supported. Nested generics (e.g., `list<list<number>>`) are rejected at compile time.
- **Type Inference:** When unannotated, variables infer their static type from the initializer when deterministic; dynamic variables remain compatible with dynamic call sites unless explicitly annotated.
- **Compile-Time Check (`nvm check <file.ng>`):** Performs lexing, parsing, and type checking without executing runtime code.

---

## 5. Operators & Precedence

From lowest to highest precedence:
1. Assignment: `=`
2. Logical OR: `or`
3. Logical AND: `and`
4. Equality: `==`, `!=`
5. Comparison: `<`, `<=`, `>`, `>=`
6. Additive: `+`, `-`
7. Multiplicative: `*`, `/`, `%`
8. Exponentiation: `**` (right-associative)
9. Unary: `not`, `-`
10. Call, Indexing & Grouping: `f(...)`, `obj[idx]`, `(...)`

---

## 6. Control Flow & Functions

N.A.A.G. supports **both** beginner-friendly brace-free blocks (`shuru ... khatam`, `agar ... toh ... warna ... khatam`) and classic `{ ... }` blocks:

```naag
shuru
    maan_lo umar = 20
    agar umar >= 18 toh
        dikhao "Aap vote kar sakte ho"
    warna
        dikhao "Aap abhi chhote ho"
    khatam
khatam
```

- **Program Entry:** `shuru ... khatam` or `shuru { ... } khatam` (also optional for quick scripts).
- **Conditionals:** `agar <cond> toh ... [nahi_to <cond> toh ...] [warna ...] khatam` (or with `{ ... }`).
- **Loops:**
  - `jab_tak <cond> [toh] ... khatam` (or `{ ... }`)
  - `har_ek <var> in <list_or_dict> [toh] ... khatam` (or `{ ... }`)
  - `bar_bar <count> [toh] ... khatam` (or `{ ... }`)
  - `rok_do` / `bas_kar` (`break`) and `aage_badho` / `agla` (`continue`)
- **Functions & Return Semantics:**
  ```naag
  kaam jodo_num(a: number, b: number) -> number
      wapas a + b
  khatam
  ```
  `wapas` returns a value immediately (or `khali` if omitted). Reaching the end of a function implicitly returns `khali`.

---

## 7. Modules, Exceptions, FFI & Concurrency

- **Module Imports:** `lao "math_box"` loads a built-in module; `lao "./utils.ng"` loads a relative source module; `lao "pkg_name"` resolves an installed package from `naag_packages/`.
- **Exceptions:**
  ```naag
  try {
      x = 10 / 0
  } pakdo e {
      dikha("Caught: " + text(e))
  }
  ```
- **C ABI FFI (`lao "ffi_box"`):** `ffi_open(path)`, `ffi_bind(handle, sym, "ret:arg1,arg2")`, `ffi_call(fn, [args])`, `ffi_close(handle)`. Setting `NAAG_FFI_ALLOWED_DIR` restricts library loading to canonicalized paths inside that directory.
- **Worker-VM Concurrency (`lao "task_box"`):** `task_spawn("fn_name", [args])`, `task_wait(handle)`, `task_done(handle)`, `task_cancel(handle)`. Workers execute in isolated VM instances and do not share mutable global state.

---

## 8. Bytecode Format & Runtime Limits

- **`.ngc` v1 Format:** Magic `NAAG\x01`, little-endian constant pool (`<IBd` / UTF-8 strings), little-endian 9-byte instructions (`<BIi`), and function table.
- **Safety Limits (`include/vm.hpp`):**
  - `kMaxCallDepth = 1000`
  - `kMaxStackSize = 65536`
  - `kMaxCollectionSize = 1000000`
- **Runtime Errors:** Division/modulo by zero, negative/non-integer/out-of-bounds indices, invalid `pow`, undefined variables, type/arity mismatches, and stack/recursion limits raise catchable VM runtime errors (or exit non-zero if uncaught).
