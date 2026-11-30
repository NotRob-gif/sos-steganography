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

- **Milestone:** M4, Phase 4 encryption (PAUSED by owner; see M4)
- **Branch:** `m4-encryption`
- **Last tag:** `phase3-v0.1`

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

### M3: Phase 3, CDP-Detector v0.1 (#12, #13). Branch `m3-detector`, tag `phase3-v0.1` (done)
- Blocker resolved (owner decision, 2026-11-30): the owner checked Gutenberg's terms. Never contact gutenberg.org; download only from an official third-party mirror (mirrors.xmission.com/gutenberg), one request at a time, >= 2 s apart; skip copyrighted / permission-posted books and use a replacement; keep ID, title, author and mirror URL.
- [x] Dataset: `tools/build_gutenberg_dataset.py` (Python instead of the planned PowerShell: clearer cleaning/manifest code, same as the other tools). Mirror files have no Gutenberg header, so title/author and the copyright flag come from the mirror's GUTINDEX ("C" after the number = copyrighted); books whose front matter mentions copyright are also skipped to be safe. 120 covers from 43 books (33 train / 10 test, split by book), each cut at paragraph boundaries with >= 6,000 eligible letters; 5 candidates skipped (4 conservative copyright skips, 1 without markers). Quality gate PASS: median unique-sentence ratio 1.00 (synthetic 0.079); no Gutenberg references left. Frame capacity (>= 5,120 eligible): Gutenberg 120/120, synthetic 56/100. Offline rebuild is byte-identical. Covers total 12.4 MB (natural prose has fewer b/d/p/q letters than the synthetic text, so covers are ~103 KB).
- [x] CDP-Detector project (`detector/`, no CSPICE): 7 features (b/d and p/q balance, q per 1000, q-not-u rate, eligible entropy, unknown-word rate, one-swap-fixable word rate), class-balanced logistic regression (full-batch gradient descent from zero weights, deterministic), threshold at <= 1% FPR on TRAIN clean, ROC AUC, Wilson intervals, model save/load, `--score FILE`. TRAIN covers use a leave-one-book-out vocabulary so clean training text is not artificially free of unknown words. Unit tests in CDP-Tests (also in CMake). Added `cdp::encodeBits` (header-less embedding) for the 640-byte frame config.
- [x] Experiments and `results/phase3_*` (seed 31415; two full passes byte-identical). Full detector: 100% detection for every payload size and type (16 B to capacity, plus 640-byte frame), 0/29 clean test covers flagged (95% CI 0-11.7%), AUC 1.000; `q_not_u_rate` dominates (weight 7.38). Added an `--exclude` ablation option (beyond the plan, to answer "is it only q?"): without q-not-u and swap-fix, <= 64 B is mostly undetected (3-10%), 128 B ~35-39%, >= 256 B and frame_640 still 100%. Synthetic set inflates detectability (128 B: 100% vs 39%). Plaintext vs random payloads: no meaningful difference. Summary in `results/phase3_summary.md`.
- [x] README Phase 3 section (status, results table, findings, limitations, repository structure).
- [x] Pre-merge verification: builds clean; CDP-Tests 2177/2177 (Debug, Release; CMake 2168 without CSPICE tests); Phase 1 and options; toolkit x2 identical to committed v2 results; forced failure; detector reproduces all 15 `results/phase3_*` files; offline dataset rebuild changes nothing and passes the quality gate; `--score` smoke test; clean tree.

### M4: Phase 4 encryption (#6). Branch `m4-encryption`, tag `phase4-v1`
**PAUSED by the owner (2026-11-30) at step 1 (dependency setup). No M4 code or files written yet.**
- Branch `m4-encryption` created from `main` (after the `phase3-v0.1` merge).
- vcpkg: VS 18's bundled vcpkg (2026-07-27) has no package catalogue of its own; it needs a registry baseline. Current microsoft/vcpkg commit `f116e96adc14724101579838bd227b6ebb766d4a` provides OpenSSL **3.6.5** (port-version 2). The newest 3.5.x (LTS) in that registry is **3.5.4**.
- Proposed (not yet written): `vcpkg.json` with `openssl` `version>= 3.5.0`, and `vcpkg-configuration.json` pinning the baseline above, which resolves to 3.6.5. **Open question for the owner:** 3.6.5 (newest, meets "3.5+") or an override pinning 3.5.4 (LTS line, older snapshot)?
- Planned build setup: triplet `x64-windows-static-md` (static OpenSSL libs, same DLL C runtime as the projects, no DLLs to copy), installed into `vcpkg_installed/` (to be gitignored), with include/lib paths set explicitly in each `.vcxproj` like CSPICE.
- Next steps after the decision: write the two vcpkg files, install OpenSSL, then follow the plan (`cdp_crypto.h/.cpp`, key schedule, fixed 640-byte frame, messageNum ledger, CLI tools, tests incl. known-answer vectors, detector rerun on encrypted frames).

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
