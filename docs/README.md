# docs: what the FluxDM products share

This folder is the **only** thing the FluxDM products share, and it holds **specs and assets only**. It never
holds code: no source files, scripts, libraries or generated build inputs.

| Path | What |
|---|---|
| `features.md` | Feature matrix: which product has which feature |
| `contracts/` | Specs for anything two products must agree on (formats, protocols, signatures) |
| `brand/` | Logo, icons, colours, product naming (added when the first asset is needed) |

## Rules

- Apps read these specs. They never import or build against anything in here. An app may **copy** an asset
  from `brand/` into its own folder.
- A spec is written **before** a second product implements the format. Usually it's written from the
  product that already has it.
- Changing a contract: update the spec first and give it a version bump (new file or a version section),
  then update each app. Each spec lists which products support which version.
- Specs describe behaviour exactly enough to implement from: field names, types, required vs optional,
  encoding, limits, error cases and an example. JSON Schema files may sit next to a spec.
