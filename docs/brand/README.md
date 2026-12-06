# FluxDM brand

The look every FluxDM product shares. Apps **copy** these values into their own theme files (QML theme,
Android `colors.xml`, website CSS tokens). They never read this folder at build time. When a value
changes here, update each app's copy in the same change.

## Name

**FluxDM**: one word, capital F, D and M. "Flux" alone is fine in casual UI text. Never use Free
Download Manager / FDM names or assets.

## Colours

Every product has light and dark themes that follow the system setting. The values come from the desktop
app (`desktop/qml/Theme.qml`), which defined them first.

| Token | Light | Dark | Use |
|---|---|---|---|
| bg | `#f6f7f9` | `#1b1d21` | Window / page background |
| surface | `#ffffff` | `#23262b` | Cards, panels, dialogs |
| surfaceAlt | `#eef0f3` | `#2b2f35` | Secondary surface, chips |
| border | `#e1e4e8` | `#363a41` | Dividers, outlines |
| borderStrong | `#c9ced5` | `#4a4f57` | Input outlines |
| text | `#1f2328` | `#e6e8eb` | Body text |
| textDim | `#656d76` | `#9aa1ab` | Secondary text |
| textDisabled | `#b1b7bf` | `#5c636d` | Disabled text |
| accent | `#2f7cf6` | `#4c8dff` | Primary actions, progress, links |
| accentHover | `#1f6be0` | `#6aa0ff` | Accent hover |
| accentPressed | `#1a5cc4` | `#3a78e6` | Accent pressed |
| accentSoft | `#e6efff` | `#1f3354` | Accent background tint |
| selection | `#dde9fd` | `#233756` | Selected rows |
| success | `#2da44e` | `#3fb950` | Finished |
| warning | `#bf8700` | `#d29922` | Paused, attention |
| error | `#d1242f` | `#f85149` | Failed |
| errorSoft | `#fdecee` | `#3a1f22` | Error background tint |

## Shape and type

- Corner radius 8 (controls), 12 (cards and dialogs).
- Desktop body text is 13 px and titles are 17 px. Mobile and web scale these up to their platform
  defaults and keep the same ratio.

## Icon

A rounded blue tile with a white down arrow over a short white bar. The desktop draws it at runtime and
commits `desktop/resources/fluxdm.ico`. Other apps draw their own vector version from this geometry.
Coordinates are fractions of the icon size `s`, with the origin at top-left:

- **Tile:** rounded rectangle from (0.04, 0.04), 0.92 × 0.92, corner radius 0.22. Vertical linear gradient
  from `#4c8dff` (top) to `#1f5fd6` (bottom).
- **Arrow (white):** polygon (0.42, 0.20) → (0.58, 0.20) → (0.58, 0.48) → (0.72, 0.48) → (0.50, 0.70) →
  (0.28, 0.48) → (0.42, 0.48), closed.
- **Bar (white):** rounded rectangle from (0.26, 0.75), 0.48 × 0.07, corner radius 0.03.

On a 108-unit Android adaptive icon, draw the arrow and bar on the gradient background, scaled into the
central 72-unit safe zone.
