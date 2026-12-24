# SOS technical notes

This page holds the detail behind the [README](../README.md): how the seed is built, how each experiment is checked, and the full results.

SOS was previously named CDP. File names, program names, and the `"CDP-v2-s"` seed constant still use the old name. The constant must not change, because every published seed depends on it. The code comments call the seeded position shuffle "dyslexic jitter".

**Contents:** [Planetary data](#planetary-data) | [Seed derivation](#seed-derivation) | [Message format](#message-format) | [Phase 1 results](#phase-1-results) | [Phase 2 validation checks](#phase-2-validation-checks) | [Phase 2 results](#phase-2-results) | [Algorithm versions](#algorithm-versions) | [Phase 3 results](#phase-3-results)

## Planetary data

The planetary calculations use real astronomical data. The project uses the C version of the NASA/JPL SPICE Toolkit, CSPICE, with a Visual Studio C++ project.

The main kernel files used are:

- `naif0012.tls` - leap-second information
- `de440.bsp` - planetary ephemeris data

The original proof-of-concept test used:

- MARS BARYCENTER
- JUPITER BARYCENTER

One Phase 1 test produced approximately:

```
Earth to Mars:     266,934,430.70 km
Earth to Jupiter:  913,875,674.78 km
```

## Seed derivation

The program turns two planetary distances and a message number into a deterministic 64-bit seed.

The current process (algorithm v2):

1. Round each distance to the nearest whole kilometre.
2. Mix messageNum with a fixed domain constant (`"CDP-v2-s"`) using SplitMix64.
3. Mix in the second rounded distance with SplitMix64.
4. Mix in the first rounded distance with SplitMix64.

SplitMix64 is a small, published 64-bit mixing function. It is not cryptography; it only spreads whole numbers into a well-mixed seed in a way every compiler computes identically.

Changing messageNum, either distance, or the order of the planets changes the final seed and therefore changes the shuffled embedding positions.

The original v1 process (ratio × 1,000,000 × distance, reduced modulo 1,000,000,007, XOR messageNum) is described under [Algorithm versions](#algorithm-versions).

## Message format

The hidden message is currently converted into:

```
[32-bit message length][message bytes]
```

Each normal message character requires 8 bits.

Required carrier positions:

```
32 + (message characters x 8)
```

For the original 291-character Phase 1 message:

- Message characters: 291
- Bits required: 2,360

## Phase 1 results

Original cover:

- Cover length: 90,346 characters
- Eligible positions: 12,679
- Required positions: 2,360
- Capacity result: PASS

The Phase 1 jitter test compared two encoded outputs where only messageNum changed (messageNum 1 vs 2, Mars and Jupiter barycenters on 2026 SEP 12 12:00:00 UTC).

| | Algorithm v1 | Algorithm v2 |
|---|---|---|
| Characters compared | 90,346 | 90,346 |
| Different positions | 2,115 | 2,081 |
| Difference percent | 2.3410% | 2.3034% |
| Seed (messageNum 2) | 18,937,626 | 2,565,363,011,890,479,196 |

In both versions, both encoded covers recovered the same original hidden message. The committed `encoded_cover_msg1.txt` / `encoded_cover_msg2.txt` are the v2 outputs; the v1 files are available at commit `b44fdf6`.

## Phase 2 validation checks

Each Phase 2 experiment performs three main checks.

**1. Correct-Seed Recovery**

The encoded message is decoded using the same seed used during embedding.

Expected result:

```
Recovered message = original hidden message
```

**2. Deterministic Repeatability**

The exact same experiment is encoded again in the same run.

Expected result:

```
Same inputs = same encoded output
```

This in-process check catches accidental state or randomness inside one run. Reproducibility across runs and machines is checked separately: two toolkit runs with the same master seed must be byte-identical, `tools/verify_phase2_seeds.py` recomputes every seed from the CSV, and CDP-Tests compares the core against independent golden vectors.

**3. Near-Miss Wrong-Seed Negative Controls**

The first version of this control decoded with a seed that had many bits flipped and counted any error as a pass. A random 32-bit length header almost never fits the cover, so that check could not realistically fail.

Each experiment now tries five seeds that are *almost* right:

| Near miss | Changed input |
|---|---|
| `msgnum_plus1`, `msgnum_minus1` | messageNum ± 1 |
| `time_plus1s`, `time_minus1s` | the date ± 1 second |
| `planets_swapped` | planet 1 and planet 2 swapped |

For each one the toolkit records:

- **seed collision**: whether the near miss produced exactly the real seed. Distances are rounded to whole kilometres, so one second earlier or later can give the same rounded values. A collision decodes the message by construction; it is counted and reported separately, not as a failure.
- **bit-error rate (BER)**: the share of message bits that differ when the same number of bits is read with the near-miss seed. If the placement hides the message well, this should be close to 50%. The check range is 40–60%.
- **decode outcome**: `header_rejected`, `wrong_message` or `recovered`.

Expected result:

```
No non-colliding near miss recovers the message, and every BER is between 40% and 60%
```

Experiments that throw an error (for example a cover that is too small) are recorded as `status=ERROR` rows with the error message instead of stopping the session, and the toolkit's exit code is 1 if any experiment errored or failed a check.

These checks verify implementation behavior. They do not prove cryptographic security.

## Phase 2 results

Both runs used 100 synthetic covers × 5 runs = 500 experiments with master seed `2672600482584227309`. The v2 run uses the same master seed, but because the session generator changed too (see [Algorithm versions](#algorithm-versions)), it draws different messages, dates and planet pairs, so the two runs are comparable in aggregate, not row by row.

| | v1 (`results/phase2_500_*`) | v2 (`results/phase2_v2_*`) |
|---|---|---|
| Correct-seed decode passes | 500 / 500 | 500 / 500 |
| Repeatability passes | 500 / 500 | 500 / 500 |
| Wrong-seed rejection passes | 500 / 500 (old bit-flip control) | 500 / 500 (near-miss controls) |
| Mean cover modification | 2.2047% | 2.2011% |
| Median cover modification | 2.1763% | 2.2051% |
| Mean eligible-position change | 27.98% | 27.92% |
| Mean capacity utilization | 55.95% | 55.83% |
| Mean changed words | 1,404.08 | 1,402.01 |
| Mean runtime per experiment (different machines and checks, not comparable) | 12.3 ms | 3.60 ms |

**Near-miss negative controls (v2 run)**

| Near miss | Tested | Seed collisions | BER mean | BER min–max | Outside 40–60% | Message recovered |
|---|---|---|---|---|---|---|
| messageNum + 1 | 500 | 0 | 49.79% | 46.70–52.73% | 0 | 0 |
| messageNum − 1 | 500 | 0 | 49.84% | 47.11–52.77% | 0 | 0 |
| date + 1 s | 500 | 0 | 49.84% | 46.71–53.64% | 0 | 0 |
| date − 1 s | 500 | 1 (0.2%) | 49.85% | 47.15–53.32% | 0 | 0 |
| planets swapped | 500 | 0 | 49.91% | 47.12–53.09% | 0 | 0 |

Every near miss that did not collide read back about half of the message bits wrong, which is what an unrelated placement order should give, and none recovered the message.

The single collision (run 154, Mercury and Jupiter barycenters on 2033 AUG 26 02:47:47 UTC) shows a real property of the design: the seed only changes when one of the rounded whole-kilometre distances changes, so two moments a second apart can share a seed when both distances move by less than the remaining distance to the next rounding boundary. Collisions were rare here because most planets' distance from Earth changes by several kilometres per second, but the rate depends on the planet pair and the date.

The saved results are stored under:

```
results/
├── phase2_500_experiments.csv   (v1, as published)
├── phase2_500_summary.txt
├── phase2_v2_experiments.csv    (v2)
└── phase2_v2_summary.txt
```

For v2, every seed can be recomputed from the CSV (`distance_*_km` has 17 significant digits and `distance_*_km_rounded` holds the whole-km values):

```
python tools/verify_phase2_seeds.py results/phase2_v2_experiments.csv
500 / 500 seeds recomputed exactly from the CSV
```

These results show that the implementation behaved consistently under the tested conditions.

They do not establish:

- cryptographic security
- resistance to steganalysis
- natural-language stealth
- safe real-world communication

## Algorithm versions

SOS has two versions of the placement algorithm. Version 2 exists because version 1 was not reproducible across compilers.

**Why v1 was not portable**

1. **Seed math used `long double`.** v1 computed `distance1² / distance2 × 1,000,000`, took the remainder modulo 1,000,000,007 and truncated it. `long double` is 64-bit on MSVC, 80-bit on GCC/Clang for x86-64 Linux and 128-bit on Linux ARM64. The intermediate value reaches about 10¹⁷ (130 of the 500 v1 runs exceeded 2⁵³, where a double can no longer hold every whole number), so the seed depended on rounding noise. Re-computing all 500 v1 seeds with 80-bit precision changes **146 of 500 (29%)**.
2. **`std::shuffle` is implementation-defined.** The C++ standard fully defines `std::mt19937_64`, but not how `std::shuffle` or `std::uniform_int_distribution` turn its output into choices. MSVC, libstdc++ and libc++ produce different permutations from the same seed.
3. **Small seed space.** v1 seeds were below about 2³², even though the generator accepts 64 bits.

**What v2 changed**

| | v1 | v2 |
|---|---|---|
| Distance input | full `double` | rounded to whole km (`llround`) |
| Seed mixing | `long double` arithmetic, `fmod`, XOR messageNum | SplitMix64 over whole numbers |
| Seed size | about 32 bits | 64 bits |
| Bounded random choice | `std::uniform_int_distribution` | `cdp::uniformBelow` (rejection sampling, `threshold = (0 − n) % n`) |
| Shuffle | `std::shuffle` | `cdp::fisherYatesShuffle` |
| Toolkit session generator | standard distributions | `cdp::uniformBelow` |
| Dependencies | unpinned downloads | CSPICE N0067 and both kernels pinned by SHA-256 |

**How v2 is checked**

- `tests/golden/make_golden.py` is an independent Python implementation of v2, written from the definitions above. It checks MT19937-64 against the C++ standard's conformance value and generates the expected values in `tests/golden_vectors.inc`.
- CDP-Tests (`tests/`) checks the C++ code against those values: generator output, bounded draws (including powers of two and a value that forces redraws), shuffles, SplitMix64, rounding, seeds and a full encode. It needs no CSPICE or kernels.
- The GitHub Actions workflow runs CDP-Tests with MSVC, GCC and Clang on pushes to `main`.
- The Phase 1 covers and all 500 v2 Phase 2 seeds were reproduced by the Python reference.

**Remaining caveat**

Rounding to whole kilometres makes a platform difference very unlikely to change a seed, but not impossible: if a distance lands within about 10⁻⁷ km of a .5 km boundary, a tiny difference in the distance can round it the other way. Pinning the CSPICE version and kernel files keeps the distances themselves identical.

Commit `b44fdf6` preserves the v1 code exactly as it produced `results/phase2_500_*`.

## Phase 3 results

**Detector.** CDP-Detector v0.1 computes seven features per text:

- b/d balance
- p/q balance
- q per 1,000 letters
- share of q's not followed by u
- entropy of the b/d/p/q mix
- unknown-word rate
- the rate of unknown words that one b↔d or p↔q swap turns into real words

A class-balanced logistic regression combines them. Its threshold flags at most 1% of clean *training* covers, and every number below comes from *test* books the detector never saw.

**Dataset.** 120 excerpts from 43 public-domain Project Gutenberg books (novels, philosophy, economics, history, travel, memoir), downloaded from a Gutenberg mirror with Gutenberg's license text and all references to Gutenberg removed. Books flagged as copyrighted, or whose front matter mentions copyright, were skipped. Each excerpt holds at least 6,000 b/d/p/q letters, so all 120 can carry the 640-byte Phase 4 frame. The median unique-sentence ratio is 1.00, against 0.079 for the synthetic Phase 2 set. Details: `dataset/gutenberg-manifest.csv`, `dataset/gutenberg-candidates.csv`, `tools/build_gutenberg_dataset.py`.

| Payload (random bytes) | Letters changed (% of text) | Full detector | Without q-not-u and swap features | Letter balances + entropy only |
|---|---|---|---|---|
| 16 B | 81 (0.08%) | 100% | 3.4% | 3.4% |
| 64 B | 273 (0.27%) | 100% | 10.3% | 17.2% |
| 128 B | 532 (0.52%) | 100% | 39.1% | 43.7% |
| 256 B | 1,040 (1.01%) | 100% | 100% | 100% |
| 640 B frame (Phase 4 shape) | 2,563 (2.50%) | 100% | 100% | 100% |
| Clean covers flagged (of 29) | | 0 | 0 | 1 |

Plaintext payloads give the same picture (within a few percent at every size).

**Findings:**

1. **The p→q direction gives SOS away.** In English a *q* is almost always followed by *u*. Clean test covers have a median of 0% lone q's; a 16-byte payload creates about 14 of them. That single feature separates clean from encoded perfectly.
2. **Large payloads are detectable even without that clue.** At 256 bytes and above, the shift in b/d and p/q balance alone is enough. Phase 4's fixed 640-byte frame changes about 2,560 letters per cover and will be detected regardless of encryption.
3. **Encryption does not hide the channel.** Random (encrypted-like) and plaintext payloads change almost exactly the same number of letters and are equally detectable. Encryption protects *what* is said, not *that* something was hidden.
4. **Synthetic, repetitive covers overstate detectability.** With the strong features removed, a 128-byte payload is detected 100% of the time in the synthetic set but only 39% of the time in real books.
5. **Honest uncertainty.** With only 29 clean test covers, "0 false positives" means a true false-positive rate somewhere between 0% and 11.7% (95% confidence).

Full tables, ablations, learned weights and reproduction commands: `results/phase3_summary.md`. Results files: `results/phase3_*`.
