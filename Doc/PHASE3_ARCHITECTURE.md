# N.A.A.G. Phase 3 — Architecture Audit & Roadmap

**Repository:** `D:\Naag_language` (baseline branch `phase-2-ecosystem`, commit `9e2421f`)  
**Language:** C++17 | **Bytecode Format:** `NAAG` magic, version `0x01`

---

## 1. Current Architecture

1. **Runtime Value Representation (`include/bytecode.hpp`):**
   - `Value = std::variant<double, std::string, bool, std::nullptr_t, ListPtr, TablePtr, DictPtr>`.
   - `ListPtr`, `TablePtr`, `DictPtr` are `std::shared_ptr` wrappers around `ValueList` (`std::vector<Value>`), `TableData` (`headers`, `rows`), and `ValueDict` (`std::unordered_map<std::string, Value>`).
   - No garbage collector or cycle collector; reference-counted `std::shared_ptr` handles acyclic lifetimes.
2. **Variable & Function Scope Handling (`include/compiler.hpp`, `include/vm.hpp`):**
   - `CallFrame` stores `locals` (`std::unordered_map<std::string, Value>`), `code` pointer, `ip`, and `functionName`.
   - Top-level `shuru { ... } khatam` executes in `frames_[0]`. Functions (`kaam`) execute in new `CallFrame`s pushed onto `frames_` (max depth `kMaxCallDepth = 1000`).
   - Variables are dynamically scoped per frame (no lexical closures or nested functions).
   - User source modules (`lao "mod"`) compile top-level statements into isolated `__mod_init_<N>` functions executed once per import, while `kaam` functions register in `chunk_.functions`.
3. **Function Calling Convention (`src/vm.cpp`):**
   - Arguments are evaluated left-to-right onto `stack_`, then `OP_CALL <fnIdx>` pops `arity` arguments into the new `CallFrame::locals` map.
   - Native calls (`OP_CALL_NATIVE`) pop `arity` arguments and invoke `StdLib::callNative(fnName, args, line)`.
   - HTTP route callbacks re-enter `NVM::invokeFunction()` via `StdLib::setFunctionInvoker`.
4. **Stack & Exception Propagation:**
   - Operand stack `stack_` (`kMaxStackSize = 65536`), collection literal cap `kMaxCollectionSize = 1000000`.
   - `TryHandler { frameDepth, catchIp, stackSize }` pushed by `OP_TRY_BEGIN`, popped by `OP_TRY_END` (including compiler-emitted `OP_TRY_END` before `wapas`, `bas_kar`, `agla`) or `catch (const std::runtime_error&)`.
5. **Bytecode Serialization (`src/serializer.cpp`):**
   - `NAAG` + `0x01` + `constCount` + tagged constants (`NUMBER`, `STRING`, `BOOL`, `NULL_T`) + `codeCount` + `9`-byte instructions (`uint8_t op`, `uint32_t operand`, `int32_t line`) + `funcCount` + functions + `validateCodeBlock` post-load checks.
   - **Limitation:** `writeRaw`/`readRaw` writes host-endian `double`/`uint32_t`/`int32_t` directly (portable across x86_64/arm64 little-endian Windows/Linux/macOS, but not explicitly endian-normalized).
6. **Platform-Specific Dependencies:**
   - `src/stdlib.cpp`: Win32 GDI (`game`), WinHTTP (`http_get`/`http_post`), Winsock2 vs POSIX sockets (`site_chalao`), WinMM/SAPI (`awaz`), Win32 `CreateFileA` vs termios (`hardware`), `_popen`/`popen` (`chalao`).
   - `src/pkg.cpp`: `#ifdef _WIN32` `GetFileAttributesW` (`FILE_ATTRIBUTE_REPARSE_POINT`) for NTFS junction rejection.
   - `src/dap.cpp`: `_setmode(_fileno(stdin/stdout), _O_BINARY)` on Windows for binary DAP framing.
   - `src/naag_idle.cpp`: Standalone Win32 GUI IDE (`Msftedit.dll` RichEdit).

---

## 2. Architectural Limitations & Phase 3 Improvements

| Area | Current Limitation | Phase 3 Direction |
|---|---|---|
| **Build & Portability** | Windows uses `build.bat`, Linux/macOS use inline `g++`/`clang++` commands in `ci.yml`. | Add `CMakeLists.txt` building portable `nvm` cleanly on Windows, Linux, macOS while keeping `build.bat` & `naag_idle.exe` intact. |
| **Type System** | Purely dynamic at compile time; no optional type annotations or static mismatch diagnostics. | Add optional type annotations (`number`, `text`, `bool`, `list`, `dict`, `any`, `khali`) + local type inference & static checker (`nvm check`) preserving 100% of untyped `.ng` code. |
| **Native Interop (FFI)** | Built-in `StdLib` only; user `.ng` code cannot call external C shared libraries. | Controlled C ABI bridge (`dlopen`/`LoadLibraryA`) with explicit signature declarations, allowed-path policy, and safe primitive/string/void marshaling. |
| **Concurrency** | Single `NVM` instance with mutable `stack_`, `frames_`, `loadedModules_`, and global `StdLib` state. | Isolated worker-VM task model (`NVM` per task) with explicit futures/handles and no shared mutable `ListPtr`/`DictPtr` across threads. |
| **Performance** | `std::unordered_map<std::string, Value>` variable lookup per `OP_LOAD_VAR`/`OP_STORE_VAR`; `OP_CALL_NATIVE` looks up string names per call; no constant folding/peephole pass. | Reproducible `benchmarks/` suite, optional VM `--profile` counters, constant folding, and peephole/dispatch optimizations. |
| **Native Apps** | `game` module is Win32 GDI only. | Document and implement a portable native window/drawing/event abstraction separating portable `nvm` from OS backends. |

---

## 3. Compatibility, Memory-Safety & Security Considerations
- **`.ngc` Version `0x01` Compatibility:** Preserved unconditionally. Any Phase 3 metadata/opcodes requiring binary changes will introduce an explicit `0x02` version while keeping the `0x01` reader intact.
- **Memory Safety:** Task isolation ensures each concurrent task owns its own `NVM` instance (`stack_`, `frames_`, `Value` heap objects) so `std::shared_ptr` refcounts are never mutated concurrently across threads.
- **FFI Security:** Native library loading is explicit, never automatic from downloaded packages, validates symbol names and argument types, and is documented as executing with host process privileges (not sandboxed).
