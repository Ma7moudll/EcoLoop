#!/usr/bin/env python3
"""Host-side check for the disc-v1 pose table.

Parses the ACTUAL constants out of firmware/disc-v1/include/config.h and
the thetaDep formula shape out of src/pose_map.cpp, recomputes the pose
table + shortest-path deposit->drop travel, and compares against the
canonical table in SCWT docs/06 section 2:

    k=0 Metal   dep  45 deg, travel 45 deg
    k=1 Wood    dep 315 deg, travel 45 deg
    k=2 Plastic dep 225 deg, travel 135 deg
    k=3 Paper   dep 135 deg, travel 135 deg
    drop = 0 deg for all k, HOME = 90 deg, 8000 steps/rev at the disc.

WHAT THIS PROVES: the constants/formula written in the firmware source
reproduce the documented table. WHAT IT DOES NOT PROVE: that the physical
disc moves correctly (that needs the prototype: encoder, Hall index and
DIP switches on real hardware).

Run: python3 firmware/disc-v1/host_check.py   (exit 0 = match)
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONFIG = (HERE / "include" / "config.h").read_text()
POSEMAP = (HERE / "src" / "pose_map.cpp").read_text()

EXPECTED = {  # docs/06 section 2: k -> (theta_dep, travel dep->drop)
    0: (45.0, 45.0),
    1: (315.0, 45.0),
    2: (225.0, 135.0),
    3: (135.0, 135.0),
}
EXPECTED_DROP = 0.0
EXPECTED_HOME = 90.0
EXPECTED_STEPS_REV = 8000.0


def const(name):
    m = re.search(rf"{name}\s*=\s*([0-9.]+)f?\s*;", CONFIG)
    if not m:
        raise SystemExit(f"FAIL: constant {name} not found in config.h")
    return float(m.group(1))


def norm360(a):
    return a % 360.0


def shortest_delta(cur, tgt):
    d = norm360(tgt - cur)
    return d - 360.0 if d > 180.0 else d


def main():
    # The formula in pose_map.cpp must be thetaDep = norm360(base - step*k).
    if not re.search(r"norm360\(depBaseDeg_ - depStepDeg_", POSEMAP):
        print("FAIL: pose_map.cpp thetaDep formula is not norm360(base - step*k)")
        return 1

    base = const("POSE_DEP_BASE_DEG")
    step = const("POSE_DEP_STEP_DEG")
    drop = const("POSE_DROP_DEG")
    home = const("POSE_HOME_DEG")
    steps_rev = (const("MOTOR_STEPS_REV") * const("MICROSTEPPING")
                 * const("GEAR_RATIO"))

    failures = []
    print(f"{'k':>2} {'dep(code)':>10} {'dep(doc)':>9} "
          f"{'travel(code)':>13} {'travel(doc)':>12}")
    for k, (dep_doc, travel_doc) in EXPECTED.items():
        dep = norm360(base - step * k)
        travel = abs(shortest_delta(dep, drop))
        print(f"{k:>2} {dep:>10.1f} {dep_doc:>9.1f} "
              f"{travel:>13.1f} {travel_doc:>12.1f}")
        if dep != dep_doc:
            failures.append(f"k={k}: dep {dep} != doc {dep_doc}")
        if travel != travel_doc:
            failures.append(f"k={k}: travel {travel} != doc {travel_doc}")
    if drop != EXPECTED_DROP:
        failures.append(f"drop {drop} != doc {EXPECTED_DROP}")
    if home != EXPECTED_HOME:
        failures.append(f"home {home} != doc {EXPECTED_HOME}")
    if steps_rev != EXPECTED_STEPS_REV:
        failures.append(f"steps/rev {steps_rev} != doc {EXPECTED_STEPS_REV}")
    print(f"drop={drop} home={home} steps/rev={steps_rev:.0f}")

    if failures:
        for f in failures:
            print("FAIL:", f)
        return 1
    print("PASS: firmware pose table matches docs/06 section 2 exactly.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
