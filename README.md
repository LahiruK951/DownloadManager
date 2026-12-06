# FluxDM

FluxDM is a fast multi-connection download manager. This repository holds every FluxDM product. Each one
is a separate project with its own stack, build and releases. They share no code.

| Folder | What | Status |
|---|---|---|
| [desktop/](desktop/README.md) | Windows app: C++ / Qt 6 (QML), HTTP/FTP, BitTorrent, HLS/DASH, video sites, browser extension, installer | Working, v0.1.0 |
| [android/](android/CLAUDE.md) | Android app | Planned (stack not chosen yet) |
| [website/](website/CLAUDE.md) | FluxDM website | Planned (stack not chosen yet) |
| [docs/](docs/README.md) | What the products agree on: shared formats and protocols (`docs/contracts/`), the feature matrix, brand assets. Specs only, never code | Started |

Building, testing and releasing are described in each product's own folder.

Releases are tagged per product: `desktop-v0.1.0`, `android-v0.1.0`, and so on.
