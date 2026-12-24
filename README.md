# SOS: Seeded Orthographic Steganography

[![Tests](../../actions/workflows/tests.yml/badge.svg)](../../actions/workflows/tests.yml)

SOS is a C++20 research project that hides data in ordinary text by swapping look-alike letters, then measures how easily that hidden data can be detected. It includes the encoder and decoder, a 500-experiment test harness, and a statistical detector built to break the method.

**The main finding:** the hiding method works reliably, but it is not stealthy. The detector caught every encoded text it was tested on, down to a 16-byte payload that changed 0.08% of the characters.

> SOS is an experiment, not a security product. It does not encrypt anything, and it should not be used to protect real communications.

## Results

| Question | Result |
| --- | --- |
| Does the message come back intact? | 500 of 500 experiments |
| Do the same inputs always give the same output? | 500 of 500 experiments |
| Does an almost-correct seed recover the message? | Never, in 2,499 near-miss attempts with a different seed |
| How much of the cover text changes? | 2.2% on average, at about 56% of capacity |
| Can a detector spot it? | Yes: 1,305 of 1,305 encoded texts, from books the detector never saw |
| Does the detector raise false alarms? | 0 of 29 clean texts (95% confidence interval: 0% to 11.7%) |

The first four rows use 100 synthetic cover texts. The detection rows use excerpts from public-domain books. One further near miss, a one-second change in the date, produced the same seed as the original, so it is counted as a collision instead.

## How it works

Each `b`, `d`, `p`, or `q` in the cover text can carry one bit:

| Bit | Letters |
| --- | --- |
| 0 | `b`, `p` |
| 1 | `d`, `q` |

1. **Find the carriers.** Record the position of every `b`, `d`, `p`, and `q`.
2. **Derive a seed.** Combine two planetary distances, calculated with NASA/JPL's CSPICE toolkit, with a message number. The result is a repeatable 64-bit seed.
3. **Shuffle the positions.** The seed drives a Fisher-Yates shuffle, so the bits are spread across the text instead of sitting in order.
4. **Write the bits.** Swap `b` with `d`, or `p` with `q`, wherever the letter does not already match the bit.
5. **Decode.** The same date, planets, and message number rebuild the seed, the order, and the message.

The planetary data is public, so the seed is **not** a secret key. It is a repeatable input that controls placement.

## What the detector found

- **One letter gives it away.** English almost always follows `q` with `u`. Turning a `p` into a `q` breaks that rule, and this clue alone separates clean text from encoded text.
- **Larger payloads show up anyway.** Without the `q` and spelling clues, payloads of 64 bytes or less mostly go unnoticed. Payloads of 256 bytes or more are still caught every time from letter balance alone.
- **Encryption would not help it hide.** Random bytes, which look like encrypted data, are as easy to detect as plain text. Encryption protects what a message says, not the fact that it exists.
- **Repetitive test data is misleading.** With those same clues removed, a 128-byte payload was detected 100% of the time in the synthetic texts, but only 39% of the time in real books.

The detector is a logistic regression over seven text features. It was trained on 33 books and tested on 10 others. The full tables are in [the Phase 3 report](results/phase3_summary.md).

## Quick start

**Run the tests (Windows, Linux, or macOS).** This needs only CMake and a C++20 compiler:

```
cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Release
cmake --build build-tests --config Release
ctest --test-dir build-tests -C Release --output-on-failure
```

**Run the full project (Windows).** This needs Visual Studio with the C++ workload:

1. Run `setup_dependencies.bat`. It downloads CSPICE and two NASA data files, and checks each one against a pinned SHA-256 hash.
2. Open `CDP-Experiment.slnx` and build it as Release x64.
3. Run the programs from the repository root:

```
x64\Release\CDP-Experiment.exe
x64\Release\CDP-Toolkit.exe --project . --runs 5 --seed 2672600482584227309
x64\Release\CDP-Detector.exe --score some_text.txt --model results\phase3_gutenberg_model.txt
```

Every program accepts `--help`.

## Repository layout

| Path | Contents |
| --- | --- |
| `cdp_core.*` | The algorithm: seed, shuffle, encode, and decode |
| `cdp_celestial.*` | Planetary distances through CSPICE |
| `Main.cpp` | Command-line demo |
| `testing-toolkit/` | The 500-experiment test harness |
| `detector/` | The steganalysis detector |
| `tests/` | Unit tests, checked against an independent Python implementation |
| `dataset/` | 100 synthetic texts and 120 public-domain book excerpts |
| `results/` | Raw data and reports for every experiment |
| `docs/` | [Technical notes](docs/TECHNICAL_NOTES.md) |

SOS was previously named CDP, so the source files and programs still use the `cdp` prefix.

## Reproducibility

- The seed and shuffle use only integer math and code defined in this repository, so every compiler gives the same result. Continuous integration checks this with MSVC, GCC, and Clang.
- All 500 seeds can be recomputed from the published data with `python tools/verify_phase2_seeds.py results/phase2_v2_experiments.csv`.
- An earlier version gave different results on different compilers. The [technical notes](docs/TECHNICAL_NOTES.md#algorithm-versions) explain why and how that was fixed.

## Limitations

- **It is easy to detect.** The swaps create misspellings that people rarely make, so they do not pass as ordinary typos under automated analysis.
- **Capacity is low.** Each carrier letter holds one bit, so a small message needs a long cover text.
- **The payload is not encrypted.** Anyone who knows the method and the inputs can read the message.
- **The clean test set is small.** With 29 clean texts, the true false-alarm rate could be as high as 11.7%.

## Roadmap

- [x] Phase 1: proof of concept
- [x] Phase 2: large-scale testing
- [x] Phase 3: detection and steganalysis
- [ ] Phase 4: authenticated encryption of the payload before embedding
- [ ] Phase 5: post-quantum key exchange (research)

## Acknowledgments

Planetary data comes from the [NASA/JPL NAIF SPICE toolkit](https://naif.jpl.nasa.gov/naif/) and the DE440 ephemeris. The book excerpts come from public-domain works.

Made by Jacob Borton with assistance from Claude.
