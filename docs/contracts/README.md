# Contracts

Specs for formats and protocols that more than one FluxDM product uses. See [../README.md](../README.md)
for the rules.

Each spec is written when a second product first needs it. These are expected. Today each one is
implemented only in `desktop/`:

| Contract | Implemented in desktop | Needed by |
|---|---|---|
| Download list export/import, format version 2 | `desktop/src/core/DownloadList.*` | android (import/export) |
| Remote control API (web page, access code, tokens) | `desktop/src/core/RemoteServer.*`, `desktop/src/remote/index.html` | android (as a remote), website? |
| Update manifest `latest.json` + Ed25519 signature | `desktop/src/core/ReleaseSignature.*`, `desktop/scripts/package.ps1` | website (hosts it) |
| Browser extension ↔ native host messages | `desktop/browser/`, `desktop/src/core/BrowserHost.*` | desktop only for now |

Name specs by contract and version, e.g. `download-list-v2.md`.
