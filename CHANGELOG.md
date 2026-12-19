# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

### Changed

### Fixed

- Settings/Data confirmations (delete scores, reset settings, delete all data, import) now use popup confirmation screens; dangerous confirmations no longer trigger on Enter, and popup state is reset when leaving screens.
- Export path-input popup keeps the entered path and shows an inline error when export fails instead of closing the popup.

### Removed

## [1.2] - 2026-12-19

### Added

- Skins screen with six built-in presets (Classic, Neon, Sunset, Ocean, Berry,
  Gold) that customize only the snake gradient and food color, showing live
  mini-field previews in distance-scaled cards with arrow buttons,
  mouse wheel and keyboard navigation; selection autosaves to `settings.json` and
  is included in data export/import. Added an `Achievements` placeholder menu item
  (`Coming soon..`).
- Hover and click sound effects for on-screen buttons and links (main menu,
  pause/Game Over buttons, clickable hints, Credits links, Updates release button),
  mixed through SDL2 audio (no new libraries); overlapping repeats of the same
  sound start quieter, each play uses a slight random pitch variation (~±6%),
  and missing audio devices or files leave the game silent without failing.
- Settings screen (Sound/Video/Data tabs): master volume 0–100% in 1% steps, mute,
  pitch variation toggle and range 0–15%, click sounds toggle, fullscreen-on-start, VSync, and SCFL
  (Set Custom Fps Limit, 10–10000 or Inf; VSync and SCFL are mutually exclusive and one
  must stay enabled); Data tab can show all stored game data in a separate view,
  export/import data with file picker dialogs and confirmation popups,
  and delete score/settings/all data with confirmation (deleting settings/all resets
  settings and returns to menu). Changes apply immediately, preview the click sound
  (replacing the previous preview, 25 ms cooldown), and autosave automatically.
- Game data files in the data folder are stored in encoded app-managed files (`settings.json`, `scores.json`, `update_check.json`) with migration
  from legacy 1.0-1.1.3 files and previous encrypted dev builds.
- CC0 sound assets from Kenney packs in `assets/sounds/` with source mapping and
  license note, packaged into the AppImage and embedded into the single-file
  Windows executable.

### Changed

### Fixed

- Best score is merged as a maximum under a cross-process lock, so a second game
  instance or a transient read error can no longer lower the saved record.
- Failed score writes are reported in the log, retried, and retried again after a
  weaker run; exiting to the menu from pause or closing the window now saves the
  current run's score.
- A corrupt `scores.json` is distinguished from missing/unreadable files and is
  replaced with a valid record on the next save.
- `build_release.sh` now generates the packaged `VERSION` from the selected release
  version instead of copying the repository file, so the in-game version matches the
  artifact name when a version argument is passed; `windres` also runs from the Windows
  staging folder so the embedded `VERSION` and sound files come from the package.

### Removed
