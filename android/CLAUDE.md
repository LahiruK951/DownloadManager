# FluxDM for Android (planned)

Status: **not started. The stack isn't chosen yet** (e.g. Kotlin + Jetpack Compose). Agree on the stack and
scope with the user first, then replace this file with the real rules, commands and layout.

The repository-wide rules are in `../CLAUDE.md`. For this folder that means:

- **No code shared with `desktop/` or `website/`.** No imports, NDK builds of desktop sources, symlinks or
  relative paths into them. Reading the desktop code to learn behaviour (segmented downloads, resume,
  retries, the server busy back-off) is fine. Write it again in this app's own language.
- Before implementing a shared format or protocol (download list import/export, the desktop remote control
  API, deep links), read its spec in `../docs/contracts/`. If the spec doesn't exist yet, write it first.
- Track features in `../docs/features.md` (Android column).
- Own `.gitignore` (`build/`, `.gradle/`, `local.properties`, `*.keystore`/`*.jks`), own version,
  tags `android-vX.Y.Z`. Never commit a signing keystore or its passwords.
