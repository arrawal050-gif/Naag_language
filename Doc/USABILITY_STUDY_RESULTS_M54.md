# N.A.A.G. Milestone 5.4 — Real-World Learner Validation & Usability Study

**Study Status:** `USER STUDY PENDING`  
*(No human participant sessions have been conducted yet. Zero participant results, timings, or quotes are fabricated in this document.)*

---

## 1. Frozen Test Build & Environment Specification

To ensure all participants evaluate the exact same software state, the following build is frozen for Testing Round 1:

- **Branch:** `phase-5-hinglish` (base commit `138a128f8234fe19e96205742cd3f222d762a1d2` + M5.2–M5.3.1 local workspace changes)
- **Portable Distribution Archive:** `release/naag-1.0.0-rc.1-win64-portable.zip`
- **Executables:** `bin/nvm.exe`, `bin/naag_idle.exe` (native C++17, zero Python/Node.js runtime dependency)
- **Default Configuration (Fresh Launch):**
  - `beginner_mode=1` (Beginner Mode enabled by default)
  - `hinglish_ui=1` (Roman Hinglish interface enabled by default)
  - `font_size_pt=12` (adjustable `9pt–24pt`)
  - `high_contrast=0`, `reduced_motion=0`, `learner_pace=1` (`General`)
- **Offline Resources Bundled:**
  - `resources/lessons.txt` (30 structured lessons, Levels 1–3)
  - `resources/exercises.txt` (8 interactive exercises across 6 types)
  - `examples/beginner_gallery/` (11 beginner programs)
  - `examples/projects_learning/` (10 intermediate & advanced project packs + `resources/projects.txt`)
- **Automated Software Baseline:** `212 passed, 0 failed` (`python tests/run_tests.py`)

---

## 2. Study Objectives
1. Determine whether people who have **never written code** can independently open Naag Studio, write and run basic N.A.A.G. Hinglish programs, understand error explanations, and save/reopen their work.
2. Identify which Hinglish keywords (`maan_lo`, `dikhao`, `pucho`, `agar`, `toh`, `warna`, `khatam`), UI controls, or lesson steps cause hesitation or confusion.
3. Evaluate readability, navigation, and comfort across all four target age/experience groups.

---

## 3. Target Participant Groups & Group-Specific Protocols

| Group | Profile | Target Count | Adaptive Setting | Consent & Safeguarding |
|---|---|---|---|---|
| **A** | Class 5–7 students (ages ~10–13) | 3–5 | Offer `Pace: Young` | **Written parent/guardian consent required**; guardian or teacher may remain in room. |
| **B** | Class 8–12 students (ages ~14–18) | 3–5 | `Pace: General` | **Parent/guardian consent required for minors (<18)** + student assent. |
| **C** | Adults without programming experience | 3–5 | `Pace: General` | Written self-consent. |
| **D** | Senior learners aged 60+ | 3–5 | Offer `Pace: Adult/Senior` (`16pt+` font, `High Contrast` if desired) | Written self-consent; allow slower pacing and breaks. |

### Consent & Privacy Rules
- **No Unnecessary PII:** Never record full names, phone numbers, email addresses, home addresses, or school/employer names. Assign anonymized IDs (`A-01`, `B-01`, `C-01`, `D-01`).
- **Voluntary Withdrawal:** Remind every participant: *"Hum software test kar rahe hain, aapki pariksha nahi ho rahi hai. Aap jab chahein ruk sakte hain."*

---

## 4. Testing Methodology ("Observe Rather Than Teach")
1. Reset `%APPDATA%\NaagStudio\prefs.ini` and `learning_progress.ini` before each participant.
2. Hand the participant the **10 Neutral Tasks** below without showing example syntax or telling them which button to click.
3. **Wait before helping:** Let the participant explore Beginner Home, `Seekhna Shuru Karo`, or toolbar buttons. Only provide a **neutral hint** (recorded in the hint count) if stuck for >90 seconds or visibly frustrated.
4. Record **exact points of confusion** (e.g. *"Looked for Save under Run menu"*, *"Forgot closing quote"*).

### The 10 Participant Tasks (Neutral Prompts)
1. **Open Naag Studio:** Start Naag Studio on the computer.
2. **Create a new program:** Start a new program file of your own and name it.
3. **Display your name:** Make the computer show your first name (or nickname) on the screen.
4. **Store a number:** Save a number (such as your lucky number or age) using a name.
5. **Perform a calculation:** Ask the computer to add two numbers and show the result.
6. **Ask for input:** Make the program ask the user a question and show their reply.
7. **Use an `agar` condition:** Make the program check a number and print a message only if a condition is true.
8. **Run the program:** Run your program and read the output at the bottom.
9. **Correct a simple error:** *(Facilitator introduces one typo in a copy, e.g., missing `"` or `khatam` or misspelled variable)* — Run/check it, read the message, and fix it.
10. **Save and reopen:** Save your program, close the tab/window, and open it again.

---

## 5. Task Completion & Metrics Recording Template (`USER STUDY PENDING`)

| Participant ID | Group | Completed Independently (/10) | Completed with Hints (/10) | Not Completed (/10) | Time to First Working Program | Total Errors | Total Hints | Confidence (1–5) | Difficulty (1–5) |
|---|---|---|---|---|---|---|---|---|---|
| *Pending* | A / B / C / D | — | — | — | — | — | — | — | — |

### Observed Problems & Participant Feedback
- *No participant sessions have been conducted yet (`USER STUDY PENDING`).*

---

## 6. Accessibility & Environment Verification Results (Pre-Study Technical Check)

| Check | Status | Method & Observed Result |
|---|---|---|
| **Largest Font (`24pt`) in Learning Studio** | **VERIFIED** | Live UIA rect check (`ls_a11y_verify.ps1`): `NaagLearningStudioClass` (`1350x900`) scales `navList`, `contentEdit`, `codeEdit`, `outEdit`, and bottom buttons (`H=63px`) without overlap or clipping. Replaced UTF-8 em-dash (`—`) in `lessons.txt` with ASCII `-` so ANSI Win32 `EDIT` renders cleanly. |
| **High-Contrast Mode** | **VERIFIED** | Verified `high_contrast=1` black/white/yellow focus theme in main IDE and `NaagLearningStudioClass`. |
| **Reduced-Motion Mode** | **VERIFIED** | Verified `reduced_motion=1` persistence and static scroll jump behavior. |
| **Keyboard Navigation** | **VERIFIED WITH LIMITATIONS** | `WS_TABSTOP`, `IsDialogMessageA`, `Ctrl+Tab` editor escape, `DrawFocusRect`, and `Esc` close verified at code & Win32 message level; physical `SendKeys` blocked (`Access is denied`) in this non-interactive session. |
| **Windows Narrator (Live Speech)** | **NOT TESTED** | `IAccPropServices` (`setAccessibleName`) names verified in UIA tree; live Windows Narrator audio/speech output was not tested in this automated session. |

---

## 7. Recommended Product Changes & Limitations
- **Current Technical Limitation:** Live Windows Narrator speech traversal and physical user keystroke testing remain to be checked interactively on a desktop session.
- **Usability Evidence Limitation:** No claims of universal suitability across Class 5–7, Class 8–12, adult novices, or 60+ seniors can be made until Testing Round 1 is completed and recorded in this document.
