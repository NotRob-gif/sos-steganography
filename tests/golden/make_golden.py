"""
Generate tests/golden_vectors.inc for CDP-Tests.

This is an INDEPENDENT reference implementation of CDP algorithm v2,
written in Python from the published definitions, not translated from
the C++ output. The C++ tests check that cdp_core.cpp produces exactly
the same numbers. If both implementations agree, the algorithm is
defined by its description, not by one compiler's behaviour.

Run from the repository root:

    python tests/golden/make_golden.py

It rewrites tests/golden_vectors.inc. Commit both files together.
"""

import pathlib
import sys

MASK64 = (1 << 64) - 1


# ------------------------------------------------------------------
# MT19937-64 (Matsumoto & Nishimura, 2004), as specified for
# std::mt19937_64 in the C++ standard [rand.predef].
# ------------------------------------------------------------------
class MT19937_64:
    NN, MM = 312, 156
    MATRIX_A = 0xB5026F5AA96619E9
    UPPER, LOWER = 0xFFFFFFFF80000000, 0x7FFFFFFF

    def __init__(self, seed):
        self.mt = [0] * self.NN
        self.mt[0] = seed & MASK64
        for i in range(1, self.NN):
            prev = self.mt[i - 1]
            self.mt[i] = (6364136223846793005 * (prev ^ (prev >> 62)) + i) & MASK64
        self.index = self.NN

    def __call__(self):
        if self.index >= self.NN:
            for i in range(self.NN):
                x = (self.mt[i] & self.UPPER) | (self.mt[(i + 1) % self.NN] & self.LOWER)
                xa = x >> 1
                if x & 1:
                    xa ^= self.MATRIX_A
                self.mt[i] = self.mt[(i + self.MM) % self.NN] ^ xa
            self.index = 0
        x = self.mt[self.index]
        self.index += 1
        x ^= (x >> 29) & 0x5555555555555555
        x ^= (x << 17) & 0x71D67FFFEDA60000
        x ^= (x << 37) & 0xFFF7EEE000000000
        x ^= x >> 43
        return x & MASK64


# C++ standard conformance requirement: the 10000th consecutive
# invocation of a default-constructed mt19937_64 returns this value.
_check = MT19937_64(5489)
for _ in range(9999):
    _check()
assert _check() == 9981545732273789042, "MT19937-64 reference is wrong"


# ------------------------------------------------------------------
# CDP v2 definitions
# ------------------------------------------------------------------
REDRAWS = {"count": 0}


def uniform_below(rng, n):
    if n == 0:
        raise ValueError("n must be at least 1")
    threshold = (2**64 - n) % n          # == (0 - n) % n in uint64
    while True:
        x = rng()
        if x >= threshold:
            return x % n
        REDRAWS["count"] += 1


def fisher_yates(items, rng):
    for i in range(len(items) - 1, 0, -1):
        j = uniform_below(rng, i + 1)
        items[i], items[j] = items[j], items[i]


def splitmix64(value):
    z = (value + 0x9E3779B97F4A7C15) & MASK64
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
    return z ^ (z >> 31)


def round_km(distance):
    # std::llround rounds halves AWAY from zero (Python's round()
    # would round halves to even, so it is not used here).
    import math
    return int(math.floor(distance + 0.5)) if distance >= 0 else -int(math.floor(-distance + 0.5))


DOMAIN = int.from_bytes(b"CDP-v2-s", "big")


def derive_seed(d1, d2, message_num):
    seed = splitmix64((message_num ^ DOMAIN) & MASK64)
    seed = splitmix64(round_km(d2) ^ seed)
    seed = splitmix64(round_km(d1) ^ seed)
    return seed


ELIGIBLE = set(b"bdpqBDPQ")


def message_to_bits(message):
    bits = [(len(message) >> b) & 1 for b in range(31, -1, -1)]
    for byte in message:
        bits += [(byte >> b) & 1 for b in range(7, -1, -1)]
    return bits


def write_bit(ch, bit):
    upper = 65 <= ch <= 90
    lower = ch | 0x20
    if lower in b"bd":
        out = ord("d") if bit else ord("b")
    else:
        out = ord("q") if bit else ord("p")
    return out & ~0x20 if upper else out


def encode(cover, message, seed):
    positions = [i for i, c in enumerate(cover) if c in ELIGIBLE]
    bits = message_to_bits(message)
    assert len(bits) <= len(positions), "golden cover too small"
    fisher_yates(positions, MT19937_64(seed))
    out = bytearray(cover)
    for bit, pos in zip(bits, positions):
        out[pos] = write_bit(out[pos], bit)
    return bytes(out)


# ------------------------------------------------------------------
# Vectors
# ------------------------------------------------------------------
UNIFORM_SEED = 12345
UNIFORM_DRAWS = 8
UNIFORM_NS = [
    1, 2, 3, 4, 7, 52, 1024,
    2**32, 2**40, 2**63,
    2**64 - 1,
    2**63 + 1,          # threshold = 2^63 - 1: about half of draws are redrawn
]
SHUFFLE_SEEDS = [1, 2, 2565363011890479196]
SPLITMIX_INPUTS = [0, 1, 0xDEADBEEF, MASK64]
ROUND_CASES = [
    (266934430.698832, 266934431),
    (913875674.782251, 913875675),
    (1000.4999, 1000),
    (2000.5, 2001),          # half rounds away from zero
    (0.49, 0),
]
# Phase 1 example: Mars / Jupiter barycenters on 2026 SEP 12 12:00:00 UTC.
SEED_CASES = [
    (266934430.698832, 913875674.782251, 1),
    (266934430.698832, 913875674.782251, 2),
    (913875674.782251, 266934430.698832, 2),      # planets swapped
    (1410683796.1335185, 100041878.12546474, 2185330413),
    (2882594851.6896648, 53419441.11171933, 0),
]
ENCODE_MESSAGE = b"Hidden in plain sight."


def c_string(data):
    """Turn bytes into C++ string-literal lines (one per text line)."""
    out = []
    line = ""
    for byte in data:
        if byte == 0x0A:
            out.append('"' + line + '\\n"')
            line = ""
        elif byte == 0x22:
            line += '\\"'
        elif byte == 0x5C:
            line += "\\\\"
        elif 0x20 <= byte < 0x7F:
            line += chr(byte)
        else:
            line += "\\x%02X" % byte + '""'
    if line:
        out.append('"' + line + '"')
    return "\n    ".join(out)


def main():
    repo = pathlib.Path(__file__).resolve().parents[2]
    cover = (repo / "tests" / "golden" / "cover_small.txt").read_bytes()
    assert b"\r" not in cover, "cover_small.txt must use LF line endings"

    lines = []
    w = lines.append
    w("// GENERATED by tests/golden/make_golden.py - do not edit by hand.")
    w("// Independent Python reference values for CDP algorithm v2.")
    w("#pragma once")
    w("#include <cstdint>")
    w("")
    w("namespace golden")
    w("{")

    rng = MT19937_64(5489)
    first = [rng() for _ in range(20)]
    w("    // First 20 outputs of std::mt19937_64 with the default seed 5489.")
    w("    const std::uint64_t MT64_DEFAULT_FIRST20[20] = {")
    for v in first:
        w(f"        {v}ULL,")
    w("    };")
    w("")

    w(f"    // uniformBelow: seed {UNIFORM_SEED}, {UNIFORM_DRAWS} draws for each n (fresh generator per n).")
    w(f"    const std::uint64_t UNIFORM_SEED = {UNIFORM_SEED}ULL;")
    w(f"    const int UNIFORM_DRAWS = {UNIFORM_DRAWS};")
    w(f"    const int UNIFORM_CASES = {len(UNIFORM_NS)};")
    w("    const std::uint64_t UNIFORM_N[] = {")
    for n in UNIFORM_NS:
        w(f"        {n}ULL,")
    w("    };")
    w(f"    const std::uint64_t UNIFORM_EXPECTED[][{UNIFORM_DRAWS}] = {{")
    redraws_by_n = {}
    for n in UNIFORM_NS:
        before = REDRAWS["count"]
        r = MT19937_64(UNIFORM_SEED)
        vals = [uniform_below(r, n) for _ in range(UNIFORM_DRAWS)]
        redraws_by_n[n] = REDRAWS["count"] - before
        w("        { " + ", ".join(f"{v}ULL" for v in vals) + " },")
    w("    };")
    assert redraws_by_n[2**63 + 1] > 0, "redraw path not exercised"
    assert all(redraws_by_n[n] == 0 for n in UNIFORM_NS if n & (n - 1) == 0), "powers of two must never redraw"
    w(f"    // Redraws performed by the reference for n = 2^63 + 1: {redraws_by_n[2**63 + 1]}")
    w("")

    w("    // Fisher-Yates shuffle of 0..51 for three seeds.")
    w(f"    const int SHUFFLE_CASES = {len(SHUFFLE_SEEDS)};")
    w("    const std::uint64_t SHUFFLE_SEED[] = {")
    for s in SHUFFLE_SEEDS:
        w(f"        {s}ULL,")
    w("    };")
    w("    const int SHUFFLE_EXPECTED[][52] = {")
    for s in SHUFFLE_SEEDS:
        deck = list(range(52))
        fisher_yates(deck, MT19937_64(s))
        w("        { " + ", ".join(map(str, deck)) + " },")
    w("    };")
    w("")

    w("    // SplitMix64(input) -> output.")
    w(f"    const int SPLITMIX_CASES = {len(SPLITMIX_INPUTS)};")
    w("    const std::uint64_t SPLITMIX[][2] = {")
    for x in SPLITMIX_INPUTS:
        w(f"        {{ {x}ULL, {splitmix64(x)}ULL }},")
    w("    };")
    w("")

    w("    // roundDistanceKm(distance) -> whole km (halves round away from zero).")
    w(f"    const int ROUND_CASES = {len(ROUND_CASES)};")
    w("    struct RoundCase { double distance; std::int64_t km; };")
    w("    const RoundCase ROUND[] = {")
    for d, km in ROUND_CASES:
        assert round_km(d) == km
        w(f"        {{ {d!r}, {km} }},")
    w("    };")
    w("")

    w("    // deriveCelestialSeed(distance1, distance2, messageNum) -> seed.")
    w(f"    const int SEED_CASES = {len(SEED_CASES)};")
    w("    struct SeedCase { double distance1; double distance2; std::uint64_t messageNum; std::uint64_t seed; };")
    w("    const SeedCase SEEDS[] = {")
    for d1, d2, m in SEED_CASES:
        w(f"        {{ {d1!r}, {d2!r}, {m}ULL, {derive_seed(d1, d2, m)}ULL }},")
    w("    };")
    w("")

    seed = derive_seed(266934430.698832, 913875674.782251, 2)
    encoded = encode(cover, ENCODE_MESSAGE, seed)
    w("    // Full encode of tests/golden/cover_small.txt.")
    w(f"    const std::uint64_t ENCODE_SEED = {seed}ULL;")
    w(f"    const char* const ENCODE_MESSAGE = {c_string(ENCODE_MESSAGE)};")
    w(f"    const char* const COVER_SMALL =\n    {c_string(cover)};")
    w(f"    const char* const COVER_SMALL_ENCODED =\n    {c_string(encoded)};")
    w("}")
    w("")

    out = repo / "tests" / "golden_vectors.inc"
    out.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    eligible = sum(1 for c in cover if c in ELIGIBLE)
    changed = sum(1 for a, b in zip(cover, encoded) if a != b)
    print(f"wrote {out.relative_to(repo)}")
    print(f"cover_small: {len(cover)} bytes, {eligible} eligible, message needs {32 + 8 * len(ENCODE_MESSAGE)} bits, {changed} letters changed")
    print(f"Phase 1 example seed (messageNum 2): {seed}")


if __name__ == "__main__":
    sys.exit(main())
