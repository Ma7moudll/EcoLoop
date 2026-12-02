# Backend Fake-Data Cleanup — Report (2026-12-02)

Instruction (Mahmoud): "clean the backend of any fake data." Scope audited:
`backend/`, `ai-service/`, `scripts/`, `infra/`, `.env.example`, seed/migration
code. The mobile app was not touched (a redesign runs there in parallel).

## What was FAKE — and removed

### 1. The seeded demo user (the main item)
`backend/app/services/seed.py` could create a well-known account —
`demo@ecoloop.app` / `demo123`, "Demo Student", **45 pre-loaded points** —
whenever `seed_demo_user` was enabled. It was off by default and forbidden in
production, but the capability itself is now gone:

- `seed.py`: demo-user block deleted; `seed()` signature is now `seed(db)`
  and its docstring states it creates configuration only, never accounts.
  The now-unused `User`/`hash_password` imports went with it.
- `backend/app/config.py`: the `seed_demo_user` setting and its
  production-guard check deleted (nothing left to guard).
- `backend/app/main.py`: startup calls `seed(db)`.
- `scripts/dev_up.sh`: `SEED_DEMO_USER=false` env line removed.
- `infra/docker-compose.yml`: `SEED_DEMO_USER: "false"` removed.
- `.env.example`: the `SEED_DEMO_USER` block and the guard-list mention
  removed; the seed comment now states accounts are never seeded.
- `scripts/reset_dev_db.py`: updated to the new `seed(db)` call.

### 2. E2E harnesses depended on the seeded account — now self-sufficient
`scripts/e2e_real_chain.py`, `e2e_rotary_chain.py`, `e2e_hivemq_cloud.py`,
`station_capture_e2e_stack.py` booted the backend with `SEED_DEMO_USER=true`
and logged in as the demo account. They now:

- create their harness account (`e2e@ecoloop.app`) through the **real
  `/auth/register` endpoint** (idempotent: login-first, register if missing)
  via a shared `ensure_harness_user()` helper in `e2e_real_chain.py`;
- the chain scripts' existing SQL points-reset now targets the harness
  account, preserving their idempotency semantics;
- `station_capture_e2e_stack.py` only carried the unused constants + flag —
  both deleted.

### 3. Mac dev database — seeded demo user deleted
On Mahmoud's MacBook (PostgreSQL db `ecoloop`, the dev stack from earlier
today): the seeded row `u-demo / demo@ecoloop.app` (45 pts) was deleted. It
had **zero** dependent rows (waste_events, deposit_sessions, ai_predictions,
auth_tokens, user_challenges, leaderboard_entries, reward_redemptions all 0),
so nothing else was touched. Verified live: `POST /auth/login` with the demo
credentials against the still-running Mac backend now returns **401** (stack
health: all ok).
Also present in that dev DB and deliberately **left untouched** (created by
today's verification runs, not by seed code): `health@recycle.dev`
("Health Probe", 0 pts), `student@ecoloop.app` ("Test Student", 0 pts),
`student2@ecoloop.app` ("Demo Student", 0 pts).

## What was checked and is NOT fake

- **No mock/stub responses** in any backend route or service; no sample
  deposits or fabricated activity anywhere in non-test code.
- `scripts/generate_real_dev_activity.py` — despite the name pattern, it
  fabricates nothing: it registers a real user via the public endpoint and
  drives real images through the real AI → deposit → simulator chain. Kept.
- `backend/app/routers/debug.py` — a byte-identity fingerprint echo, mounted
  only under `DEBUG_IMAGE_HASH=true`; persists nothing, returns no data.
  Kept (verification harness tool, production-forbidden by the config guard).
- `scripts/create_admin.py` — the legitimate operator path for the first
  admin (interactive password prompt, refuses weak passwords). Kept: it is
  how a real deployment gets its first admin now that seeding creates none.
- `scripts/reset_dev_users.py` — a dev-only cleanup tool (refuses to run in
  production). Kept.

## REFERENCE data — kept, listed for Mahmoud's judgment
Seeded by `seed()` because the product cannot function without it; contains
no users and no activity:

| Data | Contents |
|---|---|
| Faculties | Engineering, Physical Therapy, Art & Design |
| Station | `st-001` / ST-001 "EcoLoop Engineering Station" (starts `offline`) |
| Routing policy (points per class) | plastic → pos 1, 5 pts · metal → pos 2, 10 pts · paper → pos 3, 5 pts · other → pos 4, 0 pts |
| Reward catalog (4 items) | Vodafone Cash 10 EGP (100 pts), InstaPay 25 EGP (250 pts), MIX Coffee 20% off (60 pts), Copy Center 30 pages (80 pts) — admins edit/deactivate from the panel; seeding never resurrects deleted rows |
| Leaderboard faculty rows | one per faculty, **0 points**, recomputed from real deposits |
| Operation counter | per-day counter starting at 0 |

Challenges are **not** seeded — they exist only when an admin creates them
via the admin API.

## Flagged, not removed (needs Mahmoud's decision, not a silent edit)
- **Support contact placeholder**: `support@ecoloop.example.edu` lives in the
  mobile app (out of this task's scope) and is already recorded in
  FINAL-HANDOVER as needing his real address. On the backend side, the mail
  default `SMTP_FROM=noreply@ecoloop.local` is an env-overridable default,
  not presented as a real address.
- **ai-service `DevelopmentClassifier`** (`AI_SERVICE_CLASSIFIER=development`):
  a deterministic color-heuristic stand-in, honestly labeled on the wire
  (`model: "development"` → backend reports `source: "demo"`). Production
  default is `real` and the dev stack runs `real`. It was left in place
  because the ai-service test suite uses it as a fixture — removing it is a
  separate decision for Mahmoud.
- **CO₂ factor**: `ImpactService.CO2_PER_KG` is a documented placeholder
  constant (noted in code and in `admin.py`) — a calculation parameter, not
  data; left as-is for Mahmoud to set from a real source.

## Test-suite changes (honest, no weakened assertions)
- `backend/tests/conftest.py`: no longer sets `SEED_DEMO_USER` and no longer
  asks production seed code for a user. The fixture constructs its own test
  account directly (same email/password/45 pts the suite always used) after
  calling the config-only `seed(db)`. Every test assertion is unchanged.
- `backend/tests/test_hardening_config.py`: the production-guard test dropped
  the `seed_demo_user` case (the setting no longer exists — a stronger state
  than guarding it) and now asserts both remaining dev-only flags
  (`DEBUG`, `DEBUG_IMAGE_HASH`) are rejected. All other assertions unchanged.

## Verification
- Backend suite: **188 passed / 12 skipped** — identical to the pre-cleanup
  known state.
- Grep sweep over non-test code (`backend`, `ai-service`, `scripts`,
  `infra`, `.env.example`): **zero** matches for `demo@ecoloop`, `demo123`,
  `SEED_DEMO`, `seed_demo_user`. (Remaining hits are inside `backend/tests/`
  fixtures and the historical audit docs; `docs/DEMO_AUDIT.md` gained an
  update note pointing here.)
- Live boot proof (fresh SQLite DB, with `SEED_DEMO_USER=true` in the
  environment to prove the flag is now inert): after startup the users table
  was empty and reference config present (3 faculties, 4 rewards, 1 station,
  4 routing policies); demo login → **401**; registering a brand-new user →
  **201**; that user logging in → **200** (and is the DB's only user, 0 pts).
- Mac dev stack: demo login → **401** after the row deletion (above).
- All edited Python files compile; `dev_up.sh` passes `bash -n`. The E2E
  chain scripts were updated consistently but not re-run end-to-end (they
  need the full broker/AI/simulator stack); their registration flow mirrors
  the one proven in the boot test.
