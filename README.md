# FluxDM

FluxDM is a fast multi-connection download manager. This repository holds every FluxDM product. Each one
is a separate project with its own stack, build and releases. They share no code.

| Folder | What | Status |
|---|---|---|
| [desktop/](desktop/README.md) | Windows app: C++ / Qt 6 (QML), HTTP/FTP, BitTorrent, HLS/DASH, video sites, browser extension, installer | Working, v0.1.0 |
| [android/](android/README.md) | Android app: Kotlin, XML + ViewBinding, MVVM | Skeleton, v0.1.0 |
| [website/](website/README.md) | Product site: Next.js 16, React 19, Tailwind 4 | Skeleton (landing page) |
| [docs/](docs/README.md) | What the products agree on: shared formats and protocols (`docs/contracts/`), the feature matrix, brand assets. Specs only, never code | Started |

Building, testing and releasing are described in each product's own folder.

Releases are tagged per product: `desktop-v0.1.0`, `android-v0.1.0`, and so on.
