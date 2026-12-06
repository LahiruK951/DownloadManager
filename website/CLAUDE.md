@AGENTS.md

# FluxDM website (Next.js 16)

The repository-wide rules are in `../CLAUDE.md`. Everything below is relative to this `website/` folder.
Layout and commands: `README.md`.

## The boundary

- **No code shared with `desktop/` or `android/`.** No imports, symlinks or relative paths into them, and no
  build step that reads their sources or `../docs`. Feature text, versions and screenshots are copied in
  by hand (`src/content/`, `src/lib/site.ts`, `public/`).
- Colours come from `../docs/brand/README.md`, copied into `src/app/globals.css`. The icon
  (`src/app/icon.svg`) is drawn from the brand geometry.
- If the site hosts the desktop update manifest (`latest.json`), follow the spec in `../docs/contracts/`
  (write it first if it doesn't exist). Never put a signing key in this folder or in CI config.
- Update `../docs/features.md` (Website column) when a site feature lands.

## Stack

Same as the owner's LearnCPP site: Next.js 16 App Router, React 19 (React Compiler conventions: don't
add manual `useMemo`/`useCallback` without checking lint), TypeScript strict, Tailwind 4 through
`@tailwindcss/postcss`, ESLint 9 (`eslint-config-next`), Vitest. `@/*` maps to `src/*`. Server Components
by default; add `"use client"` only where interaction needs it.

Purpose so far: product landing page with a download section. Hosting isn't chosen yet. Download
links stay `undefined` (shown as "Coming soon") until there is a public release host.

## Before committing

```bash
npm test            # Vitest unit tests (tests/unit)
npm run typecheck
npx eslint .
npm run build
```

- Internet data is metered. `npm install` of a new package or version needs the owner's OK when it
  isn't already in the npm cache: try `npm install --offline` first to see what's missing.
- Look at pages with `npm run build && npm run start -- -p <port>` and fetch them. Don't open browser
  windows on the owner's desktop.

## Git

Branches, gates and tags follow `../CLAUDE.md`. Subjects start with `Website:`. Tags `website-vX.Y.Z`.
Commit `package-lock.json`; never `.env*` files with real values.
