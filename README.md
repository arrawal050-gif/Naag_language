# Naag Programming Language (`NVM`)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25123218.svg)](https://doi.org/10.5281/zenodo.25123218)

**Naag** is a standalone Hinglish programming language compiled to `.ngc` binary bytecode and executed by the stack-based **Naag Virtual Machine (`nvm.exe`)**, built in C++17.

---

## Building

Run `build.bat` from `D:\Naag_language`:

```bat
build.bat
```

This compiles `src/*.cpp` with `g++ -std=c++17 -O2 -Wall -Wextra -static -Iinclude ... -lws2_32` into `D:\Naag_language\bin\nvm.exe`.

---

## CLI Usage

```text
nvm <file.ng>          Compile and run a .ng source file directly
nvm compile <file.ng>  Compile .ng source into .ngc binary bytecode
nvm run <file.ngc>     Execute a compiled .ngc bytecode file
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
| `bas_kar` / `agla` | `break` / `continue` inside `jab_tak` |
| `kaam` / `wapas` | Function declaration and `return` |
| `number(val)` / `text(val)` | Type conversion builtins |
| `lambai(x)` | Length of a `list` or `text` |
| `jodo(list, item)` | Append `item` to `list` |
| `lao "module"` | Import a standard library module |

---

## Standard Library (`lao`)

### `math_box`
- `total(list)` — Sum of numbers in `list`
- `average(list)` — Mean of numbers in `list`
- `sabse_bada(list)` — Maximum number in `list`
- `sabse_chhota(list)` — Minimum number in `list`
- `power(base, exp)` — `base` raised to `exp`
- `root(num)` — Square root of `num`

### `file_box`
- `file_padho(path)` — Read file contents as `text`
- `file_likho(path, content)` — Overwrite file with `content`
- `file_jodo(path, content)` — Append `content` to file

### `table` (CSV Engine)
- `csv_kholo(path)` — Load a CSV file into a table
- `rows_gino(tbl)` — Return row count
- `filter_bada(tbl, col_name, min_val)` — Return a new table where `col_name > min_val`
- `table_dikhao(tbl)` — Print an aligned ASCII box table
- `csv_save(tbl, path)` — Export table back to CSV

### `web` (Local HTTP Server)
- `page_banao(title)` — Start a new HTML page
- `heading(text)` — Add an `<h1>` heading
- `para(text)` — Add a `<p>` paragraph
- `button(label, alert_msg)` — Add an interactive button
- `site_chalao(port)` — Serve the page at `http://localhost:<port>`

---

## Examples

- `examples/01_basics.ng` — Variables, arithmetic, precedence, concatenation, type conversions
- `examples/02_logic_loops.ng` — Nested `agar`/`nahi_to`/`warna` and `jab_tak` with `agla`/`bas_kar`
- `examples/03_functions_lists.ng` — Recursive `kaam` functions and dynamic `list` operations
- `examples/04_csv_and_web.ng` — `math_box`, `file_box`, `table` (`students.csv`), and `web` server

---

## Author & Attribution

- **Founder & Inventor:** Anuj Rawal (A.R. Labs)
- **Official Website:** https://ar-labs-theta.vercel.app/
- **Zenodo DOI:** [10.5281/zenodo.25123218](https://doi.org/10.5281/zenodo.25123218)
- **License:** MIT License (see [LICENSE](LICENSE))
- **Citation:** Academic citation metadata is provided in [CITATION.cff](CITATION.cff):

```text
Rawal, A. (2026). Naag Programming Language (NVM) (v1.0.1). Zenodo. https://doi.org/10.5281/zenodo.25123218
```
