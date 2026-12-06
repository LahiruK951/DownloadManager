# FluxDM website

The FluxDM product site (see the [root README](../README.md)): a landing page with features and a download
section. Next.js 16 (App Router), React 19, TypeScript, Tailwind 4.

**Status:** skeleton. One page, no hosting chosen yet, download links "coming soon".

```bash
npm install
npm run dev          # http://localhost:3000
```

## Scripts

| Command | What it does |
|---|---|
| `npm run dev` | Dev server |
| `npm run build` | Production build (the landing page is prerendered) |
| `npm run start` | Serve the production build |
| `npm test` | Vitest unit tests |
| `npm run typecheck` | `tsc --noEmit` |
| `npm run lint` | ESLint |

## Layout

| Path | What |
|---|---|
| `src/app/layout.tsx` | Root layout and metadata |
| `src/app/page.tsx` | Landing page: hero, features, downloads |
| `src/app/globals.css` | Tailwind and the FluxDM palette (light/dark from the system) |
| `src/app/icon.svg` | Favicon, drawn from the brand geometry |
| `src/content/features.ts` | Feature cards (text copied from the desktop feature list) |
| `src/lib/site.ts` | Name, tagline, desktop version, download targets |
| `tests/unit/` | Vitest tests |
