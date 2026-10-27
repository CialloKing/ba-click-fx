# Shader compaction and transparent-output experiment

[中文](./shader-transparent-report.md)

Date: 2026-10-27. Branch: `codex/shader-transparent-optimization`. Version remains `1.3.15`; delivery consists of local commits, without pushing or publishing. Build-time Shader compaction is retained. The transparent-output runtime candidate was reverted after missing the performance gates.

## Independent baselines and size

Clean commit `3056f85fdd648405721a92b15efc1fc240b1991f` supplied full, slim and 18 backend/integration custom builds, plus an `original` encoding control. Clean post-Shader commit `f34212fbb49474a3887984d81906c050ca16375e` supplied the second baseline used exclusively for the transparency experiment. Both retain source archives, configurations, artifacts and per-file SHA-256 hashes.

Sizes below are **raw bytes of one self-contained JS file**, not compressed transfer sizes or total assets.

| Artifact | Original baseline | After Shader compaction | Change |
|---|---:|---:|---:|
| Full main / Worker (each) | 426782 | 419548 | -7234 (-1.70%) |
| WebGL2 128² slim | 202100 | 197508 | -4592 (-2.27%) |
| Configuration entry | 27137 | 27137 | 0 |
| `original` WebGL2 DOM control | 459767 | 459767 | 0 |

All 18 custom artifacts shrank: WebGL2 and WebGL2 Bloom save 4592 B each for DOM, manual and Worker; WebGPU and WebGPU HDR save 2043 B; Native and Software save 599 B. Slim shares the same processing. The `original` control, configuration entry, declarations and licenses remain byte-identical. Full main and Worker are identical.

Post-Shader main JS SHA-256:

- Full: `92fceb80aa3c4d271afa787d4faa2eb6c3506b31bf3a38d136e807e66d963892`
- Slim: `c2b8b4a339615fe1ba27d1e0e5b31805d2b889e1893ee2277b3ffb0c4e46981c`

## Shader processing and compatibility

A shared JavaScript AST pass locates static `*_SHADER` constants in four designated modules and removes ordinary comments, blank lines and line-edge whitespace. Comment removal preserves lexical separation; nested WGSL block comments are supported. Preprocessor directives, continuations and license comments retain their text. Dynamic strings, interpolation, tagged templates, unterminated comments, unsupported directive structures and location macros fail the build. Identifiers, expressions, numbers and evaluation order are unchanged.

Full builds run this pass in Vite. Custom builds run it before pruning and inlining, while the constants can still be located by name. Development source and `original` encoding controls skip it. Existing JS compaction continues to preserve function, class and property names. GLSL comment continuations and standalone CR line endings are also rejected to prevent comment or blank-line removal from changing lexical scope; current Shaders use neither structure.

Independent baselines passed 86 byte-exact pixel comparisons: 62 standard cases and 24 extended cases. Coverage includes six backend modes, WebGPU/HDR, Canvas, real Workers, default/other themes, lifecycle phases, reverse rotation and dissolve, opacity, DPR 1/2, Scene/reference backgrounds and overlay compositing strategies. Public exports, method names across the full prototype chain and defaults match. Existing golden data and tolerances are unchanged.

## Transparent-output experiment: rejected

The candidate skipped Canvas primitives and GPU geometry preparation only for `opacity === 0`, `browser-overlay`, no compositing reference and zero independent contrast-layer alpha. Backend preparation, input, lifetimes, expiry, readback and fault detection remained active. It did not rewrite Software Bloom, change initialization/reclamation or add cross-frame pixel caches.

Behavior probes compare initially zero opacity, `1→0→1`, hidden input/expiry, pause/resume, resize/DPR transitions, multiple instances, references, Scene output, independent contrast, partial opacity, synchronous reentry, readback faults and GPU failure returns. They record pixel hashes, particle state and backend events across 24 backend/DPR/Worker combinations and eight cases at two viewport sizes. Paused WebGPU presentation textures must be copied before yielding; initial asynchronous readback differences were investigated using same-version repeats and the probe was corrected, retaining the original records. Artificial GPU Worker failures produce the same pre-existing unavailable Canvas 2D context error in both builds. This limitation is recorded, not counted as successful Canvas recovery.

Five alternating A/B rounds ran in Edge `149.0.4022.69` with fixed inputs and logical time. Each small-viewport phase uses 40 warm-up frames and 100 samples, plus 30 recovery samples; large-viewport counts are 8, 24 and 12. Table medians pool the five rounds; improving-round counts compare individual round medians. Timings include synchronous input and frame submission, with GPU completion waits outside the clock. They do not measure GPU execution time or actual FPS. Diagnostic counts were collected separately.

| Backend / viewport / DPR | Hidden median, baseline→candidate (ms) | Change | Improving rounds |
|---|---:|---:|---:|
| Native / 320×240 / 1 | 5.50 → 0.20 | Timer-limited | 5/5 |
| Native / 1920×1080 / 2 | 26.40 → 13.00 | -50.76% | 5/5 |
| Software / 320×240 / 1 | 20.50 → 15.70 | -23.41% | 5/5 |
| Software / 1920×1080 / 2 | 470.95 → 458.65 | -2.61% | 3/5 |
| WebGL2 / 320×240 / 1 | 0.40 → 0.40 | Timer-limited | 2/5 |
| WebGL2 / 1920×1080 / 2 | 0.50 → 0.50 | Timer-limited | 1/5 |
| WebGPU / 320×240 / 1 | 0.30 → 0.20 | Timer-limited | 4/5 |
| WebGPU / 1920×1080 / 2 | 0.40 → 0.30 | Timer-limited | 3/5 |

Evidence review found that asynchronous WebGPU initialization reset the probe's manual DPR: the original large WebGPU samples actually rendered at DPR=1 and cannot count toward DPR=2 acceptance. After setting browser `deviceScaleFactor` and resizing after initialization, five timing rounds and separate counts were rerun for that backend. The table uses the corrected results; original records remain available. All eight behavior cases verify physical dimensions, including 3840×2160 for the large viewport. The 86 Shader and 32 transparency comparisons also passed again with the corrected probe. Statistics remove sub-nanosecond subtraction noise before counting improving rounds, so equal timer bins do not count as improvements.

Large-viewport Software misses both four improving rounds and the 5% reduction target. Its visible median rises from 1050.50 ms to 1143.35 ms (+8.84%). Large-viewport Native visible P95 also rises 8.04%, exceeding the 5% limit. An approximately 0.1 ms clock step cannot establish 5% differences in several short-frame cases. No benefit is claimed for those cases, and noisy observations are not treated as general regression conclusions. The overall gates fail, so the experiment was neither merged nor expanded further.

Separate counts confirm fault-detection calls remain: across the complete small-viewport sequence, Native readbacks stay at 340, Software readbacks at 1190 and GPU `renderScene` calls at 340. Native conic gradients fall from 25792 to 12944; Software from 77376 to 64528. These counts do not enter timing conclusions.

## Local evidence and release verification

The ignored directory `test-results/shader-transparent-20261027/` retains this round's evidence without overwriting the previous round:

- `baseline/`, `shader-2/`: clean baseline configurations, artifacts, source archives and SHA-256. `shader/` retains an intermediate build.
- `compare-baseline-shader-2*.json`: size, interface and independent pixel comparisons.
- `transparent/`, `transparent-rejected.patch`: rejected artifacts and runtime patch.
- `transparent-{pixels,control,performance,counts}.json`, `transparent-performance-summary.json`: behavior, five-round raw timing, separate counts and statistics; adjacent scripts support reruns.
- `release-gate.json`, `asset-verification.json`, `asset-pixels-{slim,zopfli}.json`: complete release gate, actual asset structure/checksums and asset pixels.

Code commit `9d1bc4e` passed `check:fast` and the complete `check:release`. The release gate built 79 custom artifacts and reused 35, covering core pixels, real Workers, lifecycle, WebGPU/HDR, Canvas, custom pruning, slim builds and npm package-install/type checks. Existing golden data and tolerances were unchanged.

`release:prepare` generated 11 actual assets. Verification checks every file in both ZIPs, declarations, licenses, all 10 SHA256SUMS entries, identical main/Worker bytes and full/slim JS hashes matching the second baseline. Slim and Zopfli release tests ran against these assets: all 12 pixel samples have `changedPixels=0` and `MAE=0`; slim initialization-failure and context-restoration checks passed. The final record commit only updates these bilingual reports. Assets are rebuilt from the final clean HEAD and verified again, with JS/declarations/licenses identical to the tested artifacts. Version changes, pushing and publishing remain separate work.
