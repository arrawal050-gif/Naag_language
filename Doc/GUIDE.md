# N.A.A.G. Official Developer Documentation

**N.A.A.G.** — *Native, Accessible, Adaptive, General-purpose*  
Created by **Anuj Rawal** | **A.R. Labs**

---

## 1. Getting Started
N.A.A.G. is a standalone compiled programming language with natural Hinglish syntax, a C++17 compiler, `.ngc` binary bytecode, a stack-based virtual machine (`nvm`), an interactive `>>>` REPL, a package manager, and the **Naag Studio** IDE (`naag_idle.exe`). No external Python or Node.js runtime is required to execute `.ng` or `.ngc` programs.

Quick start:
```bash
nvm init hello_world
cd hello_world
nvm run
```

## 2. Installation
- **Windows:** Run `NaagSetup-1.0.0-win64.exe` (or `build.bat` from source with MinGW-w64 GCC). This installs `bin\nvm.exe`, `bin\naag_idle.exe`, `Doc\`, `examples\`, and `vscode-naag\`, and adds `bin\` to `PATH`.
- **Linux / macOS:** Build `bin/nvm` with C++17 (`g++` or `clang++`) or run `install.sh`.
- Verify installation:
```bash
nvm --version
```

## 3. First N.A.A.G. Program
Create `hello.ng`:
```ng
shuru {
    naam = "A.R. Labs"
    dikha("Namaste from " + naam + "!")
} khatam
```
Run it:
```bash
nvm hello.ng
```

## 4. Language Syntax
- Programs use `shuru { ... } khatam` (optional in single-statement REPL inputs).
- Single-line comments start with `//`.
- Statements are newline-separated; blocks use `{ ... }`.

## 5. Variables and Data Types
Variables are dynamically typed:
- **Numbers:** `42`, `3.14`, `1e5`, `2.5e-3`
- **Strings:** `"Namaste\n"` (supports `\n`, `\t`, `\r`, `\\`, `\"`, `\0`)
- **Booleans:** `sahi` (true), `galat` (false)
- **Null:** `khali`
- **Type conversion:** `number("42")`, `text(42)`

## 6. Conditions and Loops
```ng
agar marks >= 90 {
    dikha("A+")
} nahi_to marks >= 70 {
    dikha("B+")
} warna {
    dikha("Practice more")
}

i = 0
jab_tak i < 5 {
    i = i + 1
    agar i == 2 { agla }
    agar i == 4 { bas_kar }
    dikha(i)
}

har_ek item in [10, 20, 30] {
    dikha(item)
}

bar_bar 3 {
    dikha("Repeat!")
}
```

## 7. Functions
```ng
kaam jodo_num(a, b) {
    wapas a + b
}

shuru {
    dikha(jodo_num(10, 20))
} khatam
```

## 8. Lists and Dictionaries
```ng
nums = [10, 20, 30]
jodo(nums, 40)
sort_karo(nums)
dikha(lambai(nums))

user = {"name": "Anuj", "role": "Engineer"}
dikha(user["name"])
```

## 9. Exception Handling
```ng
try {
    x = 10 / 0
} pakdo err {
    dikha("Caught: " + text(err))
}
```
`bas_kar`, `agla`, and `wapas` safely unwind active `try` handlers.

## 10. Native Modules
Load built-in C++ standard library modules with `lao`:
- `math_box`: `total`, `average`, `sabse_bada`, `sabse_chhota`, `power`, `root`
- `file_box`: `file_padho`, `file_likho`, `file_jodo`, `script_path`
- `table`: `csv_kholo`, `rows_gino`, `filter_bada`, `table_dikhao`, `csv_save`
- `web`: `page_banao`, `heading`, `para`, `button`, `static_folder`, `html_bhejo`, `json_bhejo`, `route_get`, `route_post`, `site_chalao`, `http_get`, `http_post`
- `json_box`: `json_padho`, `json_likho`
- `system`: `chalao`, `files_dikhao`, `file_hai`, `folder_banao`, `samay`, `env_pucho`
- `text_box`: `tukde`, `jod_do`, `badlo`, `dhundo`, `chhota`, `bada`, `saaf_text`
- `ml_box`: `train_regression`, `predict_regression`, `train_knn`, `predict_knn`, `kmeans_cluster`, `neural_banao`, `neural_train`, `neural_predict`
- `ai_box`: `ai_local_pucho`, `ai_gemini_pucho`
- `game` *(Windows)*, `awaz` *(Windows)*, `hardware` *(Serial)*

## 11. User Modules
Import local `.ng` files or installed packages via `lao`:
```ng
shuru {
    lao "naag_math_pkg"
    dikha(square_num(9))
} khatam
```
- Built-in native modules always take precedence (package names cannot collide with native modules).
- Repeated `lao` calls are deduplicated (module top-level init runs once).
- Module top-level variables are scope-isolated in an init frame.
- Circular imports are detected and rejected at compile time.

## 12. Project Management
Standard project layout:
```text
my_project/
  naag.json
  src/main.ng
  packages/
  assets/
  build/
  tests/test_main.ng
  README.md
```
Commands:
- `nvm init <name>` / `nvm new <name>`
- `nvm run` (runs `entry` from `naag.json`)
- `nvm build` (compiles `entry` to `build/<name>.ngc`)
- `nvm check [file.ng]` (compile-only diagnostics without execution)
- `nvm clean` (removes `build/*.ngc`)

## 13. Package Manager
Offline-first package management with `naag-lock.json` integrity checksums (`fnv1a64`):
- `nvm pkg init [name]` — create a package (`naag-package.json` + `src/main.ng`)
- `nvm pkg add <path_or_name> [--dev]` — validate & install dependency into `packages/`
- `nvm pkg remove <name>` — remove dependency and update `naag-lock.json`
- `nvm pkg install` — resolve transitive graph (detecting cycles & version conflicts) and update `naag-lock.json`
- `nvm pkg list` — show declared & installed packages
- `nvm pkg verify` — verify installed files against `naag-lock.json` checksums

Security guarantees:
- Validates package names, semver (`X.Y.Z`), and relative paths (blocks `..`, absolute paths, and symlinks).
- Never executes package install scripts or shell commands.

## 14. Naag Studio
Run `naag_idle.exe` (Windows) for the dark-theme IDE featuring:
- Line-number gutter & clickable breakpoint dots (`F9`)
- Multi-tab editor (`Ctrl+N`, `Ctrl+O`, `Ctrl+S`, `Ctrl+W`)
- Syntax highlighting & auto-indentation
- Intelligent autocomplete (`Ctrl+Space` or while typing)
- Find (`Ctrl+F`) & Go To Line (`Ctrl+G`)
- Compile-only diagnostics (`F7` / auto on Save) via `nvm check`
- Run (`F5`), Build (`Ctrl+B`), Stop (`Shift+F5`)
- Integrated DAP debugger (`F6` Start/Continue, `F10` Step Over, `F11` Step Into, `Shift+F6` Stop)

## 15. VS Code Integration
Install `vscode-naag/` into `~/.vscode/extensions/naag-lang.naag-language-2.0.0` (or package with `vsce package`). Provides `.ng` grammar, snippets (`shuru`, `agar`, `jab_tak`, `har_ek`, `kaam`, `try`, `lao`), completions, live `nvm check` diagnostics, Run (`Ctrl+F5`), Build, and DAP debugging.

## 16. Debugging
- **CLI Debugger:** `nvm debug <file.ng>` (`b <line>`, `c`, `n`, `s`, `p <var>`, `vars`, `stack`, `q`)
- **DAP Server:** `nvm --dap` (used by VS Code & Naag Studio)

## 17. CLI Reference
| Command | Description |
|---|---|
| `nvm` | Start interactive `>>>` REPL |
| `nvm <file.ng>` | Compile and execute `.ng` file |
| `nvm init [name]` | Initialize project |
| `nvm new <name>` | Create project directory |
| `nvm run` | Run project from `naag.json` |
| `nvm run <file.ngc>` | Execute `.ngc` bytecode |
| `nvm build` | Build project to `build/<name>.ngc` |
| `nvm check [file.ng]` | Compile-only syntax/import check |
| `nvm clean` | Clean `build/*.ngc` |
| `nvm compile <file.ng>` | Compile `<file.ng>` to `.ngc` |
| `nvm pkg <subcmd>` | Package manager (`init`, `add`, `remove`, `install`, `list`, `verify`) |
| `nvm fix <file.ng>` | Auto-fix common syntax errors |
| `nvm debug <file.ng>` | Interactive CLI debugger |
| `nvm --dap` | Start DAP server |
| `nvm --version` | Print version |

## 18. Package Development
1. Run `nvm pkg init my_lib`
2. Implement reusable `kaam` functions in `src/main.ng`
3. Document usage in `README.md` and add tests in `tests/`
4. Consumers install locally with `nvm pkg add ../my_lib` and import with `lao "my_lib"`.

## 19. Troubleshooting
- **Relative file paths fail from another working directory:** Wrap resource paths in `script_path("file.csv")` from `file_box`.
- **`nvm pkg verify` fails:** Run `nvm pkg install` to restore expected package files and `naag-lock.json` checksums.
- **Circular import error:** Break the cycle between modules so dependencies form a DAG.

## 20. API Reference
- `script_path(rel)` (`file_box`): Resolves `rel` relative to the executing `.ng`/`.ngc` file's directory (absolute paths unchanged; falls back to CWD in REPL).
- `site_chalao(port)` (`web`): HTTP/1.1 server enforcing 64 KiB header cap (`431`), 4 MiB request cap (`413`), strict `Content-Length` validation (`400`), and 5s client receive timeout.
