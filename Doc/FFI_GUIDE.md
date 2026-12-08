# N.A.A.G. C ABI Native Interoperability (`Doc/FFI_GUIDE.md`)

## 1. Overview
`ffi_box` provides a controlled C ABI foreign-function interface for N.A.A.G. using OS dynamic library APIs (`LoadLibraryA` / `GetProcAddress` on Windows, `dlopen` / `dlsym` on Linux/macOS).

## 2. API (`lao "ffi_box"`)
- `ffi_open(lib_path)` -> returns numeric library handle (`>= 1`).
- `ffi_bind(lib_handle, symbol_name, signature)` -> binds a C symbol with explicit signature `"<ret>:<arg1>,<arg2>"`, returning function handle (`>= 1`).
- `ffi_call(fn_handle, [args...])` -> validates argument count & types, converts to C ABI values, calls symbol, returns converted result (`khali` for `void`).
- `ffi_close(lib_handle)` -> unloads library and invalidates all bound function handles for that library.

## 3. Supported C ABI Types & Signatures
- **Types:** `i32`, `i64`, `u32`, `f64`, `bool`, `str` (`const char*`), `void` (return / empty arg list).
- **String lifetime:** Input `str` arguments pass a `const char*` valid for the duration of `ffi_call`; returned `str` (`const char*`) is immediately copied into a N.A.A.G. string (must be null-terminated or `NULL`).
- **Supported trampolines:** `i32:i32,i32`, `i64:i64,i64`, `u32:u32,u32`, `f64:f64,f64`, `f64:f64`, `i32:i32`, `i32:str`, `str:str`, `bool:bool`, `void:i32`, `void:void`, `i32:void`, `f64:void`, `str:void`.

## 4. Security Model
- **Not sandboxed:** Trusted native libraries execute with the permissions of the host `nvm` process.
- Native libraries are **never** loaded automatically by `nvm pkg install` or `lao`.
- Set `NAAG_FFI_ALLOWED_DIR` to restrict `ffi_open` to a canonical allowed directory.
- Symbol names are validated (`[A-Za-z_][A-Za-z0-9_]*`), numeric conversions check finiteness and integer bounds, and closed handles cannot be reused.
