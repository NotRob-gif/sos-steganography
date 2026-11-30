# CDP Progress Log

This file tracks the remaining roadmap so work can resume at any point.
It is updated in the same commit as each step.

## How to resume

1. Check `git branch --show-current` and the **Current status** below.
2. Make sure dependencies exist: run `setup_dependencies.ps1` if `cspice/` or `kernels/` is missing.
3. Build: `MSBuild CDP-Experiment.slnx -p:Configuration=Release -p:Platform=x64`.
4. Continue with the first unchecked step of the current milestone.

Working rules:
- One branch per milestone, cut from `main`; commit after each step.
- Before merging: Release and Debug builds, all tests, the milestone's checks, clean `git status`.
- Merge with `--no-ff` and an annotated tag. Never push (the owner pushes from GitHub Desktop).
- If a check fails or a decision belongs to the owner: stop and write a summary here.
- Never change an algorithm just to make a check pass.

## Current status

- **Milestone:** M3, Phase 3 CDP-Detector v0.1 (BLOCKED, see M3)
- **Branch:** `m3-detector`
- **Last tag:** `v2.1`

## Milestones

### M0: merge the refactor (done)
- [x] Merged `refactor/cdp-core` into `main` with `--no-ff` (merge commit `b44fdf6`).
- [x] Verified on `main`: Release and Debug builds pass, Phase 1 output identical to baseline, toolkit run (seed `2672600482584227309`) identical to baseline and to `results/phase2_500_experiments.csv` (all columns except `runtime_ms`, plus all 1,000 message and encoded files).
- [x] Tagged `phase2-v1` on the merge commit.

### M1: portable algorithm v2 (#1, #2, #5, #14, #15). Branch `m1-portable-v2`, tag `v2.0` (done)
- [x] Bounded draw `uniformBelow` (threshold `(0 - n) % n`) and Fisher-Yates shuffle replace `std::shuffle` and `uniform_int_distribution`.
- [x] Integer seed derivation: `llround` km + SplitMix64.
- [x] Toolkit session generation uses `uniformBelow`.
- [x] CDP-Tests project with golden vectors (no kernels needed); `getPlanetDistance` moved to `cdp_celestial.cpp`.
- [x] GitHub Actions workflow (push to main + manual only).
- [x] Pinned SHA-256 checks in `setup_dependencies.ps1` (cspice.zip N0067 `98d60b81…17625dc`, both kernels; existing kernels are checked too; tested with installed, fresh and corrupted files).
- [x] Full-precision distances and rounded-km columns in the CSV.
- [x] Rerun Phase 2 as `results/phase2_v2_*` (500/500 on all three checks; two runs byte-identical; all 500 seeds recomputed from the CSV by `tools/verify_phase2_seeds.py`).
- [x] Regenerate `encoded_cover_msg1/2.txt` with v2 (seeds 6548499954817075681 and 2565363011890479196; both byte-identical to the Python reference; 2,081 / 90,346 characters differ = 2.3034%).
- [x] README "Algorithm Versions" section (also fixed the 55.98% and "1,404.08000" figures from the M2 list, via the v1/v2 table).
- [x] Pre-merge verification: Debug and Release rebuilds with no new warnings; CDP-Tests 2110/2110 (MSBuild Debug, Release, and CMake); Phase 1 SUCCESS (2.3034%); toolkit 500/500 on all checks, two runs byte-identical and identical to `results/phase2_v2_experiments.csv`; 500/500 seeds recomputed; clean tree.
- [ ] CI on GCC/Clang: runs after the owner pushes `main`.

### M2: tests and robustness (#3, #9, #10, #11, README items). Branch `m2-robustness`, tag `v2.1` (done)
- [x] CSPICE errors become C++ exceptions (`cdp::initSpiceErrors`, `loadKernel`, `utcToEt`, `getPlanetDistance`, `unloadAllKernels`); Main and the toolkit no longer call CSPICE directly. CSPICE integration tests (`tests/test_spice.cpp`) run in the VS project only; 6/6 pass.
- [x] Near-miss wrong seeds (messageNum +/-1, time +/-1 s, planets swapped) with bit-error rate and seed-collision reporting; `cdp::extractBits`; `catch (...)` and the dead `++wrongSeed` branch removed. Seed 2672600482584227309: all 2,499 non-colliding near misses have BER 46.7-53.6% (mean ~49.8%), none recovered the message; 1 collision in 2,500 (time_minus1s, run 154, Mercury/Jupiter 2033 AUG 26 02:47:47 UTC).
- [x] Failures recorded as ERROR rows (`status`, `error_message` columns) instead of aborting; exit code 1 on any error or failed check. Forced-failure check: 100 covers + 1 tiny cover, 2 runs each -> 2 ERROR rows, 200 OK rows all passing, exit 1. Normal run unchanged (byte-identical).
- [x] Phase 1 compares two encodings made in the same run (messageNum 2 vs 1: 2,081 differences, 2.3034%, same as the committed v2 files); exit code 1 if any check fails.
- [x] Command-line arguments (`cdp_cli.h`, header-only, tested in CDP-Tests). Main: `--date --planets --message-num --compare-with --message-file --cover --kernels --help` (named `--message-file` instead of the plan's `--secret`, since the file is being renamed to sample_message.txt). Toolkit: `--project --runs --seed --out --help`; no arguments keeps the prompts. CLI and interactive toolkit runs are byte-identical.
- [x] Renamed `secret.txt` to `sample_message.txt`; README (quick start with CLI, near-miss controls, ERROR rows, repository structure) and toolkit README updated.
- [x] `results/phase2_v2_*` regenerated with near-miss and status columns (45 existing columns unchanged; 500/500 seeds recomputed); README near-miss table.
- [x] Pre-merge verification: Debug/Release rebuilds with no new warnings; CDP-Tests 2145/2145 (incl. 6 CSPICE tests) in Debug and Release, CMake build passes; Phase 1 SUCCESS and option checks (custom run, --help, typo, unknown SPICE body); toolkit two runs byte-identical and identical to `results/phase2_v2_experiments.csv`, near misses all in range; forced failure gives 1 ERROR row of 101 and exit 1; clean tree.

### M3: Phase 3, CDP-Detector v0.1 (#12, #13). Branch `m3-detector`, tag `phase3-v0.1`
**BLOCKED (2026-11-30): waiting on Project Gutenberg / owner decision.**
- Before downloading, the Gutenberg robot access policy (https://www.gutenberg.org/policy/robot_access.html) and licence (https://www.gutenberg.org/policy/license.html) were fetched to confirm mirror, rate limit, file layout and redistribution terms. Both returned HTTP 503 with `Retry-After: 21600` (6 hours).
- Nothing was downloaded. Per the plan (follow the robot policy; stop on licensing questions; stop if a dependency is unavailable), work stopped here.
- To resume: re-read both pages after the Retry-After window. If they confirm mirror use with rate limiting and allow redistribution of public-domain texts with the Gutenberg header/footer removed, continue with step 1 (dataset). Otherwise ask the owner.
- [ ] Dataset (tools script, `dataset/gutenberg-covers/`, manifest, quality gate, frame-capacity report).
- [ ] CDP-Detector project, features, logistic regression.
- [ ] Experiments and `results/phase3_*`.
- [ ] README Phase 3 section.

### M4: Phase 4 encryption (#6). Branch `m4-encryption`, tag `phase4-v1`
Not started.

### M5: wrap-up. Branch `m5-docs`, tag `v1.0`
Not started.

## Decisions

Confirmed by the owner:
- Crypto library: OpenSSL 3.5+ via VS's bundled vcpkg, pinned in `vcpkg.json`.
- Phase 4 framing: fixed 640-byte encrypted frame, no plaintext length header.
- KEM transport: one-time handshake; the ML-KEM ciphertext travels out-of-band.
- Phase 3 dataset: commit the cleaned Project Gutenberg covers plus script and manifest.
- No messageNum reuse per shared secret (sender-side ledger, tested).
- CI runs only on pushes to `main` and manual runs; from M4 on it installs pinned OpenSSL via vcpkg.
- Gutenberg downloads follow the robot policy (mirror, rate-limited).

Made during implementation:
- Test framework: a small hand-written `CHECK` macro, no dependency.
- Detector: C++ logistic regression, commented.
- v1 algorithm is removed from the code once v2 lands; tag `phase2-v1` preserves it.
- Golden vectors come from an independent Python reference (`tests/golden/make_golden.py`), not from the C++ output. It checks MT19937-64 against the C++ standard's conformance value and agrees with the C++ Phase 1 seed (2565363011890479196).
- Near-miss seed collisions were much rarer than expected (1 of 2,500; time -1 s only), because most planet distances change by several km per second. Reported as measured; rounding unchanged.
- Cross-platform: MSVC is the only local compiler (no clang-cl, no WSL); other platforms are covered by CI after a push to `main`.

## Environment notes
- Visual Studio 18 Community, MSBuild at `C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe`, platform toolset v145.
- CSPICE N0067. Kernel SHA-256: `de440.bsp` `a4ce9bf9b3282becc9f4b2ac3cebe03a2ae7599981aabd7265fd8482fff7c4b5`, `naif0012.tls` `678e32bdb5a744117a467cd9601cd6b373f0e9bc9bbde1371d5eee39600a039b`.
- Known harmless linker warning: `LNK4098 LIBCMT` (CSPICE uses the static C runtime).
