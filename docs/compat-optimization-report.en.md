# Compatibility optimization comparison

[中文](./compat-optimization-report.md)

Date: 2026-10-27. The independent baseline is v1.3.15 at `1c9dacb9b438b5aae5990abb0f8ad44fd7ec712f`. This update preserves the version, public APIs, types, defaults, synchronous construction, and self-contained files. It has not been pushed or published.

## Full-build compression and source checks

Full builds reuse the custom build's Rolldown compression settings, retaining function, class, and property names. The compressed main entry is copied to the independent Worker entry; the configuration entry stays unchanged, and compression errors fail the build. Slim builds and DOM/Worker custom builds for all six backends retain their previous bytes.

| Raw bytes of one self-contained JS file | Before | After | Change |
|---|---:|---:|---:|
| Full main / independent Worker entry (each) | 496391 | 426782 | -69609 (-14.02%) |
| WebGL2 128² slim build | 202100 | 202100 | 0 |
| Configuration entry | 27137 | 27137 | 0 |

Full-entry SHA-256:

- Before: `449b3f44b453b5e2f9699956af61bba4e56ade15b7616ce296a18649a32fdf3d`.
- After: `b1b25fa3b68f286bb177692c5b9751ca595d560b2ac57d9ee9cb0ec35ca6a9fa`.

Main and Worker entries are byte-identical. Exports, methods and constructor names throughout the prototype chain, default values, and types are unchanged. Independent comparisons passed 55 scenes covering six backends, DPR 1/2, themes, opacity, dissolve direction, compositing references, default and frequent-readback Canvas contexts, real Workers, and 13 slim/custom profiles. Licenses and custom JS files were compared byte for byte.

`check:fast` uses current source; default `npm test` and release checks still use built outputs, sharing the same smoke assertions. With Node v24.16.0, fast checks passed after moving the entire `dist` directory aside without recreating it. They also passed with a throwing sentinel in the stale entry, while default smoke correctly failed. Default smoke passed after restoring the artifact, and unknown selector arguments were rejected.

## Rejected ring-stop experiment

The experiment compacted only successfully prepared stop caches within a frame: it removed an interior point when three consecutive CSS colors matched and positions strictly increased, preserving endpoints and all coincident stops. Initial color-evaluation/write ordering, failure behavior, and the original 900-case sampling golden remained intact. Shaders, sampling density, and the software Bloom pyramid were unchanged.

The first four Native cases using frequent-readback contexts matched, but the default Canvas raster path showed repeatable pixel differences. Three alternating control rounds were then run for both Native and Software. Baseline-to-baseline and candidate-to-candidate sample hashes were individually identical. At 320×240, DPR 1, with two simultaneous clicks sampled at 120 ms:

| Backend | Changed pixels | Changed channels | Maximum channel difference (0..255) |
|---|---:|---:|---:|
| Native | 28 | 35 | 4 |
| Software | 16 | 19 | 3 |

All three rounds produced the same differences. The implementation and experiment-specific tests were reverted without changing goldens, thresholds, or default Canvas contexts. The candidate failed the pixel gate and did not proceed to five-round performance acceptance; no runtime speedup is claimed. High-resolution and remaining candidate cases stopped after the pixel failure and must not be reported as passing.

## Verification record

Completed: independent builds and hashes, 55 browser scene comparisons, compression success/failure contracts, exact resource-codec checks, source checks, and missing/stale artifact checks. Final release-gate and actual-asset verification results will be added here separately.

Independent snapshots, profiles, and SHA-256 records are local to `test-results/compat-update-20261027/`: `baseline/manifest.json`, `compact/manifest.json`, `compare-baseline-compact.json`, and `source-check.json`. The rejected candidate remains in `ring/`, `ring-rejected.patch`, `ring-pixels.json`, and `ring-control.json`; it is excluded from published files.
