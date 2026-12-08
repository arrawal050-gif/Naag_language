# RFC-0001: Milestone 5.0 — Hinglish-First Language Design & Beginner Experience

- **Author:** Anuj Rawal / A.R. Labs
- **Status:** Draft (For Review — **Not Yet Implemented in Compiler**)
- **Created:** 2026-12-08
- **Target:** N.A.A.G. Milestone 5.0

---

## 1. Summary & Motivation

N.A.A.G. (*Native, Accessible, Adaptive, General-purpose*) is designed for everyday Indian learners — Class 5 students, school/college students, non-programmers, and adults 60+ — using **conversational Roman-script Hinglish** typed on a standard English keyboard.

- **Roman Hinglish first:** Natural everyday words (`shuru`, `khatam`, `maan_lo`, `dikhao`, `pucho`, `agar`, `toh`, `warna`, `jab_tak`, `har_ek`, `kaam`, `wapas`, `lao`, `koshish`, `pakdo`, `rok_do`, `aage_badho`).
- **English where natural:** Familiar technical nouns remain in English (`number`, `text`, `list`, `dictionary`, `file`, `function`, `data`, `website`, `server`, `class`, `module`, `package`, `AI`) rather than artificial Sanskritized translations.
- **Devanagari optional:** Never mandatory, never the default editor/tutorial experience, and never a release blocker.
- **Native C++17 + NVM underneath:** Single compiler, single `.ngc` bytecode format, single runtime.

---

## 2. Central Keyword & Alias Registry

All aliases map to the **exact same `TokenType`** in `src/lexer.cpp` and `include/naag_keywords.hpp`. No separate compilers or runtimes are created.

| Concept | Canonical Hinglish (5.0 Primary) | Preserved Backward-Compatible Keyword(s) | Internal `TokenType` | Current Compiler Status |
|---|---|---|---|---|
| Program start | `shuru` | `shuru` | `SHURU` | Implemented |
| Program / block end | `khatam` | `khatam` | `KHATAM` | Implemented (after `}`) |
| Variable declaration | `maan_lo` | *(bare `x = ...` remains valid)* | `MAAN_LO` (new) | **Proposed (5.0)** |
| Print output | `dikhao` | `dikha` | `DIKHA` | `dikha` Implemented; `dikhao` **Proposed** |
| Read input | `pucho` | `puch` | `PUCH` | `puch` Implemented; `pucho` **Proposed** |
| Conditional | `agar` | `agar` | `AGAR` | Implemented |
| Conditional "then" | `toh` | *(optional `{` remains valid)* | `TOH` (new) | **Proposed (5.0)** |
| Else-if | `nahi_to` | `nahi_to` | `NAHI_TO` | Implemented |
| Else | `warna` | `warna` | `WARNA` | Implemented |
| While loop | `jab_tak` | `jab_tak` | `JAB_TAK` | Implemented |
| For-each loop | `har_ek ... in` | `har_ek ... in` | `HAR_EK`, `IN` | Implemented |
| Repeat N times | `bar_bar` | `bar_bar`, `repeat` | `BAR_BAR` | Implemented |
| Break loop | `rok_do` | `bas_kar` | `BAS_KAR` | `bas_kar` Implemented; `rok_do` **Proposed** |
| Continue loop | `aage_badho` | `agla` | `AGLA` | `agla` Implemented; `aage_badho` **Proposed** |
| Function & return | `kaam`, `wapas` | `kaam`, `wapas` | `KAAM`, `WAPAS` | Implemented |
| Module import | `lao` | `lao` | `LAO` | Implemented |
| Try / Catch | `koshish`, `pakdo` | `try`, `pakdo` | `TRY`, `PAKDO` | `try`/`pakdo` Implemented; `koshish` **Proposed** |
| Booleans & Null | `sahi`, `galat`, `khali` | `sahi`, `galat`, `khali` | `SAHI`, `GALAT`, `KHALI` | Implemented |
| Logic operators | `and`, `or`, `not` | `and`, `or`, `not` | `AND`, `OR`, `NOT` | Implemented |

---

## 3. Grammar Evolution & Compatibility Plan

### 3.1 Existing Brace-Based Syntax (100% Preserved)
Existing `.ng` programs and `.ngc` v1 bytecode continue to compile and run unchanged:
```naag
shuru {
    umar = 20
    agar umar >= 18 {
        dikha("Aap vote kar sakte ho")
    } warna {
        dikha("Aap abhi chhote ho")
    }
} khatam
```

### 3.2 Proposed Conversational Hinglish Syntax (Milestone 5.0)
> [!NOTE]
> The brace-less `shuru ... khatam`, `agar ... toh ... warna ... khatam`, `maan_lo`, and paren-optional `dikhao expr` forms below are **proposed for Milestone 5.0 implementation** and are **not yet accepted by the current Phase 4 compiler** (which currently requires `{ ... }` and `dikha(...)`).

1. **Optional `maan_lo` prefix:** `maan_lo x = expr` or `maan_lo x: number = expr` compiles identically to `x = expr`.
2. **Paren-optional `dikhao` / `dikha` statement:**
   - `dikhao("Namaste")` (with parens) AND `dikhao "Namaste " + naam` (without parens, consuming one expression on the statement) both emit `OP_PRINT`.
3. **Brace-optional blocks (`shuru ... khatam`, `agar ... toh ... warna ... khatam`, `jab_tak ... toh ... khatam`, `koshish ... pakdo e ... khatam`):**
   - If `{` follows `shuru` / condition / `warna` / `pakdo`, `parseBlock()` parses `{ ... }` as today.
   - If `toh` (or newline without `{`) is used, statements are parsed until matching `nahi_to` / `warna` / `pakdo` / `khatam`.
4. **Introductory Target Programs (Once 5.0 Compiler Changes Land):**
   ```naag
   shuru
       maan_lo naam = "Anuj"
       dikhao "Namaste " + naam

       maan_lo umar = 20
       agar umar >= 18 toh
           dikhao "Aap vote kar sakte ho"
       warna
           dikhao "Aap abhi chhote ho"
       khatam
   khatam
   ```
   ```naag
   shuru
       maan_lo naam = pucho("Aapka naam kya hai?")
       dikhao "Welcome " + naam
   khatam
   ```

---

## 4. Beginner-Friendly Diagnostics (Dual-Layer Errors)

Every compiler/runtime error preserves its technical diagnostic (with `Line` and `Col`) while presenting a clear Roman Hinglish explanation by default:

- **Undefined variable (`umar`):**
  - *Hinglish:* `'umar' naam ki koi value nahi mili. Kya aapne pehle maan_lo ka use karke ise banaya tha?`
  - *Technical:* `Undefined variable: umar`
- **Type mismatch (`expected number, got text`):**
  - *Hinglish:* `Yahan number chahiye tha, lekin aapne text diya hai. Ek baar apni value check karo.`
  - *Technical:* `Type error: cannot assign 'text' to 'x: number'`

---

## 5. Naag Studio Language Experience & Beginner Workflow

- **Default UI Labels (Roman Hinglish, with optional English toggle):**
  - `Naya Program`, `Program Chalao`, `Save Karo`, `Debug Karo`, `Galtiyan`, `Output Dekho`, `Examples`, `Seekhna Shuru Karo`, `Code Samjho`.
- **Beginner 5-Minute Workflow:**
  1. Open Naag Studio (`Naya Program`) or run `nvm init mera_program`.
  2. Type Roman Hinglish using a standard English keyboard (`shuru ... maan_lo ... dikhao ... khatam`).
  3. Click `Program Chalao` (or `nvm main.ng`).
  4. Read clear Hinglish feedback in `Output Dekho` / `Galtiyan` if a mistake happens.
  5. Graduate naturally to `kaam`, `list`, `dictionary`, `nvm check`, `nvm pkg`, `ffi_box`, and `task_box`.

---

## 6. Backward Compatibility & Implementation Plan

1. **Step 1 (Lexer & Keyword Registry):** Add `maan_lo`, `dikhao`, `pucho`, `toh`, `koshish`, `rok_do`, `aage_badho` to `include/naag_keywords.hpp`, `include/token.hpp`, and `src/lexer.cpp` mapping aliases to existing tokens.
2. **Step 2 (Parser Extensions in `src/compiler.cpp`):** Add `maan_lo`, paren-optional `dikhao`, and brace-optional `toh ... khatam` / `shuru ... khatam` without breaking any existing `{ ... }` syntax.
3. **Step 3 (Dual-Layer Hinglish Diagnostics & Studio UI):** Update VM/compiler error messages and `src/naag_idle.cpp` default Hinglish labels + English toggle.
4. **Step 4 (Verification):** All 154 existing regression tests must continue passing + new Hinglish-first syntax & diagnostic tests.
