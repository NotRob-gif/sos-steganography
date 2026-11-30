"""
Recompute every celestial seed in a Phase 2 experiments CSV.

Uses the independent Python reference of algorithm v2
(tests/golden/make_golden.py), not the C++ code, so it checks that
the published results follow the documented algorithm.

For each row it checks:
  1. distance_N_km_rounded == round(distance_N_km) to whole km
  2. celestial_seed == v2 seed from (distance_1_km, distance_2_km, message_number)

usage (from the repository root):
    python tools/verify_phase2_seeds.py results/phase2_v2_experiments.csv
"""

import csv
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tests" / "golden"))
from make_golden import derive_seed, round_km  # noqa: E402


def main(path):
    rows = list(csv.DictReader(open(path, newline="")))
    bad = 0

    for row in rows:
        d1 = float(row["distance_1_km"])
        d2 = float(row["distance_2_km"])

        ok = (
            round_km(d1) == int(row["distance_1_km_rounded"])
            and round_km(d2) == int(row["distance_2_km_rounded"])
            and derive_seed(d1, d2, int(row["message_number"])) == int(row["celestial_seed"])
        )

        if not ok:
            bad += 1
            print("MISMATCH in run", row["run_number"])

    print(f"{len(rows) - bad} / {len(rows)} seeds recomputed exactly from the CSV")
    return 0 if bad == 0 and rows else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
