# FluxDM repository rules

This repository holds every FluxDM product. Each top-level app folder is a **separate project**:

| Folder | Project |
|---|---|
| `desktop/` | Windows app, C++ / Qt 6. Rules and commands: `desktop/CLAUDE.md` |
| `android/` | Android app, Kotlin (XML + ViewBinding). Rules and commands: `android/CLAUDE.md` |
| `website/` | Product website, Next.js 16. Rules and commands: `website/CLAUDE.md` |
| `docs/` | Shared specs and assets. Not a project, never code |

## The boundary (hard rule)

- **No code is shared between `desktop/`, `android/` and `website/`.** No `#include`, import, build-system
  reference, relative path (`../desktop/...`), symlink, git submodule or shared package across them.
- Reading another app's code **to learn how it behaves** is fine and encouraged. Port the behaviour and write
  it again in the target app's own language and style. Don't copy files across.
- `docs/` is the only shared place, and it holds specs and assets only. An app may copy an asset out of
  `docs/brand/` into its own folder. It never builds against `docs/` directly.
- Each app has its own build, tests, dependencies, `.gitignore`, version and release tags.

## Contracts first

Anything two products must agree on (file formats such as the download list export, the remote control
API, the update manifest and its signature, deep links) is specified in `docs/contracts/`:

- Before an app implements or changes a shared format, read the spec. If no spec exists yet, write it first,
  from the app that already implements it.
- A change to a contract updates the spec first (with a version bump, e.g. `download-list-v3.md`), then
  each app that uses it. Note in the spec which apps support which version.
- Keep `docs/features.md` up to date when a feature lands in any app.

## How to work

- Work from inside the app folder. Paths and commands in an app's CLAUDE.md and README are relative to that
  folder.
- One task usually touches one app. If a task touches several apps, say so. Change the contract first,
  then each app, committing each step separately.

## Git

- Commit each finished feature once it builds and its tests pass. Don't batch features.
- Big changes go on a branch from `main`. Merge with `git merge --no-ff` only after full testing and the
  user's OK.
- Never push unless the user asks.
- Write commit messages to a file and use `git commit -F <file>` (PowerShell 5.1 mangles multi-line `-m`).
  Prefix the subject with the app when it isn't obvious (`Android: ...`, `Website: ...`).
- Release tags are per app: `desktop-vX.Y.Z`, `android-vX.Y.Z`, `website-vX.Y.Z`.

## Always

- The product name is **FluxDM**. No Free Download Manager / FDM branding, names, assets or copied code in
  any product. Observing FDM's behaviour for parity is fine.
- Never commit secrets: signing keys (update manifests, Android keystores), API tokens, `local.properties`
  and the like.
