# N.A.A.G. Native Application Architecture (`Doc/NATIVE_APPS.md`)

## 1. Current Platform Status
- **Windows (Win32 GDI `game` module):** Implemented (`game_window`, `player_banao`, `gravity_lagao`, `platform_banao`, `coin_banao`, `enemy_banao`, `camera_follow`, `game_chalao`).
- **Linux (X11/Wayland) & macOS (Cocoa):** **NOT IMPLEMENTED.** Portable `nvm` builds cleanly on Linux/macOS without Win32 GUI headers; calling `game_chalao()` on non-Windows platforms reports a controlled runtime error rather than faking support.

## 2. Portable `app_box` Architecture Specification
To separate portable N.A.A.G. application logic from OS backends (`src/platform_win32_app.cpp`, `src/platform_x11_app.cpp`, `src/platform_cocoa_app.mm`), future backend implementations will implement a thin C++17 `NativeAppBackend` interface:
- `app_window(title, width, height)` — create native OS window
- `app_on_draw(fn_name)` / `app_draw_rect(x, y, w, h, color)` / `app_draw_text(x, y, text, color)`
- `app_on_key(fn_name)` / `app_on_mouse(fn_name)` / `app_on_timer(ms, fn_name)`
- `app_run()` / `app_close()` — event loop and clean resource teardown

## 3. Existing Win32 Demo Projects
- `examples/05_car_game.ng` — 2D Win32 GDI driving game
- `examples/06_mario_game.ng` — 2D Win32 GDI platformer with gravity, coins, and enemies
- `tests/native_apps/test_native_app_state.ng` — non-blocking window/entity state initialization test
