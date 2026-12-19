# Testing KSnake

The test tooling lives in `tests/` and is deliberately **not** part of the CMake build or
the release artifacts. All generated output goes to `tests/build/`, which is git-ignored.
The repository policy for running and reporting checks is defined in
[root `AGENTS.md`](../AGENTS.md) (Section 8); this document is the concrete procedure.

## Prerequisites

- Build toolchain and SDL2/SDL2_ttf development packages (see the README requirements).
- `pkg-config` — used by the test build commands.
- Python 3 with [Pillow](https://python-pillow.org/) for `tests/check_shot.py`
  (it exits with `check_shot: нужен Pillow` when missing).
- [Tesseract](https://github.com/tesseract-ocr/tesseract) — optional; enables the OCR
  line in `check_shot.py`. Without it that line reads `(tesseract не установлен)`.
- `curl` — used by the update subsystem and the headless harness.

## 1. Warning-focused build

A clean out-of-tree build with warnings enabled. `CMakeLists.txt` already adds
`-Wall -Wextra`, and the explicit flag makes the check independent of that.

```bash
rm -rf /tmp/ksb
cmake -S . -B /tmp/ksb -DCMAKE_CXX_FLAGS="-Wall -Wextra"
cmake --build /tmp/ksb
```

Expected: configuration and build exit `0` with zero warnings. (Verified: 0 warnings.)

## 2. Headless smoke test

```bash
SDL_VIDEODRIVER=dummy timeout 5 /tmp/ksb/snake --debug /tmp/snake.log >/dev/null
grep '^END ' /tmp/snake.log
```

Expected output includes `END score=0 screen=0` and the optional audio line
`AUDIO device freq=44100 channels=1 sounds=2/2` (or `AUDIO unavailable: ...` on a
machine without an audio device — the game still starts and exits cleanly). `timeout`
stops the window-less main loop, so the command returns `124`; SDL's default signal
handling makes the game exit cleanly and write the `END` line. The log also contains
`WIN minimum=400x360`, `VERSION ... from cwd`, `RENDERER driver=software vsync=0`,
`TIMING vsync=0 refresh=60` and `FONT path=...` lines. `TIMING` reports whether real
VSync is active and the monitor refresh rate used as the fallback frame limiter when
VSync is unavailable.

This test only proves that startup and teardown neither hang nor crash. It does **not**
validate layout or visuals — use the visual matrix for that.

## 3. Unit tests

There are eight standalone test binaries. Each prints `unit_<name>: pass=N fail=N` and
returns non-zero when anything fails.

```bash
mkdir -p tests/build

# Game logic (game.cpp has no SDL dependency)
g++ -std=c++17 -O1 -Wall -Wextra -I src -I third_party \
    tests/unit_game.cpp src/game.cpp -o tests/build/unit_game

# Audio mixer (uses SDL_AUDIODRIVER=dummy and assets/sounds from the repo root)
g++ -std=c++17 -O1 -Wall -Wextra -I src -I third_party \
    tests/unit_audio.cpp src/audio.cpp \
    -o tests/build/unit_audio $(pkg-config --cflags --libs sdl2) -pthread

# Built-in skins: palette lookup, validation and snake gradient
g++ -std=c++17 -O1 -Wall -Wextra -I src -I third_party \
    tests/unit_skin.cpp src/skin.cpp \
    -o tests/build/unit_skin

# Settings persistence and validation (settings.json)
g++ -std=c++17 -O1 -Wall -Wextra -I src -I third_party \
    tests/unit_settings.cpp src/settings.cpp src/skin.cpp src/util.cpp \
    -o tests/build/unit_settings

# Export/import and Data tab JSON view
g++ -std=c++17 -O1 -Wall -Wextra -I src -I third_party \
    tests/unit_data_io.cpp src/data_io.cpp src/settings.cpp src/skin.cpp src/util.cpp \
    -o tests/build/unit_data_io

# util + version + storage (needs SDL for SDL_GetPrefPath/SDL_GetBasePath)
g++ -std=c++17 -O1 -Wall -Wextra -I src -I third_party \
    tests/unit_util.cpp src/util.cpp src/version.cpp src/storage.cpp \
    -o tests/build/unit_util $(pkg-config --cflags --libs sdl2) -lSDL2_ttf -pthread

# Update logic (uses a stub curl on PATH, see below)
g++ -std=c++17 -O1 -Wall -Wextra -I src -I third_party \
    tests/unit_update.cpp src/update.cpp src/util.cpp src/version.cpp \
    -o tests/build/unit_update $(pkg-config --cflags --libs sdl2) -lSDL2_ttf -pthread

# Save-file dialog statuses (uses stub zenity/kdialog scripts on PATH)
g++ -std=c++17 -O1 -Wall -Wextra -I src \
    tests/unit_filedialog.cpp src/filedialog.cpp src/util.cpp \
    -o tests/build/unit_filedialog

SDL_VIDEODRIVER=dummy tests/build/unit_game
SDL_AUDIODRIVER=dummy tests/build/unit_audio
tests/build/unit_skin
tests/build/unit_settings
tests/build/unit_data_io
SDL_VIDEODRIVER=dummy tests/build/unit_util
SDL_VIDEODRIVER=dummy tests/build/unit_update
tests/build/unit_filedialog
```

Observed results with the current sources: `unit_game` 103/0, `unit_audio` 15/0,
`unit_skin` 35/0, `unit_settings` 53/0, `unit_data_io` 29/0, `unit_util` 165/0,
`unit_update` 84/0, `unit_filedialog` 12/0.

- `unit_game` exercises movement, queued turns, wall/self collisions, growth, food
  spawning, the constant move speed, determinism, the win-by-filling-the-field path and the
  previous-position snapshot used for smooth rendering.
- `unit_audio` opens the dummy SDL audio device, verifies both WAV effects from
  `assets/sounds/` load with positive durations, mixes every sound and a voice-pool
  overflow burst, checks shutdown/reinit, validates volume/mute/pitch setters and
  clamping, and verifies graceful failure when sound files are absent (run it from the
  repository root).
- `unit_skin` covers the six built-in skin IDs and names, lookup/fallback to Classic,
  normalization of unknown IDs, the unchanged Classic colors, and the snake gradient
  endpoints/midpoint/clamping.
- `unit_settings` covers defaults (volume 75%, mute off, pitch variation on at 6%,
  plain JSON save format, legacy/encrypted migration compatibility,
  fullscreen-on-start off, FPS counter off, hide cursor in game on, Classic skin,
  VSync on, FPS unlock off, FPS limit 300), clamping
  (including FPS limit min/max and VSync-forces-unlock rule), unknown-skin fallback,
  save/load round-trip, partial/invalid fields, corrupt or non-object JSON, and save
  failure to a missing directory.
- `unit_data_io` covers JSON export, settings/score/skin import round-trip, invalid and
  missing exports, legacy-path fallback, exports without a valid skin defaulting to
  Classic, and the Data tab data view (stored files,
  pretty-printing, missing directory and export file presence).
- `unit_update` substitutes a script named `curl` early on `PATH`, so `http_get` reads
  local files instead of touching the network; it covers cache restore, the 5-minute
  freshness window, the 8-hour background cycle, poll transitions, `mark_checked` and
  the glow animation.
- `unit_util` covers `parse_version`, `format_version`, `compare_versions`, `fnv1a`,
  `trim_str`, version-file loading, the signed `scores.json` format, score-load
  statuses (`Ok`/`Missing`/`IoError`/`Corrupt`), merge-max saving (lower scores do not
  lower the record), concurrent multi-process saves, and sub-process checks for the
  preference directory. Version checks include four-part
  numbers (`1.1.2.1`): parsing keeps the fourth part, formatting round-trips it, and
  comparison orders `1.1.2 < 1.1.2.1 < 1.1.3`.
- `unit_filedialog` stubs `zenity`/`kdialog` on `PATH` and covers chosen path parsing
  (spaces, UTF-8, trailing newline), cancel/empty output, error exit codes, kdialog
  fallback, missing binaries and headless/no-display fallback to the in-game path field.

> The `tests/unit_*.cpp` headers point here for their build and run commands; there is
> no separate build script for them.

## 4. Headless robustness harness

`tests/run_headless.sh` runs the game with `SDL_VIDEODRIVER=dummy` and checks resource
usage, signal handling and degraded filesystem conditions.

```bash
./tests/run_headless.sh                # uses ./build/snake by default
./tests/run_headless.sh /tmp/ksb/snake # or pass an explicit binary
HEADLESS_ONLY="1 3" ./tests/run_headless.sh   # run only sections 1 and 3
```

It writes logs to `tests/build/headless/` and ends with `=== итог: pass=N fail=M ===`.
Sections:

1. 20 consecutive startups — exit codes and time-to-exit (must not exceed 3 s).
2. 300 s long run — RSS and open file-descriptor counts must stay flat.
3. `SIGTERM`/`SIGINT` during a background update check, plus a slow `curl` stub that
   proves the game does not leave an orphaned `curl` behind.
4. Starting from another working directory (font lookup).
5. Starting through a symlink (`SDL_GetBasePath`).
6. No usable font (`FONT_CANDIDATES` all invalid) — must fail with a clear message.
7. Corrupted `assets/font.ttf` — must be rejected in favour of a system font.
8. Empty `HOME`.
9. Read-only `HOME`.
10. Log inspection: step counter and thread/`curl`-related lines from the long run.

> The harness uses the real preference directory `$HOME/.local/share/KSnake/KSnake`
> and deletes `update_check.json` there; section 9 copies `scores.json`. Do not point it
> at data you cannot reproduce. `settings.json` there is only read; if absent the game
> uses defaults.

## 5. Visual matrix

`tests/run_visual_matrix.sh` renders every screen at several window sizes using the
instrumented build and checks each frame with `check_shot.py`.

```bash
./tests/run_visual_matrix.sh                          # default sizes (slow)
./tests/run_visual_matrix.sh "400x360 960x540"        # custom sizes
```

Default sizes: `400x360 640x480 960x540 1280x720 1920x1080 3840x2160`. The full
default run is slow on the software renderer (six sizes × thirteen screens, and
3840x2160 alone takes minutes), so routine checks should pass the representative
subset `"400x360 960x540 1920x1080"` and reserve the full matrix for explicit
requests.
Screens: `menu game pause gameover won credits settings skins update update_ok
update_ahead update_check update_fail`.

For each combination it requires `edge=0` (no light pixels on the frame boundary) and
that the captured BMP dimensions equal the requested size. It writes BMPs and logs to
`tests/build/visual/` and ends with `=== визуальная матрица: pass=N fail=M ===`.

`check_shot.py` can also be run directly on a single frame:

```bash
python3 tests/check_shot.py tests/build/visual/960x540_menu.bmp.240.bmp
```

It prints the frame size and `edge` count, the bounding box of the `(26,26,26)` panels,
the amber-pixel count for the `Check for updates` button and, when Tesseract is present,
the recognized text. Its exit code is always `0`; it is meant to be read, not used as a
CI gate.

## 6. Visual harness internals

`tests/make_test_source.py` copies `src/*.cpp` and `src/*.h` into `tests/build/`, patches
the copies with test hooks and (with `--build`) compiles `tests/build/snake_test`. It
fails loudly if an anchor line in `src/` changed, so a source refactor that breaks the
harness must be fixed by updating the anchors, not by skipping the check.

Environment variables:

| Variable | Meaning |
|---|---|
| `KS_SCREEN` | force a screen (see list below) |
| `KS_VER` | override `app_version` (drives Available / UpToDate / Ahead) |
| `KS_W`, `KS_H` | compile-time window size (`WIN_W`/`WIN_H` in `config.h`) |
| `KS_SHOT` | BMP filename prefix |
| `KS_SHOTS` | comma-separated frame numbers to capture |
| `KS_SOFT` | `1` renders offscreen at exactly `WIN_W x WIN_H` via `SDL_CreateSoftwareRenderer` |

`KS_SCREEN` values: `menu`, `game`, `pause`, `gameover`, `won`, `credits`, `settings`,
`skins`, `update`, `update_ok`, `update_ahead`, `update_check`, `update_fail`.

`KS_SOFT=1` must be set for deterministic dimension checks: on a real window the
compositor (e.g. Hyprland through XWayland) may resize the window to 960x540, so the
captured frame would not match the requested size. To keep this deterministic the harness
sets `SDL_VIDEODRIVER=dummy` itself when `KS_SOFT` is set and the driver is not already
chosen: the offscreen path needs no real window and must not depend on the compositor.
(The game otherwise prefers X11/XWayland on Wayland sessions to screen-anchor the
background; see the README feature notes.) Compile-time dimensions of interest are
400x360, 960x540 and 1920x1080. The matrix uses frame 240 (frame 0 can be torn).

## 7. Save-atomicity fuzzer

`tests/fuzz_save.sh` builds `tests/fuzz_save.cpp` with `src/storage.cpp` and repeatedly
kills the writer with `SIGKILL` at a random moment; the score file must stay readable.

```bash
./tests/fuzz_save.sh           # 400 iterations (default)
./tests/fuzz_save.sh 1000      # custom count
```

Expected: `fuzz_save: ok=<iterations> bad=0`. Temporary files live in `/tmp` and are
removed afterwards.

`tests/slow_save.c` is an optional `LD_PRELOAD` helper that widens the vulnerable window
by sleeping inside `open(..., O_TRUNC)`:

```bash
g++ -shared -fPIC -O1 -Wall -Wextra -o /tmp/slowsave.so tests/slow_save.c -ldl
LD_PRELOAD=/tmp/slowsave.so ./build/snake --debug /tmp/slow.log
```

## 8. Minimum window size

```bash
g++ -std=c++17 -I src tests/min_window.cpp -o /tmp/ks_minwin $(pkg-config --cflags --libs sdl2)
/tmp/ks_minwin
```

Exit codes: `0` — the driver enforced the 400x360 minimum; `77` — the driver (for
example the dummy driver) ignores the minimum, in which case the layout still clamps
internally; `1` — SDL rejected the minimum. Verified: `OK: window refused to go below
the minimum`.

## 9. Windows checks under Wine

`tests/run_windows_tests.sh` builds and runs `tests/unit_win.exe`, which covers the
Windows-only branches that do not even compile on Linux: UTF-8 file paths
(`utf8_to_wide` + `_wfopen`), atomic best-score replacement (a read-only target must
keep the old value, a tampered signature must be rejected), argument passing through
`CreateProcessW` (`quote_win_arg`) and child exit codes.

```bash
./tests/run_windows_tests.sh
```

Prerequisites: `x86_64-w64-mingw32-gcc/g++`, `wine`, and a MinGW SDL2 tree
(`include/SDL2/SDL.h`, `lib/libSDL2.dll.a`, `bin/SDL2.dll`). `build_release.sh` caches
that tree under `.release-cache/sdl/`; another location can be passed with
`KS_SDL_MINGW_DIR=<...>/x86_64-w64-mingw32`.

The test never calls `SDL_Init` (SDL is needed only for `SDL_GetPrefPath` inside
storage), so it opens no window and requires no display or X server. It works inside
`C:\ksnake-win-test` in the Wine prefix and removes that directory afterwards.

Exit codes: `0` — all checks passed, `1` — a check failed, `2` — tooling missing
(MinGW, Wine or the SDL2 tree). Observed result: `unit_win: pass=21 fail=0`.

### Window move/resize redraw (`src/winlive.cpp`)

Windows runs title-bar drags and frame resizes inside `DefWindowProc`'s modal loop
(`WM_ENTERSIZEMOVE`/`WM_EXITSIZEMOVE`), so the game's main loop is suspended and the frame
has to be redrawn from the window procedure; on Linux and macOS no such loop exists and the
module compiles to a no-op.

Wine on a headless X server is not a valid harness for this path: with no window manager
the X window is the client area only, so there is no caption to drag and Wine never enters
its own modal loop. The emulation used while developing the fix — posting
`WM_ENTERSIZEMOVE` to the window, pumping Win32 messages from a test hook and moving the
window with `SetWindowPos` while the main loop is stopped — required temporary patches that
are not part of the repository. Regression coverage for rendering is therefore the visual
matrix (Section 5, identical frames before and after the rendering refactor) plus a manual
drag on real Windows.

## Output and cleanup

Everything generated by these procedures lives under `tests/build/` (git-ignored) or in
`/tmp`; never commit it. Removing the build directory (for example `rm -rf build`) does not
touch the test output.
