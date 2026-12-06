# FluxDM for Android (Kotlin, XML + ViewBinding)

The repository-wide rules are in `../CLAUDE.md`. Everything below is relative to this `android/` folder.
Layout, build commands and status: `README.md`.

## The boundary

- **No code shared with `desktop/` or `website/`.** No imports, NDK builds of desktop sources, symlinks or
  relative paths into them. Reading the desktop code to learn behaviour (segmented downloads, resume,
  retries, the server busy back-off, size formatting) is fine. Write it again in Kotlin.
- Before implementing a shared format or protocol (download list import/export, the desktop remote control
  API, deep links), read its spec in `../docs/contracts/`. If the spec doesn't exist yet, write it first.
- Colours come from `../docs/brand/README.md`, copied into `res/values*/colors.xml`.
- Update `../docs/features.md` (Android column) when a feature lands.

## Stack

Same as the owner's other Android apps (BitMate, Moneyfi): Kotlin 2.1.20, AGP 8.11.1, Gradle 8.13,
single `app` module, XML layouts + ViewBinding, MVVM (ViewModel + StateFlow), Material 3 DayNight. Room
(KSP), Navigation, DataStore and kotlinx.serialization are in `gradle/libs.versions.toml`, ready to use.
No Jetpack Compose.

## Toolchain and gates

- Dot-source `scripts/toolchain.ps1` before running `gradlew.bat` by hand (JDK 17 under
  `C:\dev-tools\jdk`, SDK at `%LOCALAPPDATA%\Android\Sdk`). From the Bash tool:
  `powershell -NoProfile -ExecutionPolicy Bypass -Command ". .\scripts\toolchain.ps1; .\gradlew.bat <tasks>; exit $LASTEXITCODE"`.
- **Gates before a commit:** `testDebugUnitTest` green and `lintDebug` at 0 errors (no baseline).
- Put subtle logic in Android-free classes under `core/` with JVM tests. See a new test fail before
  trusting it.
- Internet data is metered: dependency changes or upgrades that download more than a few MB need the
  owner's OK first. `--offline` works for the current catalogue.

## Devices

- **Automated checks run on an emulator, headless** (`emulator -avd <name> -no-window -no-audio
  -no-snapshot-save -port 5584`), never in a visible window on the owner's desktop. Existing AVDs:
  `moneyfi_api35` (used for FluxDM so far), `bitmate_api35`, `moneyfi_api28`. Install, launch with
  `am start -W`, check with `adb exec-out screencap -p`, then uninstall and `adb emu kill`.
- Address the emulator by serial (`-s emulator-5584`). Never script the owner's phones. A physical-device
  check needs the owner's OK, with the check named and the reason the emulator can't do it.
- Screenshots taken right after boot can show stale system-bar colours. Relaunch the app before judging.

## Git

Branches, commit gates and tags follow `../CLAUDE.md`. Subjects start with `Android:`. Tags `android-vX.Y.Z`.
Never commit `keystore.properties`, `*.keystore`/`*.jks` or `local.properties`.
