# Admin Dashboard — Detect / Predict / Analysis (2026-12-02)

A new operator dashboard in `admin-dashboard/` (static HTML/CSS/JS, no build
step, Chart.js via CDN), backed by new admin analytics endpoints. Everything
on it is a live aggregate or a real model output — no mock or sample data
anywhere; empty states return and render honest zeros.

## 1. Audit — what already existed vs what was added

**Already existed (reused, untouched):**
- Admin auth: router-level `require_admin` (401 anonymous / 403 non-admin) on
  all of `/api/v1/admin/*`; first-admin bootstrap `scripts/create_admin.py`.
- Admin API: station/user/challenge/reward management, `GET /admin/overview`
  (KPIs), `GET /admin/analytics` (period series + by-station + by-type),
  `GET /admin/faculties` (faculty aggregates), `GET /admin/stations`,
  `GET /admin/deposits`, `GET /admin/users`.
- An inert single-page console served by the backend at `/admin/ui` (kept as
  is; the new dashboard is the richer standalone operator tool).
- AI service: `POST /predict` (multipart `image`) → `{predicted_class,
  confidence, model, elapsed_ms}`; the input-quality gate rejects bad frames
  with 422 `{code, detail}` before classification; `GET /health` reports the
  classifier mode. CO₂ uses the documented placeholder factor
  `ImpactService.CO2_PER_KG = 0.5`.

**Added — backend (`backend/app/routers/admin_analytics.py`, mounted in
`main.py`), all under the same `require_admin` gate:**
- `GET /admin/analytics/overview` — users/students/admins, confirmed
  deposits (+today), points issued, recycled kg, CO₂ kg, station counts.
- `GET /admin/analytics/deposits-timeseries?days=30&material=` — one
  zero-filled row per day (deposits, kg, points), optional material filter.
- `GET /admin/analytics/materials` — per-material deposits, kg, points,
  share % (all four classes, real zeros included).
- `GET /admin/analytics/faculties` — delegates to the existing faculty
  aggregates (single source of truth).
- `GET /admin/analytics/stations` — status, bin state, live registry state,
  per-station deposit/kg totals.
- `GET /admin/analytics/top-users?limit=` — users ranked by stored points
  with their confirmed-deposit count and kg.

Aggregates read confirmed `waste_events` (the authoritative deposit record)
plus `users`/`stations`; bucketing is done in Python so the endpoints behave
identically on PostgreSQL and SQLite.

**Added — ai-service (two minimal enablers, flagged deliberately):**
- `probabilities`: the real classifier already computes the full per-class
  probability vector and discarded all but the argmax. `ClassificationResult`
  now carries it and `/predict` returns it (the Predict page's breakdown is
  the model's own output; a test proves the keys are exactly the four
  classes, the vector sums to 1, and its argmax equals the reported class).
  The development classifier computes no distribution, so it omits the key
  rather than fabricating one — the page says so when that happens.
- CORS middleware on the ai-service: the browser dashboard calls `/predict`
  cross-origin. The service is unauthenticated LAN-trusted by design; CORS
  lifts only the browser same-origin block.

**Fill levels — stated plainly:** station hardware reports a *binary*
full-bin sensor; the backend stores no percentage fill telemetry. The
stations endpoint therefore exposes the real binary state
(`bin_full` / `fill_status: full|not_full`) instead of an invented gauge.

## 2. The dashboard (`admin-dashboard/`)

- **Login** — real admin JWT from `POST /auth/login` + role check via
  `/auth/me`; token kept in `sessionStorage` only.
- **Overview** — KPI cards + deposits/day line chart + material doughnut,
  all from the new analytics endpoints.
- **Detect** — live camera (`getUserMedia`) with capture, file fallback;
  shows class, confidence, gate verdict (accepted / rejected with the gate
  code), and a classifier-source badge that distinguishes the trained model
  from the development classifier.
- **Predict** — drag/drop or picker upload with preview; top class,
  confidence, full per-class probability bars, server inference latency and
  browser round-trip time.
- **Analysis** — deposits timeseries with material filter + window selector,
  per-faculty points comparison, per-station deposits chart, stations
  status/bin table, top-users table. Every view has an honest empty state.
- Run: serve the folder (`python3 -m http.server 8090`) with the stack up;
  URLs configurable in `config.js`. Full instructions in
  `admin-dashboard/README.md`.

## 3. Verification (real runs on this VM)

Stack: ai-service with the **real ONNX model** (`classifier: "real"`),
backend, broker. Two environment substitutions on this VM, stated plainly:
PostgreSQL/Mosquitto packages could not be installed here (apt cannot
locate them through the proxy — the same wall hit before), so the database
was a SQLite file (the backend's established dev/test pattern; all new SQL
is portable) and the broker was the venv's **amqtt** on :1884 (the same
substitution the station-bridge verification used). The backend was also
started with a sanitized `no_proxy` because this host's default value
crashes the backend's httpx client (known host quirk, previously fixed the
same way in the simulator). Final `/health`: **db ok, mqtt ok, ai ok**.

Admin created via `scripts/create_admin.py` (admin@ecoloop.app).

**Data production — pipeline only, no hand-inserted rows:** two students
registered through the public API (Aisha/Engineering, Omar/Physical
Therapy); four deposits driven through the real flow — backend
`/ai/predict` on `ai-service/tests/fixtures/high_conf_plastic.png` (real
model: **plastic @ 0.9983** every time) → deposit session → station callback
confirmation with station-reported weights 18.4 / 22.0 / 15.2 g (Aisha) and
20.0 g (Omar).

**Cross-check — API responses vs dashboard screens (exact match):**
overview: users 3, deposits 4, today 4, points 20, recycled 0.08 kg,
CO₂ 0.04 kg, stations online 0/1. Materials: plastic 4 deposits / 20 points /
100%. Top users: Aisha 15 pts, 3 deposits, 0.056 kg; Omar 5 pts, 1 deposit,
0.02 kg. Stations: ST-001, 4 deposits, 0.076 kg, not full. Predict screen:
Plastic 99.8%, probabilities Plastic 99.8 / Metal 0.1 / Other 0.1 /
Paper 0.0 (sum 100.0), source badge "trained model (real)", latency shown.
Detect (file fallback; no camera on this VM): Plastic 99.8%, gate accepted.

**Screenshot inventory** (`admin-dashboard/screenshots/`): `login.png`,
`overview.png`, `predict.png`, `analysis.png`, `detect.png` — captured with
Playwright/Chromium driving the real dashboard against the live stack. One
transport caveat: the sandbox proxy refuses Chromium's CONNECT tunnel to
the Chart.js CDN (curl reaches it fine), so the screenshot browser
fulfilled that exact CDN URL with bytes curl fetched from the same URL;
the dashboard code itself loads Chart.js from the CDN, and its no-CDN
fallback note was also exercised in an earlier capture.

## 4. Tests

- Backend: **212 passed** (`pytest tests --ignore=tests/integration`) =
  188 baseline + **24 new** in `backend/tests/test_admin_analytics.py`.
  The new tests assert exact outcomes in the repo's positive style: 401 for
  anonymous and 403 for an authenticated student on every endpoint
  (parametrized), exact zero aggregates on an empty database, and exact
  aggregates after one real confirmed deposit (5 points / 18.4 g plastic),
  including a material-filter separation check. Mutation proof: removing
  the router's `require_admin` dependency makes all 12 access tests fail.
  (The integration folder was not re-run; it needs a live authenticated
  broker harness.)
- Ai-service: **86 passed / 1 skipped / 1 failed** vs baseline 85/1/1 —
  the +1 is the new probabilities test; the single failure is the known,
  pre-existing open-set noise test (`test_uniform_noise_stays_below_high_
  threshold`, the retrained model scores 0.8045 vs the 0.80 limit) — that
  decision is still Mahmoud's and the test was not touched.
