# EcoLoop Admin Dashboard

A dependency-light, single-page operator console for EcoLoop: platform
**Overview**, live-camera **Detect**, single-image **Predict**, and deep-dive
**Analysis**. Static HTML/CSS/JS — no build step. The only runtime dependency
is [Chart.js](https://www.chartjs.org/) loaded from a CDN
(`cdn.jsdelivr.net/npm/chart.js@4.4.1`); if the CDN is unreachable the pages
still render their tables and show a note where a chart would be.

Every number and verdict on this dashboard comes live from the backend
analytics API or the AI service. There is no sample data anywhere: empty
states say "No data yet" and show real zeros.

## Pages

| Page | What it does | Data source |
| --- | --- | --- |
| Overview | KPI cards (users, deposits, points issued, kg recycled, CO₂ saved, stations online) + deposits/day chart + material distribution | `GET /admin/analytics/overview`, `/deposits-timeseries`, `/materials` |
| Detect | Live camera via `getUserMedia` with a capture button (file-upload fallback) → detected class, confidence, input-gate verdict, and the classifier source (trained model vs development classifier) | AI service `POST /predict` |
| Predict | Image upload (drag & drop or picker) → top class, confidence, full per-class probability bars, server inference latency + browser round-trip | AI service `POST /predict` |
| Analysis | Deposits timeseries with material filter, per-faculty comparison, per-station deposits + status/bin table, top users by points | `GET /admin/analytics/*` |

Detect vs Predict: Detect is the quick station-style verdict on a live
frame; Predict is the deliberate single-image analysis with the complete
probability breakdown. Both hit the same AI endpoint — the breakdown is the
real model's own output vector (the development classifier does not compute
one, and the page says so instead of inventing bars).

## Run it

Start the platform first (repo root):

```bash
scripts/dev_up.sh        # PostgreSQL + Mosquitto + ai-service (:8051) + backend (:8080)
```

Then serve this folder with any static file server, e.g.:

```bash
cd admin-dashboard
python3 -m http.server 8090
# open http://localhost:8090
```

### Configuration

Edit `config.js` (loaded before the app) if the services are elsewhere:

```js
window.ECOLOOP_DASHBOARD = {
  backendBase: "http://localhost:8080/api/v1",  // backend API prefix
  aiBase: "http://localhost:8051",              // AI service root
};
```

Two cross-origin details are already handled:

- The backend must allow the dashboard's origin: start it with
  `ALLOWED_ORIGINS=http://localhost:8090` (comma-separated list; the
  backend deliberately rejects wildcard origins).
- The AI service sends permissive CORS headers for its (unauthenticated,
  LAN-trusted) API so the browser can call it directly.

## Sign-in

Use a real administrator account. The login form exchanges credentials for
the backend JWT and keeps it in `sessionStorage` only (gone when the tab
closes). Student accounts sign in at the API level but are refused by the
dashboard — every analytics endpoint independently requires the admin role
server-side (401 anonymous / 403 non-admin).

Create the first admin on the server (interactive password prompt, min 12
chars):

```bash
python scripts/create_admin.py --email admin@university.edu
```

## Notes

- **CO₂ figures** use the platform's documented placeholder factor
  (`ImpactService.CO2_PER_KG = 0.5` kg CO₂ per kg recycled) — the same
  factor the mobile app and the existing admin console report.
- **Station fill level**: station hardware reports a binary full-bin
  sensor and the backend stores no percentage fill telemetry, so stations
  are shown as FULL / not full — the real state, not an invented gauge.
- Screenshots of a verified live run live in `screenshots/`
  (see `../ADMIN-DASHBOARD-REPORT.md` for how the data in them was produced).
