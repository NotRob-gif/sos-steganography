# Celestial-Dyslexic Protocol Experiment

The Celestial-Dyslexic Protocol (CDP) is a personal C++ cybersecurity project exploring text-based steganography.

The project uses NASA/JPL SPICE data to calculate planetary distances, derives a deterministic seed from those values, and uses that seed to control where hidden data is placed inside a larger piece of text.

CDP currently uses controlled b/d and p/q substitutions with a deterministic position-shuffling method I call dyslexic jitter.

**Important:** CDP is an experimental steganography project. It is not a replacement for established cryptography, and the planetary inputs are public information rather than secret key material.

## Project Status

### Phase 1 - Proof of Concept

**Status:** Complete

The original C++ proof of concept can:

- calculate real planetary distances using NASA/JPL CSPICE
- derive a deterministic celestial seed
- convert a hidden message into binary
- find eligible b, d, p, and q positions in a cover text
- shuffle those positions using the derived seed
- embed the message through controlled letter substitutions
- recover the hidden message using the same seed
- demonstrate that changing messageNum changes the embedding pattern

### Phase 2 - Batch Testing and Measurement

**Status:** Complete

I built a separate C++ testing toolkit to evaluate CDP across a much larger set of conditions.

The first full Phase 2 evaluation used:

- 100 synthetic cover texts
- 5 runs per cover
- 500 total experiments

Results:

- 500 / 500 correct-seed recovery passes
- 500 / 500 deterministic repeatability passes
- 500 / 500 wrong-seed rejection passes
- approximately 2.2% average modification across the full cover text

After updating the toolkit to support the GitHub dataset path, I ran another 500-experiment verification session. It again completed all 500 experiments successfully.

I then replaced the placement algorithm with a portable version 2 (integer seed derivation and a self-defined shuffle, checked by golden-vector tests) and reran all 500 experiments: again 500 / 500 on every check. See [Algorithm Versions](#algorithm-versions).

### Phase 3 - Detection and Steganalysis

**Status:** Complete (CDP-Detector v0.1)

I built a defensive detector (`detector/`) and a non-templated cover set of 120 public-domain book excerpts (43 books, split into training and test books).

Results on held-out books:

- every encoded cover was detected, even with a 16-byte payload that changes 0.08% of the text
- 0 of 29 clean held-out covers were flagged (95% confidence interval 0–11.7%: too few clean texts to confirm a 1% rate)
- the strongest clue is a **q not followed by u**, which CDP creates whenever it turns *p* into *q*
- without that clue and the dictionary clue, payloads of 64 bytes or less mostly go unnoticed, but payloads of 256 bytes or more, including the planned 640-byte Phase 4 frame, are still detected every time
- plaintext and random (encrypted-like) payloads are equally detectable

See [Phase 3 Results](#phase-3-results) and `results/phase3_summary.md`.

### Phase 4 - Authenticated Encryption

**Status:** Planned

The next security layer will use established authenticated encryption before CDP embedding.

The intended design is:

```
plaintext
    |
    v
authenticated encryption
    |
    v
ciphertext
    |
    v
CDP / dyslexic jitter
    |
    v
carrier text
```

Encryption will be responsible for protecting the contents of the hidden message. CDP will remain the steganographic placement and concealment layer.

AES-256-GCM is one candidate for the authenticated-encryption layer.

### Phase 5 - Optional Post-Quantum Key Establishment

**Status:** Future research

A later phase may evaluate a standardized post-quantum key-establishment method for securely establishing the symmetric encryption key.

This is future work and is not part of the current CDP implementation.

## Quick Start

The repository does not include the third-party CSPICE toolkit or the large SPICE kernel files.

On Windows:

1. Clone or download the repository.
2. Run `setup_dependencies.bat`.
3. Wait for CSPICE and the required SPICE kernels to download.
4. Open `CDP-Experiment.slnx` in Visual Studio.
5. Build the solution using the x64 configuration.
6. Run `CDP-Tests` to check the build, then `CDP-Experiment` (Phase 1) or `CDP-Toolkit` (Phase 2).

The setup script downloads the required CSPICE files and these SPICE kernels, and checks each one against a pinned SHA-256 hash:

- `naif0012.tls`
- `de440.bsp`

These downloaded dependencies are ignored by Git.

From a terminal in the repository root (after building Release x64):

```
x64\Release\CDP-Tests.exe
x64\Release\CDP-Experiment.exe
x64\Release\CDP-Experiment.exe --message-num 5 --compare-with 6
x64\Release\CDP-Toolkit.exe --project . --runs 5 --seed 2672600482584227309
```

Every program accepts `--help`. With no options, `CDP-Experiment` reproduces the original Phase 1 run and `CDP-Toolkit` asks for each setting. Each program exits with code 0 only if every check passed.

## How Phase 1 Works

The basic Phase 1 flow is:

```
NASA/JPL planetary data
        |
        v
CSPICE calculates planetary distances
        |
        v
Two planetary distances are combined
        |
        v
messageNum is mixed into the result
        |
        v
A deterministic seed is created
        |
        v
Eligible text positions are shuffled
        |
        v
The hidden message is converted to bits
        |
        v
Bits are embedded using b/d and p/q substitutions
        |
        v
Encoded carrier text is created
        |
        v
The same inputs reproduce the same position order
        |
        v
The hidden message is recovered
```

The important property is that the same agreed-upon inputs reproduce the same position order.

That makes the placement deterministic, but it does not make the celestial seed a cryptographic secret.

## Why I Used NASA/JPL CSPICE

I wanted the planetary calculations to use real astronomical data instead of placeholder values.

The project uses the C version of the NASA/JPL SPICE Toolkit, CSPICE, with a Visual Studio C++ project.

The main kernel files used are:

- `naif0012.tls` - leap-second information
- `de440.bsp` - planetary ephemeris data

For the original proof-of-concept test, I used:

- MARS BARYCENTER
- JUPITER BARYCENTER

One Phase 1 test produced approximately:

```
Earth to Mars:     266,934,430.70 km
Earth to Jupiter:  913,875,674.78 km
```

## Building the Celestial Seed

The program turns two planetary distances and a message number into a deterministic 64-bit seed.

The current process (algorithm v2):

1. Round each distance to the nearest whole kilometre.
2. Mix messageNum with a fixed domain constant (`"CDP-v2-s"`) using SplitMix64.
3. Mix in the second rounded distance with SplitMix64.
4. Mix in the first rounded distance with SplitMix64.

SplitMix64 is a small, published 64-bit mixing function. It is not cryptography; it only spreads whole numbers into a well-mixed seed in a way every compiler computes identically.

Changing messageNum, either distance, or the order of the planets changes the final seed and therefore changes the shuffled embedding positions.

The original v1 process (ratio × 1,000,000 × distance, reduced modulo 1,000,000,007, XOR messageNum) is described under [Algorithm Versions](#algorithm-versions).

## Security Note

The celestial seed is not a cryptographic key.

Planetary positions are public information and can be reproduced by anyone using the same inputs and ephemeris data.

I treat the celestial portion as an experimental deterministic input and obfuscation mechanism, not as proven cryptographic security.

## The Text Steganography Method

The current experiment uses these substitution pairs:

- b <-> d
- p <-> q

The bit mapping is:

- b = 0
- p = 0
- d = 1
- q = 1

The program scans the cover text and records every position containing one of those four letters.

Those positions become possible locations for hidden bits.

## Dyslexic Jitter

Instead of always embedding bits in the first available eligible positions, CDP uses the celestial seed with C++'s `std::mt19937_64` pseudorandom number generator.

The program then shuffles the eligible-position list with a Fisher-Yates shuffle whose random choices come from `cdp::uniformBelow`, a bias-free rejection-sampling draw on the raw generator output. Both are defined in `cdp_core`, so the shuffled order is the same on every compiler (algorithm v1 used `std::shuffle`, whose exact behaviour differs between standard libraries).

```
Same seed
    |
    v
Same shuffled position order

Different seed
    |
    v
Different shuffled position order
```

I refer to this deterministic position-selection behavior as dyslexic jitter.

## Plausible Deniability as a Design Goal

Dyslexic jitter is not meant to be the encryption layer.

The b/d and p/q substitutions carry hidden bits while the shuffled placement changes where those bits appear from one message to another.

The visible changes can resemble ordinary spelling, transcription, or letter-confusion errors. One design goal is that, if the hidden channel is not recognized or successfully extracted, the altered text may have a plausible non-secret explanation.

This is a design goal, not a proven security guarantee. Phase 3 is intended to test how distinguishable CDP-modified text actually is from normal writing.

The planned security model keeps the responsibilities separate:

- Encryption protects the contents of the hidden message.
- CDP hides and distributes the encrypted payload within the carrier text.
- Dyslexic jitter changes the placement pattern and gives the visible substitutions a possible non-secret explanation.

If the hidden payload is successfully extracted after encryption is added, it should still be ciphertext unless the encryption layer is also compromised.

## Message Format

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

## Phase 1 Results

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

In both versions, both encoded covers recovered the same original hidden message. The committed `encoded_cover_msg1.txt` / `encoded_cover_msg2.txt` are the v2 outputs; the v1 files are available at tag `phase2-v1`.

## Phase 2 Testing Toolkit

The Phase 2 toolkit is stored under:

```
testing-toolkit/
```

It performs automated experiments across different:

- cover texts
- generated hidden messages
- payload lengths
- message numbers
- UTC dates and times
- planet pairs
- calculated planetary distances
- celestial seeds

The current synthetic dataset is stored under:

```
dataset/synthetic-covers/
```

## Validation Checks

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

## 500-Experiment Results

Both runs used 100 synthetic covers × 5 runs = 500 experiments with master seed `2672600482584227309`. The v2 run uses the same master seed, but because the session generator changed too (see [Algorithm Versions](#algorithm-versions)), it draws different messages, dates and planet pairs, so the two runs are comparable in aggregate, not row by row.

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
| Mean runtime per experiment | 12.3 ms* | 2.39 ms |

\* The published v1 run was timed in a different environment. Re-running v1 on the same machine as v2 gives 2.30 ms, so v2's portable shuffle costs about 0.1 ms per experiment.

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

## Algorithm Versions

CDP has two versions of the placement algorithm. Version 2 exists because version 1 was not reproducible across compilers.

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

Tag `phase2-v1` preserves the v1 code exactly as it produced `results/phase2_500_*`.

## Phase 3 Results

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

**What I learned from it:**

1. **The p→q direction gives CDP away.** In English a *q* is almost always followed by *u*. Clean test covers have a median of 0% lone q's; a 16-byte payload creates about 14 of them. That single feature separates clean from encoded perfectly.
2. **Large payloads are detectable even without that clue.** At 256 bytes and above, the shift in b/d and p/q balance alone is enough. Phase 4's fixed 640-byte frame changes about 2,560 letters per cover and will be detected regardless of encryption.
3. **Encryption does not hide the channel.** Random (encrypted-like) and plaintext payloads change almost exactly the same number of letters and are equally detectable. Encryption protects *what* is said, not *that* something was hidden.
4. **Synthetic, repetitive covers overstate detectability.** With the strong features removed, a 128-byte payload is detected 100% of the time in the synthetic set but only 39% of the time in real books.
5. **Honest uncertainty.** With only 29 clean test covers, "0 false positives" means a true false-positive rate somewhere between 0% and 11.7% (95% confidence).

Full tables, ablations, learned weights and reproduction commands: `results/phase3_summary.md`. Results files: `results/phase3_*`.

## Current Research Limitations

**Public Astronomical Data**

Planetary values are reproducible and should not be treated as secret cryptographic material.

**Synthetic Dataset**

The 100-cover Phase 2 dataset is synthetic and highly repetitive (median unique-sentence ratio 0.079). Phase 3 therefore uses 120 public-domain book excerpts as the main dataset, and shows that the synthetic set makes detection look easier than it is.

**Visible Letter Substitutions**

The direct substitutions create spelling errors and letter patterns that ordinary writing rarely contains, especially a *q* without a *u*. Phase 3 measured this: a simple statistical detector finds every encoded cover, even with a 16-byte payload. The substitutions do not provide plausible deniability against automated analysis.

**Limited Carrier Alphabet**

Only four letters currently carry data:

- b
- d
- p
- q

This limits capacity and concentrates the modifications into a small character set.

**Large Cover Requirement**

A relatively small payload requires a much larger carrier text because each eligible character stores only one bit.

**No Payload Encryption Yet**

The current implementation hides and recovers data but does not yet encrypt the payload before embedding.

The celestial seed and dyslexic jitter are not intended to replace encryption.

**Cross-Platform Reproducibility**

Algorithm v2 is designed to give identical results on every compiler, and CDP-Tests checks it against independent golden vectors. Locally it has been verified with MSVC on Windows; GCC and Clang are covered by the GitHub Actions workflow, which runs after a push to `main`. Seeds also depend on the CSPICE version and kernel files, which are pinned by SHA-256.

## What This Project Is Not

CDP is not:

- a replacement for AES or other established cryptography
- a proven secure communication system
- proven undetectable
- proven resistant to professional steganalysis
- a production-ready security product

It is an experimental steganography and testing platform.

If confidentiality is added, the plan is to use established encryption rather than create a custom encryption algorithm.

## Repository Structure

```
.
├── README.md
├── PROGRESS.md
├── .gitignore
├── .gitattributes
├── cdp_core.h
├── cdp_core.cpp
├── cdp_celestial.h
├── cdp_celestial.cpp
├── cdp_cli.h
├── Main.cpp
├── CDP-Experiment.slnx
├── CDP-Experiment.vcxproj
├── CDP-Experiment.vcxproj.filters
├── setup_dependencies.bat
├── setup_dependencies.ps1
├── sample_message.txt
├── cover.txt
├── encoded_cover_msg1.txt
├── encoded_cover_msg2.txt
│
├── testing-toolkit/
│   ├── CDP-Toolkit.vcxproj
│   ├── Main.cpp
│   └── README.md
│
├── tests/
│   ├── CDP-Tests.vcxproj
│   ├── CMakeLists.txt
│   ├── test_main.cpp
│   ├── test_spice.cpp          (CSPICE tests, Visual Studio build only)
│   ├── golden_vectors.inc      (generated)
│   └── golden/
│       ├── make_golden.py      (independent Python reference)
│       └── cover_small.txt
│
├── detector/
│   ├── CDP-Detector.vcxproj
│   ├── Main.cpp                (Phase 3 experiments, --score)
│   ├── cdp_detector.h
│   └── cdp_detector.cpp        (features, logistic regression, metrics)
│
├── tools/
│   ├── verify_phase2_seeds.py
│   └── build_gutenberg_dataset.py
│
├── .github/workflows/
│   └── tests.yml
│
├── results/
│   ├── phase2_500_experiments.csv
│   ├── phase2_500_summary.txt
│   ├── phase2_v2_experiments.csv
│   ├── phase2_v2_summary.txt
│   ├── phase3_summary.md
│   └── phase3_* (metrics, models and test-sample scores)
│
└── dataset/
    ├── synthetic-covers/
    │   └── 100 synthetic cover text files
    ├── gutenberg-covers/
    │   └── 120 public-domain book excerpts
    ├── gutenberg-manifest.csv
    └── gutenberg-candidates.csv
```

The CDP algorithm itself (celestial seed, eligible positions, embedding and extraction) lives in `cdp_core.h` / `cdp_core.cpp`; the CSPICE distance call lives in `cdp_celestial.h` / `cdp_celestial.cpp`. Both the Phase 1 program (`Main.cpp`) and the Phase 2 toolkit (`testing-toolkit/Main.cpp`) use this one shared copy, so the Phase 2 results test the same code that Phase 1 runs.

Generated Phase 2 session folders are intentionally not committed.

The .gitignore excludes toolkit_results/ along with local Visual Studio build files, downloaded CSPICE files, SPICE kernels, and other reproducible output files.

## Building the Project

### Requirements

Current development environment:

- Windows
- Visual Studio
- C++
- NASA/JPL CSPICE Toolkit
- DE440 planetary ephemeris kernel
- NAIF leap-second kernel

### CSPICE Setup

Run:

```
setup_dependencies.bat
```

The script downloads the required 64-bit Windows CSPICE toolkit and places the files under:

```
cspice/include/
cspice/lib/
```

It also downloads:

```
kernels/naif0012.tls
kernels/de440.bsp
```

The Visual Studio project uses relative paths so personal Windows paths are not required.

The project is built using the x64 configuration.

## What I Learned

This project has given me hands-on practice with:

- C++
- file input/output
- external C libraries
- Visual Studio project configuration
- binary representation
- deterministic pseudorandom generation
- vector manipulation
- text processing
- data validation
- CSV output
- automated testing
- negative controls
- experimental design
- debugging
- separating implementation success from security claims

One of the biggest lessons has been that something can be technically interesting and repeatable without automatically being secure.

The testing phase also reinforced that measuring weaknesses is just as important as demonstrating that the program works.

## Next Steps

### Phase 4 - Authenticated Encryption

After the detection baseline is documented, I plan to add an established authenticated-encryption layer before CDP embedding.

A candidate architecture is:

```
plaintext
    |
    v
AES-256-GCM or another established authenticated-encryption scheme
    |
    v
ciphertext
    |
    v
CDP embedding
```

The encryption key will be managed separately from the public celestial inputs.

### Phase 5 - Optional Post-Quantum Key Establishment

A later research phase may evaluate standardized post-quantum key establishment for sharing or establishing the symmetric encryption key.

The goal would be to use established implementations and standards rather than designing a custom post-quantum algorithm.

## Why I Built It

The main reason I built CDP was curiosity.

I wanted to see whether real planetary movement could be turned into a repeatable value and then used to control a text-steganography experiment.

I also wanted a project that would push me beyond basic classroom C++ and force me to work through external libraries, debugging, testing, data collection, and security design decisions.

Phase 1 established that the encode/decode pipeline works.

Phase 2 gave me a larger testing framework and measurable results across 500 experiments.

The next question is no longer only:

Can the program hide and recover a message?

It is also:

How detectable is the current method, under what conditions does it fail, and what can those failures teach me?

That is the direction I want to continue researching.
