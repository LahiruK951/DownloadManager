# FluxDM website (planned)

Status: **not started. The purpose and stack aren't settled yet** (product and download page? update
manifest host? docs?). Agree on them with the user first, then replace this file with the real rules,
commands and layout.

The repository-wide rules are in `../CLAUDE.md`. For this folder that means:

- **No code shared with `desktop/` or `android/`.** No imports, symlinks or relative paths into them, and no
  build step that reads their sources. Feature text and screenshots are copied in, not linked.
- If the site hosts the desktop update manifest (`latest.json`), follow the spec in `../docs/contracts/`
  (write it first if it doesn't exist). Never put a signing key in this folder or in CI config.
- Brand assets come from `../docs/brand/` as copies.
- Own `.gitignore` (`node_modules/`, build output), own version, tags `website-vX.Y.Z`.
