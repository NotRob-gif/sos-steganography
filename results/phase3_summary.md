# Phase 3: CDP-Detector v0.1 results

**Question.** Can simple statistics tell CDP-encoded text from clean text, and how does that depend on payload size and payload type?

**Short answer.** Yes, easily. On held-out public-domain books, the full detector found every encoded cover, even with a 16-byte payload that changes about 83 letters (0.08% of the text), while flagging none of the 29 clean held-out covers. The main giveaway is the letter **q** without a following **u**, which CDP creates every time it turns a *p* into a *q*. Without the two strongest features, payloads of 64 bytes or less mostly go unnoticed, but anything of 256 bytes or more, including the 640-byte frame planned for Phase 4, is still detected every time from plain letter statistics.

## Setup

| | Gutenberg (main result) | Synthetic (comparison) |
|---|---|---|
| Covers | 120 public-domain book excerpts, 43 books | 100 synthetic, template-based texts |
| Split | by book: 33 train books (91 covers), 10 test books (29 covers) | by file: 75 train, 25 test |
| Median unique-sentence ratio | 1.00 | 0.079 |
| Covers that fit a 640-byte frame | 120 / 120 | 56 / 100 |

Dataset details: `dataset/gutenberg-manifest.csv` and `tools/build_gutenberg_dataset.py`.

**Payloads.** For each cover: plaintext (English-like words) or random bytes (encrypted-like), of 16, 32, 64, 128, 256 and 500 bytes and the cover's full capacity, embedded with `cdp::encodeMessage` (32-bit length header). Plus `frame_640`: 640 random bytes embedded with no header via `cdp::encodeBits`, the exact shape of the Phase 4 encrypted frame. Training covers get one encoding per configuration; test covers get three, each with a different random seed.

**Features.** All seven are computed per text:

- `bd_balance` = b / (b + d)
- `pq_balance` = p / (p + q)
- `q_per_1000`: q's per 1,000 letters
- `q_not_u_rate`: share of q's not followed by u
- `eligible_entropy`: entropy of the b/d/p/q mix
- `unknown_word_rate`: share of words not in the vocabulary built from clean training covers
- `swap_fix_rate`: share of words that are unknown but become known after one b↔d or p↔q swap

Training covers use a vocabulary that leaves out their own book, so that they are in the same position as test covers.

**Model.** Logistic regression with the two classes weighted equally, trained by deterministic gradient descent. The threshold is set so that at most 1% of clean training covers are flagged. Every number below is measured on test covers only.

## Results: full detector (Gutenberg)

Clean test covers: 29, false positives: 0 (**0.0%, 95% CI 0.0–11.7%**).

| Payload | Detected (95% CI) | ROC AUC | Letters changed | % of all characters | % of eligible letters |
|---|---|---|---|---|---|
| plain 16 B | 100% (95.8–100) | 1.000 | 83 | 0.081% | 1.38% |
| plain 64 B | 100% (95.8–100) | 1.000 | 279 | 0.273% | 4.64% |
| plain 256 B | 100% (95.8–100) | 1.000 | 1,058 | 1.032% | 17.55% |
| plain max (749 B avg) | 100% (95.8–100) | 1.000 | 3,053 | 2.978% | 50.65% |
| random 16 B | 100% (95.8–100) | 1.000 | 81 | 0.079% | 1.35% |
| random 64 B | 100% (95.8–100) | 1.000 | 273 | 0.266% | 4.53% |
| random 256 B | 100% (95.8–100) | 1.000 | 1,040 | 1.014% | 17.25% |
| random max (749 B avg) | 100% (95.8–100) | 1.000 | 3,008 | 2.933% | 49.91% |
| **frame 640 B (Phase 4 shape)** | **100% (95.8–100)** | **1.000** | **2,563** | **2.500%** | **42.53%** |

All 15 configurations (including 32, 128 and 500 bytes) are in `phase3_gutenberg_metrics.csv`; every one is detected at 100% with AUC 1.000.

Learned weights (standardized features): `q_not_u_rate` +7.38 dominates; all the others are below ±0.6.

**Why it is so easy.** In ordinary English almost every q is followed by u. In the 29 clean test covers, the median share of q's not followed by u is 0.000 (maximum 0.022, from names). A 16-byte payload turns about 14 p's into q's (9–28 in a sample of 40 covers), which raises that share to 0.04–0.35. On its own, `q_not_u_rate` separates clean from encoded perfectly at every payload size, and so does `swap_fix_rate` (words like "beed" that become "deed" after one swap).

## Ablation: what if the q and swap clues were removed?

These runs train and test the same way, but with some features left out.

| Payload | Full detector | Without `q_not_u_rate`, `swap_fix_rate` | Letter balances + entropy only |
|---|---|---|---|
| 16 B (plain / random) | 100% / 100% | 3.4% / 3.4% | 3.4% / 3.4% |
| 32 B | 100% / 100% | 4.6% / 6.9% | 11.5% / 13.8% |
| 64 B | 100% / 100% | 9.2% / 10.3% | 17.2% / 17.2% |
| 128 B | 100% / 100% | 34.5% / 39.1% | 40.2% / 43.7% |
| 256 B and larger | 100% | 100% | 100% |
| frame 640 B | 100% | 100% | 100% |
| False positives (of 29 clean) | 0 | 0 | 1 |

AUC rises steadily with payload size even where the detection rate is low: without q/swap, 16 B scores 0.63 and 128 B scores 0.96. **Every payload of 256 bytes or more changes enough b/d and p/q letters to stand out from the letter balances alone.**

## Templated text inflates detection

The same experiment on the synthetic covers, which repeat the same sentences:

| Payload | Gutenberg, without q/swap | Synthetic, without q/swap |
|---|---|---|
| 16 B random: AUC | 0.629 | 0.939 |
| 32 B random: AUC | 0.730 | 0.999 |
| 128 B random: detected | 39.1% | 100% |

On repetitive text, a few changed letters move the statistics much more, so measuring a detector on the synthetic set alone would make detection look easier than it is on real prose. With the full detector, both datasets are detected at about 100%.

## Plaintext vs random payloads

There is no meaningful difference. At every size, plaintext and random payloads change almost the same number of letters (for example 83 vs 81 at 16 B) and are detected at the same rates. The detector sees *which letters changed*, and that is set by the payload size and the cover, not by what the payload says. Encrypting the payload (Phase 4) will therefore not make it harder to detect; only a smaller footprint would.

## What this means for CDP

- The current b↔d / p↔q substitution is **not stealthy against even a simple statistical detector**. The p→q direction is especially conspicuous.
- The Phase 4 fixed 640-byte frame changes about 2,560 letters (2.5% of a cover, 43% of its eligible letters) and is expected to be detected 100% of the time. Phase 4 reruns the detector on real encrypted frames.
- "Plausible deniability" from looking like typos does not survive automated analysis; a q without a u is not a typical human typo.

## Limitations of this measurement

- **Only 29 clean test covers.** "0 false positives" is consistent with a true rate anywhere from 0% to 11.7% (95% CI), so the 1% target cannot be confirmed. More clean held-out text would tighten this.
- The vocabulary comes from 33 books of mostly 19th-century prose. Modern text, names, or other languages may behave differently.
- One model is trained on all payload sizes together. A detector tuned for small payloads might do better on them.
- The test covers come from 10 books, so book-level effects are not averaged over many books.

## Reproducing

From the repository root, after building Release x64:

```
x64\Release\CDP-Detector.exe --dataset gutenberg --out results
x64\Release\CDP-Detector.exe --dataset gutenberg --exclude q_not_u_rate,swap_fix_rate --out results
x64\Release\CDP-Detector.exe --dataset gutenberg --exclude q_not_u_rate,q_per_1000,swap_fix_rate,unknown_word_rate --out results
x64\Release\CDP-Detector.exe --dataset synthetic --out results
x64\Release\CDP-Detector.exe --dataset synthetic --exclude q_not_u_rate,swap_fix_rate --out results
```

All runs use the default experiment seed 31415, and two complete passes produced byte-identical files. To score any text file with the trained model:

```
x64\Release\CDP-Detector.exe --score some_text.txt --model results\phase3_gutenberg_model.txt
```
