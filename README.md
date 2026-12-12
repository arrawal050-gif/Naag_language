<p align="center">
  <img src="assets/naag_logo.png" alt="N.A.A.G. Official Logo" width="140">
</p>

# Naag Programming Language (`NVM`)

**Naag** is a standalone Hinglish programming language compiled to `.ngc` binary bytecode and executed by the stack-based **Naag Virtual Machine (`nvm.exe`)**, built in C++17.

---

## Building

Run `build.bat` from the repository root:

```bat
build.bat
```

This compiles `src/*.cpp` with `g++ -std=c++17 -O2 -Wall -Wextra -static` into `bin\nvm.exe` and `bin\naag_idle.exe`.

To run the automated regression test suite:

```bat
python tests\run_tests.py
```

---

## CLI Usage

```text
nvm                    Start interactive Hinglish REPL
nvm <file.ng>          Compile and run a .ng source file directly
nvm compile <file.ng>  Compile .ng source into .ngc binary bytecode
nvm run <file.ngc>     Execute a compiled .ngc bytecode file
nvm fix <file.ng>      Auto-fix common syntax errors in .ng
nvm --fix <file.ng>    Auto-fix syntax errors and run immediately
nvm debug <file.ng>    Launch interactive CLI debugger
nvm --dap              Start VS Code Debug Adapter (DAP)
```

---

## Language Keywords & Builtins

| Keyword / Builtin | Purpose |
|---|---|
| `shuru { ... } khatam` | Program entry and exit boundaries |
| `dikha(expr)` | Print value to stdout |
| `puch(prompt)` | Read a line from stdin as `text` |
| `sahi` / `galat` | Boolean literals (`true` / `false`) |
| `khali` | Null literal |
| `and`, `or`, `not` | Logical operators |
| `agar` / `nahi_to` / `warna` | `if` / `else if` / `else` conditionals |
| `jab_tak` | `while` loop |
| `bas_kar` / `agla` | `break` / `continue` inside loops (`jab_tak`, `har_ek`, `bar_bar`) |
| `har_ek x in list` | For-each loop over a list |
| `bar_bar N { ... }` / `repeat` | Repeat loop `N` times |
| `try { ... } pakdo err { ... }` | Exception handling |
| `kaam` / `wapas` | Function declaration and `return` |
| `number(val)` / `text(val)` | Type conversion builtins |
| `lambai(x)` / `jodo(list, item)` / `sort_karo(list)` | Collection & string utilities |
| `random_num(min, max)` / `ruko(sec)` / `saaf_karo()` | Random, sleep, and clear-screen builtins |
| `lao "module"` | Import a standard library module |

---

## Standard Library (`lao`)

Available modules in `src/stdlib.cpp`:
- `math_box`: `total`, `average`, `sabse_bada`, `sabse_chhota`, `power`, `root`
- `file_box`: `file_padho`, `file_likho`, `file_jodo`, `script_path` (resolves a path relative to the executing `.ng`/`.ngc` script's directory, falling back to CWD in the REPL)
- `table`: `csv_kholo`, `rows_gino`, `filter_bada`, `table_dikhao`, `csv_save`
- `web`: `page_banao`, `heading`, `para`, `button`, `static_folder`, `html_bhejo`, `json_bhejo`, `route_get`, `route_post`, `site_chalao`, `http_get`, `http_post`
- `game` *(Windows Win32 GDI)*: `game_window`, `player_banao`, `gravity_lagao`, `platform_banao`, `coin_banao`, `enemy_banao`, `camera_follow`, `game_chalao`
- `ml_box`: `train_regression`, `predict_regression`, `train_knn`, `predict_knn`, `kmeans_cluster`, `neural_banao`, `neural_train`, `neural_predict`
- `ai_box`: `ai_local_pucho`, `ai_gemini_pucho`
- `json_box`: `json_padho`, `json_likho`
- `system`: `chalao`, `files_dikhao`, `file_hai`, `folder_banao`, `samay`, `env_pucho`
- `text_box`: `tukde`, `jod_do`, `badlo`, `dhundo`, `chhota`, `bada`, `saaf_text`
- `awaz` *(Windows SAPI/Beep)*: `bolo`, `awaz_bajao`, `beep`
- `hardware`: `serial_kholo`, `serial_likho`, `serial_padho`, `serial_band`

---

## Examples

Run examples from the repository root directory (for relative paths in `04_csv_and_web.ng`):

- `examples/01_basics.ng` — Variables, arithmetic, precedence, concatenation, type conversions
- `examples/02_logic_loops.ng` — Nested `agar`/`nahi_to`/`warna` and `jab_tak` with `agla`/`bas_kar`
- `examples/03_functions_lists.ng` — Recursive `kaam` functions and dynamic `list` operations
- `examples/04_csv_and_web.ng` — `math_box`, `file_box`, `table` (`examples/students.csv`), and `web` server
- `examples/05_fullstack_site/backend.ng` — Fullstack web app
- `examples/06_mario_game.ng` — Windows GDI 2D game
- `examples/07_ai_ml_demo.ng` — `ml_box` XOR neural network demo
- `examples/08_kids_easy_mode.ng` — Kid-friendly mode without `shuru`/`khatam`
- `examples/09_full_power_demo.ng` — `system` and `json_box` demo
- `examples/ar_labs_naag/server.ng` — A.R. Labs web server
