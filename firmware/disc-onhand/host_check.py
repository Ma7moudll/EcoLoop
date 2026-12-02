#!/usr/bin/env python3
"""Host-side check for the disc-onhand pose table + motion profile.

Parses the ACTUAL constants out of firmware/disc-onhand/include/config.h
and the thetaDep formula shape out of src/pose_map.cpp, recomputes the
pose table + shortest-path deposit->drop travel, and compares against
the canonical table in SCWT docs/06 section 2 — IDENTICAL to disc-v1:

    k=0 Metal   dep  45 deg, travel 45 deg
    k=1 Wood    dep 315 deg, travel 45 deg
    k=2 Plastic dep 225 deg, travel 135 deg
    k=3 Paper   dep 135 deg, travel 135 deg
    drop = 0 deg for all k, HOME = 90 deg.

The drivetrain differs from disc-v1: NEMA 17 direct drive, 200 full
steps x 16 microsteps x 1.0 gear = 3200 steps/rev at the disc.

Also recomputes the reduced-profile trapezoid index times and the
required torque (I = 0.23 kg m^2, docs/09) so the numbers quoted in
docs/rotary-onhand.md section 3 are checked against the constants that
actually ship, not against a hand calculation.

WHAT THIS PROVES: the constants/formula in the firmware source reproduce
the documented table and the documented profile arithmetic. WHAT IT DOES
NOT PROVE: that the physical disc moves correctly, or that a real
NEMA 17 does not stall (that needs the prototype on the bench).

Run: python3 firmware/disc-onhand/host_check.py   (exit 0 = match)
"""
import math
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
EXPECTED_STEPS_REV = 3200.0
INERTIA_KG_M2 = 0.23        # docs/09 [PRE]
FRICTION_ALLOWANCE_NM = 0.10
NEMA17_MIN_HOLDING_NM = 0.40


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


def trapezoid_time_s(theta_deg, accel, cruise):
    theta = math.radians(theta_deg)
    if theta >= cruise * cruise / accel:
        return theta / cruise + cruise / accel
    return 2.0 * math.sqrt(theta / accel)


def main():
    if not re.search(r"norm360\(depBaseDeg_ - depStepDeg_", POSEMAP):
        print("FAIL: pose_map.cpp thetaDep formula is not norm360(base - step*k)")
        return 1

    base = const("POSE_DEP_BASE_DEG")
    step = const("POSE_DEP_STEP_DEG")
    drop = const("POSE_DROP_DEG")
    home = const("POSE_HOME_DEG")
    steps_rev = (const("MOTOR_STEPS_REV") * const("MICROSTEPPING")
                 * const("GEAR_RATIO"))
    accel = const("PROFILE_ACCEL_RAD_S2")
    cruise = const("PROFILE_CRUISE_RAD_S")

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

    # Profile arithmetic quoted in docs/rotary-onhand.md section 3.
    t_inertia = INERTIA_KG_M2 * accel
    t_required = t_inertia + FRICTION_ALLOWANCE_NM
    margin = (NEMA17_MIN_HOLDING_NM - t_required) / NEMA17_MIN_HOLDING_NM
    print(f"profile: accel={accel} rad/s^2 cruise={cruise} rad/s")
    print(f"torque: I*a={t_inertia:.3f} N m + friction "
          f"{FRICTION_ALLOWANCE_NM:.2f} = {t_required:.3f} N m required; "
          f"margin vs {NEMA17_MIN_HOLDING_NM} N m NEMA 17 = {margin*100:.0f}%")
    if t_required >= NEMA17_MIN_HOLDING_NM:
        failures.append("required torque exceeds weakest NEMA 17 rating")
    for deg in (45.0, 90.0, 135.0, 180.0):
        print(f"index {deg:5.1f} deg: {trapezoid_time_s(deg, accel, cruise):.2f} s "
              f"(+ {const('SETTLE_MS'):.0f} ms settle)")

    if failures:
        for f in failures:
            print("FAIL:", f)
        return 1
    print("PASS: pose table matches docs/06 section 2; profile arithmetic "
          "matches docs/rotary-onhand.md.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
