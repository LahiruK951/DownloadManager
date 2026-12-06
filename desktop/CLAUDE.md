# FluxDM desktop (Windows, C++ / Qt 6)

The repository-wide rules are in `../CLAUDE.md` (no code shared with `android/` or `website/`, contracts
first, git workflow). Everything below is relative to this `desktop/` folder.

## Stack and layout

C++20, Qt 6.8.3 (Quick/QML), MSVC 2022 + Ninja, vcpkg (libcurl, libtorrent 2.1), SQLite through Qt SQL, CMake presets.
Layout and features: `README.md`. App data: `%LOCALAPPDATA%\FluxDM\FluxDM\` (override with `FLUXDM_DATA_DIR`).

Toolchain (installed by `scripts/setup-toolchain.ps1`): VS 2022 Build Tools, Qt at
`C:\Qt\6.8.3\msvc2022_64` (env `FLUXDM_QT_DIR`), vcpkg at `C:\vcpkg` (env `VCPKG_ROOT`), Python 3.12 at
`%LOCALAPPDATA%\Programs\Python\Python312` (the `python` on PATH is the Store stub). Inno Setup 6 is
installed per user.

## Build and test

- Build with `scripts/build.ps1` through the Bash tool:
  `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 [-Preset msvc-sandbox] [-Test]`.
  In the PowerShell tool, CMake warnings on stderr abort the script.
- Presets: `msvc-release` → `build/release` (the user's copy), `msvc-sandbox` → `build/sandbox`
  (build here while the user has `build/release/FluxDM.exe` open, or when LNK1168 says it's locked; ask
  them to close it before rebuilding release).
- `build/release` can lag behind `build/sandbox`. Check the exe timestamp against the last commit before
  demoing.
- Gate commits on the test exit code. All tests live in `tests/test_core.cpp` (Qt Test).
- Running `test_core.exe` directly: put `C:\Qt\6.8.3\msvc2022_64\bin` on PATH first (Git Bash can't
  load it; use PowerShell). It prints nothing to the console, so use `-o out.txt,txt` (or `,junitxml`
  for per-test times).
- If `test_core.exe` crashes at startup (null call, even for `-functions`), delete `test_core.ilk` and
  relink before suspecting code.
- `AppController` is not linked into `test_core`. Manager-level HTTP tests on loopback finish before the
  first 2 s resume save, so cap them with `mgr.setSpeedLimit(d, 1024)`.
- QML components can be tested headlessly with `C:\Qt\6.8.3\msvc2022_64\bin\qmltestrunner.exe`
  (`QT_QPA_PLATFORM=offscreen`, `-o out.txt,txt`): copy the component into scratch with a stub `Theme`
  singleton and a `qmldir`.
- Translations: `scripts/build.ps1 -UpdateTranslations`. The `.qm` is compiled in, so rebuild after
  editing a `.ts`.

## Looking at the UI

- **Never drive the user's real desktop** (mouse clicks, visible windows, offscreen launches that pop error
  dialogs). Render instead: `scripts/shot.ps1 [-Views main,settings] [-Themes dark] [-Preset msvc-sandbox]`
  writes PNGs to `build/shots` from a throw-away profile with simulated `demo://` downloads. Dev hooks via
  `FLUXDM_DEV_OPEN` (e.g. `ctx[:row]`, `ctx-multi`, `rename[:row]`, `selall`, `selmenu`).
- Spanish screenshots: write `language=es` into `settings.ini` of a scratch `FLUXDM_DATA_DIR`.

## Testing downloads

- Prefer local fixtures: `scripts/range_server.py` (Range + throttling), `scripts/busy_server.py`
  (503 for extra connections), locally made `.torrent` files with pre-placed data. Live downloads only for
  files under 50 MB. Public test hosts rate-limit many-connection runs.
- Soak: `scripts/soak.py` (offscreen, scratch profile, samples memory/CPU/UI latency to CSV). Don't build
  in `build/sandbox` while a soak runs from there; build only `--target test_core`.
- Don't run downloaded third-party executables (ffmpeg, yt-dlp) yourself. Take versions from release
  metadata.

## Code gotchas

- A `QVariantList` returned from a `Q_INVOKABLE` and stored in a QML `property var` hands out a new copy
  of each element on every read, so `list[i].x = v` is lost. Copy it with
  `JSON.parse(JSON.stringify(...))` before editing in place.
- QML `url.toString()` decodes spaces. Split link text with `BatchLinks::split()`, never on whitespace.
- Rebuilding a `ListView` model from a `QStringList` on every change leaks in QML. Use a proper model
  (see `LogModel` in `src/core/Download.h`).
- Python edit scripts: write them with the Write tool (raw strings). Bash heredocs collapse `\\` and can
  turn `\b \f \n` into control characters (scan with `grep -P '[\x08\x0c]'`).

## Releasing

`scripts/package.ps1 [-Installer] [-NoTools]` → `dist/` (portable zip, setup.exe, `latest.json`). Version is
`project(FluxDM VERSION …)` in `CMakeLists.txt`; tag releases `desktop-vX.Y.Z`. Check the installer with a
silent install/uninstall into scratch (set `FLUXDM_DATA_DIR` so cleanup skips the real profile). Never commit
signing keys.
