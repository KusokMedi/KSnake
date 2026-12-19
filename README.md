# KSnake

[![License](https://img.shields.io/github/license/KusokMedi/KSnake)](LICENSE) [![Sponsor](https://img.shields.io/badge/Sponsor-GitHub-pink)](https://github.com/sponsors/KusokMedi) [![Patreon](https://img.shields.io/badge/Patreon-kusokmedi-orange)](https://www.patreon.com/kusokmedi)

Classic Snake game for desktop written in C++17 with SDL2 and SDL2_ttf.

Download the game in [Releases](https://github.com/KusokMedi/KSnake/releases).

Read this in [Русский](README_RU.md).

## Features

- 20×15 grid with a resizable window
- The window can be resized, but not below 400×360: smaller sizes do not fit the layout
  (the minimum is applied on the first frame and works on every backend, Wayland included)
- Smooth snake movement: the rendering interpolates between grid steps, so the snake glides
  instead of jumping a whole cell every tick (the game rules stay grid-based)
- Rendering is VSync-synced to the monitor refresh rate (60, 120, 144, 165, 240 Hz and
  higher) with no artificial frame cap, so motion stays smooth on any display. The snake
  speed and collisions run on a fixed timer independent of the frame rate
- The snake body fades along its length from the bright head to the darker tail
- Keyboard and mouse controls (menu selection, clickable on-screen buttons)
- Hover and click sound effects for on-screen buttons and links (main menu,
  pause/Game Over buttons, clickable hints, Credits links, Settings controls,
  Updates release button); each overlapping repeat of the same sound starts quieter
  and every play gets a slight random pitch variation (~±6%) (CC0 assets from
  Kenney, played through SDL2 audio; without an audio device or sound files the
  game runs silently)
- Settings screen (Sound/Video/Data tabs): master volume 0–100% in 1% steps, mute,
  pitch variation on/off and range 0–15%, fullscreen-on-start, VSync, SCFL
  (Set Custom Fps Limit, 10–10000 or Inf; VSync and SCFL are mutually exclusive and one
  must stay enabled), an optional FPS counter in the top-left corner (off by default),
  and hiding the mouse cursor during active gameplay (on by default; the cursor returns
  on pause, Game Over and outside the game); Data tab shows all stored game data, exports
  data through a system save dialog so the destination can be chosen (defaulting to `KSnake-data-export.json` in
  your home directory; when no system dialog is available, an in-game path field is shown),
  imports the readable JSON export from `KSnake-data-export.json` in your home directory,
  and can delete score/settings/all data (with confirmation). Changes apply and autosave
  immediately. Change sliders/toggles by click, drag or the mouse wheel; `Esc` or the
  `Back` button returns to the menu
- Skins screen (opened from `Skins` in the main menu): six built-in presets
  (`Classic`, `Neon`, `Sunset`, `Ocean`, `Berry`, `Gold`) change the snake gradient and
  food color only; the field, eyes, layout and UI stay the same. Cards scale with
  distance from the selected one and show a live mini-field preview. Select a card with
  click, the up/down arrow buttons, keyboard arrows or mouse wheel; the scrollbar
  reflects the selection and can be clicked/dragged. Changes apply and save immediately
  in `settings.json` (and are included in data export/import); `Esc` or `Back` returns
  to the menu
- `Achievements` main-menu entry is a placeholder and currently shows `Coming soon..`
- Pause with `Esc`, resume with `Space`, exit to menu with `Esc` again
- Game Over screen with stats (New Score, Time, Best); filling the whole board ends the
  run with `You Won!`
- Best score and settings are stored in the game data folder as plain JSON/text
  files (`scores.json`, `settings.json`, `update_check.json`) with integrity checks; legacy 1.0-1.1.3
  JSON data is migrated automatically. Best score is merged as a maximum across running
  instances; an unfinished run's score also counts when exiting to the menu or closing the window
- Update check against GitHub releases: runs in the background at startup (no more than
  once every 8 hours, the result is remembered between launches) and manually from the
  main menu
- The `Check for updates` menu item turns yellow when a new release is available
- The interface scales with the window but never larger than the base layout: fullscreen
  does not blow it up, and it only shrinks (down to a floor) on very small windows
- The background is a static full-screen picture anchored to the screen centre (a cell is
  centred on the middle of the screen); the window just shows its part, so the pattern does
  not shift when the window is resized from any corner. On Wayland sessions the game uses
  X11 (XWayland) when available, because SDL cannot report the window position on native
  Wayland. Without XWayland, or when `SDL_VIDEODRIVER` is set, the default backend is used
- The application identifies as `KSnake`: the process name (shown in system monitors) and
  the X11 `WM_CLASS`/app id are `KSnake`, and the window shows the game icon. The AppImage
  ships a matching `.desktop` (`StartupWMClass=KSnake`), and the Windows `.exe` carries the
  icon plus `VERSIONINFO`, so Task Manager shows the name and description
- Fullscreen support (F11)
- Cross-platform: Linux and Windows
- Release script producing an AppImage and a single-file Windows `.exe`
- Application icon embedded in both artifacts (`assets/ksnake.svg` is the source)

## Controls

| Action | Keys |
|---|---|
| Move | Arrow keys or `W` `A` `S` `D` |
| Pause | `Esc` |
| Resume from pause | `Space` |
| Back to menu (from pause / Game Over) | `Esc` |
| Restart after Game Over | `Space` (or `R`) |
| Fullscreen | `F11` |

Pause and Game Over show clickable `Continue` / `Restart` and `Menu` buttons,
so both screens are fully usable with the mouse.
Every other on-screen hint (`Enter to exit`, `Any key to return`, ...) is clickable
as well: hover to highlight it, click to run that action.

The main menu supports both arrow keys + `Enter` and mouse. Menu items are also reachable with `1`-`7`.
`Achievements` is a placeholder and currently shows `Coming soon..`.
`Skins` opens its own screen: click a card, use the up/down arrow buttons, keyboard
arrows or the mouse wheel, or click/drag the scrollbar; the chosen preset applies and
is saved to `settings.json` immediately, and `Esc` or the `Back` button returns to the
menu.
`Settings` opens its own screen: click a slider or drag it, use the mouse wheel over a row,
or click a toggle to switch it. Every change previews the click sound immediately and is
saved to `settings.json`; `Esc` or the `Back` button returns to the menu.

## Requirements

- CMake 3.10 or newer
- A C++17 compiler (GCC/Clang on Linux, MinGW-w64 or MSVC on Windows)
- SDL2 and SDL2_ttf development libraries
  - Linux: `pkg-config` plus the `sdl2` and `sdl2_ttf` packages
  - Windows: SDL2/SDL2_ttf headers and libraries discoverable by CMake
- Windows release build (cross-compiled from Linux) additionally needs
  `x86_64-w64-mingw32-g++`, `x86_64-w64-mingw32-windres`, `curl` and `unzip`; the
  SDL2/SDL2_ttf MinGW development packages are downloaded into `.release-cache/`
  automatically

## Installing dependencies (Arch Linux)

On Arch Linux and derivatives, `install.sh` installs everything needed for building
and developing KSnake:

```bash
./install.sh            # full set (default): build + release + tests + icons
./install.sh --minimal  # only the game build dependencies
./install.sh --build    # install, then build the project
./install.sh --dry-run  # show the package list without installing
```

Use `./install.sh --help` for all options. The script uses `yay`/`paru` when
available and falls back to `pacman`.

## Building and running

```bash
./build.sh          # configure and build into build/ (default Release)
./start.sh          # build if needed, then run build/snake with --debug to stdout
./freshstart.sh     # build.sh, then start.sh
```

`build.sh` accepts a `BUILD_DIR` environment variable; the other scripts use it too.

## Creating release artifacts

```bash
./build_release.sh [VERSION]
```

The version argument defaults to the contents of [`VERSION`](VERSION). The `VERSION` file
packaged inside both artifacts is generated from the selected version, so it always matches
the artifact name even when the argument differs from the repository file (the repository
file itself is not changed). Local artifacts are written to `final_build/<VERSION>/`:

- `KSnake-<VERSION>-x86_64.AppImage`
- `KSnake-<VERSION>-windows-x86_64.exe` — self-contained: the game, both SDL2 DLLs,
  the font, sound effects and `VERSION` are embedded as Windows resources

This only builds the files locally. Publishing a release (Git tags, uploads) is a
separate, manual step and is not done by the script.

## Regenerating the icon

```bash
./assets/make_icons.sh
```

Regenerates the PNG set (16, 24, 32, 48, 64, 128, 256, 512) and `assets/ksnake.ico`
from `assets/ksnake.svg`. Requires `rsvg-convert` (librsvg) and ImageMagick (`magick`
or `convert`). The committed files in `assets/` are used as-is by the release build;
regenerate them only after editing the SVG.

## Structure

```
KSnake/
├── src/                 # game sources, one subsystem per file
│   ├── main.cpp         # composition root: SDL init, input, main loop
│   ├── config.h         # field/window constants, minimum size, font paths
│   ├── game.h/.cpp      # snake logic: field, turns, step, collisions (no SDL)
│   ├── audio.h/.cpp     # SDL2 audio mixer and WAV sound effects
│   ├── ui.h/.cpp        # fonts, UI scale, layout, drawing primitives, text cache
│   ├── screens.h/.cpp   # screens: menu, game field, pause, game over, credits, settings, skins, updates
│   ├── skin.h/.cpp      # built-in skin palettes, IDs and snake gradient
│   ├── settings.h/.cpp  # settings.json load/save and validation
│   ├── data_io.h/.cpp   # JSON export/import and Data tab data view
│   ├── update.h/.cpp    # update check: cache, background thread, GitHub API
│   ├── storage.h/.cpp   # pref dir, scores.json
│   ├── version.h/.cpp   # VERSION file loading
│   └── util.h/.cpp      # strings, version parsing/comparison, process helpers
├── VERSION              # current version, single source of truth
├── LICENSE              # GNU General Public License v3.0
├── assets/
│   ├── font.ttf         # font
│   ├── ksnake.svg       # icon source
│   ├── ksnake-*.png     # rendered icon sizes 16-512
│   ├── ksnake-icon.bmp  # window icon for Linux
│   ├── sounds/          # CC0 WAV sound effects and license note
│   ├── ksnake.ico       # Windows icon
│   └── make_icons.sh    # regenerate PNG/ICO from ksnake.svg
├── third_party/
│   ├── nlohmann/json.hpp        # vendored JSON header
│   └── win_singlefile/singlefile.cpp  # Windows single-file exe launcher
├── tests/               # unit tests, headless runs, fuzzers, visual harness
├── docs/TESTING.md      # how to run the test harness
├── build.sh             # dev build
├── build_release.sh     # release build (AppImage + Windows exe)
├── start.sh             # run
├── freshstart.sh        # build.sh, then start.sh
└── CMakeLists.txt       # build configuration
```

## Version

The current version lives in the [`VERSION`](VERSION) file at the repository root.
The game reads it at startup from the folder next to the binary; `build_release.sh` uses it
as the default release tag, so bumping that one file is enough to prepare a new release.
A version is a dotted number of up to four parts (`1.1.2`, `1.1.2.1`); the fourth part is a
build/hotfix number. The game shows all parts on the Updates screen and uses them when
comparing its version with the latest release tag.

## Development and testing

[`docs/TESTING.md`](docs/TESTING.md) documents the test harness: unit tests, the
headless robustness runs, the visual matrix and the save-atomicity fuzzer. Agent conduct
and repository policy are defined in [AGENTS.md](AGENTS.md).

## License

KSnake is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3
of the License, or (at your option) any later version.

The game is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU General Public License for more details.

The full license text is in [LICENSE](LICENSE) — GNU GPL v3.0.
Copyright (C) 2026 KusokMedi.

Binary releases (AppImage, Windows `.exe`) are built from this repository, which is the
Corresponding Source under the GPL: the same terms apply to the binaries, and the source
needed to build and modify them is available here.

Bundled third-party components keep their own licenses: SDL2 and SDL2_ttf (zlib license),
nlohmann/json (`third_party/nlohmann/json.hpp`, MIT), sound effects from Kenney
(`assets/sounds/`, CC0 1.0, see `assets/sounds/LICENSE.txt`) and the JetBrains Mono font
(`assets/font.ttf`, SIL Open Font License 1.1).

## Support

If you find this project useful, consider supporting:

- GitHub Sponsors: https://github.com/sponsors/KusokMedi
- Patreon: https://www.patreon.com/kusokmedi
