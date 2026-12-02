# EcoLoop / SCWT Disc — Final Handover (2026-12-02)

Everything below is verified by a run, a compile, or a screenshot — limitations are stated, not hidden.
Branch: `complete-ecoloop` on Ma7moudll/EcoLoop, head `37de6d4` (pushed, remote-verified).
Build target decided by Mahmoud: **the SCWT rotary DISC** (not the carriage, not the EcoLoop chute).
Architecture decided by Mahmoud: **ESP32 only; AI runs locally on the laptop. No Raspberry Pi.**

## 1. Platform (EcoLoop repo) — complete
- Backend 188 passed / 12 skipped; hardware-simulator 35/35; AI service 85 passed / 1 skipped / 1 known failure (see §6).
- AI model retrained on TrashNet (dataset sha pinned): 4.32 MB, accuracy 87.13%, Macro-F1 86.7%, ~19–21 ms on this VM. Original report: 87.72% / 87.3% / ~38 ms — small seed deviation, reported plainly. Model is gitignored by design: it lives on the VM and on the Mac clone, NOT in git.
- Full chain E2E 11/11 against real Mosquitto + PostgreSQL + real AI (a deleted E2E script was found and restored).
- EcoLoop chute firmware (firmware/rotary-v2): deep review found 8 defects, 6 release-blocking (WiFi never joined, MQTT username literally "station-", stepper speeds in wrong units, homing never completed, beam/HX711 pin conflict, weight baseline after the drop) — all fixed, recompiled (Flash 76.7%), pushed in `ba1f678`. Full record: FINAL-REVIEW.md.

## 2. Mobile app — complete, and proven on Mahmoud's own Mac
- Ran on his MacBook Air emulator (`npt`, Pixel 6 / Android 34): real login against the backend running on his Mac, home screen showing live data (seeded demo account, 45 pts). Screenshots: mac-run/login-screen.png, mac-run/home-screen.png. The full dev stack was left running on his Mac with the app open.
- His Flutter 3.32.2: `flutter analyze` — no issues at all; `flutter test` — 47/47. (The VM's newer Flutter 3.50.1 shows 41 info-level deprecations and needed 3 small layout fixes, committed as `20a3277`.)
- **No fake data in the app** — verified by audit: no demo runtime, no hardcoded stats or names; every value comes from the API, and load failures show honest error states (a guard test enforces this).
- UI/UX polish pass (`b28e016`, report: UI-UX-REPORT.md): fixed the home screen silently showing cached points as live on failure and failures masquerading as empty states → real error states with retry; skeleton loading, pull-to-refresh, guided empty states, deposit-success haptics, logout confirmation, contrast/touch-target fixes. Tests still 47/47 with zero test files changed.

## 3. SCWT disc station — software complete, hardware not yet built
- Firmware `firmware/disc-v1` (`b40b5a1`): compiles SUCCESS (RAM 16.0%, Flash 78.5%). Implements the design docs' nine-step sort sequence, pose table θ_dep(k) = 45−90k (Metal 45°, Wood 315°, Plastic 225°, Paper 135°), universal drop at 0°, HOME at 90°, 8000 steps/rev at the disc, trapezoid profile, all 16 documented fault codes (+ ESTOP), fill gating, jam recovery, maintenance serial mode. Pose table proven by a host-side check that parses the shipped constants.
- Docs: `docs/disc-v1.md` — pin map, MQTT contract, assembly-day calibration list.
- **Laptop classify bridge** `station-bridge/` (`37de6d4`): the ESP32 publishes `classify_request`; the bridge (on the laptop) captures a frame (camera or file source), asks the ai-service, and replies `classify_result`. Verified live: plastic @ 0.9983 confidence in 72–89 ms (firmware deadline 5 s). Failure paths are honest: no frame / AI unreachable → hold; blank frame → class null → station holds. Never fabricates a class.
- Flagged prototype compromise, in code and docs: the laptop model's classes are plastic/metal/paper/**other** — "other" routes to the Wood sector (k1) until a wood-capable model exists.

## 4. SCWT competition folder (Desktop) — organized
- Backup zip on the Desktop first; 18 contradictions found, 40+ fixes across 13 files (worst: financial workbook computed $43.5/mo and ~1.1-month break-even from 13 broken formulas → repaired to the documented intent: $63.5/mo, 13.38-month break-even). INDEX.md added. Report: ORGANIZATION-REPORT.md in the folder.

## 5. What remains — physical build only (plus operator items)
1. Build the disc station hardware; firmware constants marked [PRE]/[ASSIGNMENT] (TB6600 DIP 8 microsteps + current, jam current 2.2 A, solenoid pulse 500 ms, bin depth 400 mm, sensor addresses/polarities, Hall-at-90° alignment, direction flag) must be measured/confirmed on the bench — listed in docs/disc-v1.md.
2. Not yet verified anywhere: a real camera frame through the bridge (no camera on the VM), and the physical ESP32 (no hardware exists yet).
3. Operator actions: real support email (placeholder support@ecoloop.example.edu), HiveMQ credential rotation + production secrets.

## 6. Decisions still open for Mahmoud
- AI open-set margin: retrained model scores uniform noise 0.8045 vs the test's 0.80 limit (1 failing test, untouched). Accept + document / recalibrate the confidence gate / retrain with another seed.
- SCWT folder D1–D6 (from ORGANIZATION-REPORT.md): re-export 3 PDFs from fixed HTML before printing; docs/09 radius 0.31 m vs Ø640 design; PSU "24V 10A" vs LRS-100-24 (~4.5 A); legacy Smart Bin render scripts; "Team NEXUS" branding in 5 deliverables vs the audit's own-team-name rule.
- Also noted in docs/disc-v1.md: the documents' ≤1.2 s indexing budget is unreachable with their own motion profile (≈1.61 s for 180°).

## Commit map (complete-ecoloop)
`0e6096d` completion · `20a3277` mobile layout fixes · `ba1f678` chute firmware fixes · `b40b5a1` disc firmware · `b28e016` UI/UX polish · `37de6d4` classify bridge.
