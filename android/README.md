# FluxDM for Android

The Android app of FluxDM (see the [root README](../README.md)). Kotlin, a single `app` module, XML layouts
+ ViewBinding, MVVM.

- **Package:** `com.klahiru.fluxdm` · **Version:** 0.1.0 (`versionCode 1`)
- **Platform:** `minSdk 28` (Android 9) / `targetSdk 36` / `compileSdk 36`
- **Theme:** light and dark follow the system; colours from [docs/brand](../docs/brand/README.md)
- **Status:** skeleton. One screen (empty downloads list + Add button), no download engine yet.

## Build

From this `android/` folder, in PowerShell:

```powershell
. .\scripts\toolchain.ps1                                 # finds JDK 17 + Android SDK, sets JAVA_HOME/ANDROID_HOME
.\gradlew.bat assembleDebug                               # -> app\build\outputs\apk\debug\app-debug.apk
.\gradlew.bat testDebugUnitTest lintDebug                 # the commit gates
.\gradlew.bat assembleRelease                             # signed only if keystore.properties exists
```

Release signing reads an untracked `keystore.properties` next to `settings.gradle.kts`:

```properties
storeFile=fluxdm-release.keystore
storePassword=...
keyAlias=...
keyPassword=...
```

Without it the release APK is unsigned. Neither the keystore nor this file is ever committed.

## Layout

| Path | What |
|---|---|
| `app/src/main/java/com/klahiru/fluxdm/MainActivity.kt` | The single activity: toolbar, downloads screen, edge-to-edge insets |
| `.../ui/downloads/` | `DownloadsViewModel` + UI state (StateFlow) |
| `.../core/` | Android-free logic with JVM unit tests (`ByteFormat`: sizes like the desktop app shows them) |
| `app/src/main/res/` | Layouts, palette (`values/` + `values-night/colors.xml`), adaptive launcher icon |
| `app/src/test/` | JUnit 4 tests |
| `gradle/libs.versions.toml` | Dependency versions (the catalogue already has Room, Navigation, DataStore, serialization) |
