# Provenance

Extracted non-destructively with preserved Git history via `git subtree split --prefix=native/adi_cog` from private `shetautnetjer/ADI` at commit `751f678` (`main`).

- **Source history preserved:** `38e5ddf` -> `424eb67` -> `52dd50b` -> `60bd6be` -> `751f678`
- **Initial release tag:** `v0.1.0` (experimental; `adi::` namespaces and `adi-cog` CLI preserved)
- **Architectural boundary:** Independent of ADI OS, VM infrastructure, and host-specific paths.

PTAH-19 uses the SDK's existing scalar verifier to export format 1
checkpoints to Ptah. No code is linked from a second verifier library.
