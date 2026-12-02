# EcoLoop — Completion Report

**Date:** 2026-12-02 · **Branch:** `complete-ecoloop` (local only, not pushed)
**Base:** `ba75b26` · **Environment:** Linux VM, 4 vCPU (shared), ~8 GB RAM, Python 3.12.3, no Docker, no GPU.

This report records what was actually run and measured. Anything not run is
listed as not run, with the reason.

## 1. What was installed

Project venv at `.venv/` (gitignored):

| Stage | Contents | Result |
|---|---|---|
| Backend + AI serving | `backend/requirements.txt` + `ai-service/requirements.txt` (FastAPI 0.165, SQLAlchemy 2.1.9, onnxruntime 1.32.0, numpy 2.5.5, scipy 1.18.1, pytest 9.2.0, …) | OK |
| Training | torch **2.15.0+cpu**, torchvision **0.29.2+cpu** (from the PyTorch CPU index; first attempt failed on a proxy read-timeout, retry with `--timeout 120` succeeded), scikit-learn 1.9.1, matplotlib 3.11.2, onnx 1.23.2 | OK |
| Firmware | PlatformIO Core 6.2.0 (pip) + espressif32 platform/toolchain (downloaded by pio on first build) | OK |
| System (apt) | `mosquitto` 2.0.18 + `mosquitto-clients`, `postgresql` 16 | OK |

PostgreSQL was initialised locally with role `recycle` (as the scripts
expect), databases `ecoloop` and `ecoloop_e2e`, plus a role matching the
connection check hard-coded in `scripts/dev_up.sh` / `dev_health.sh`.

## 2. Test suites — exact counts

| Suite | Before model existed | After model existed |
|---|---|---|
| backend | **188 passed, 12 skipped** (200 total) | unchanged (not model-dependent) |
| ai-service | **66 passed, 21 skipped** (87 total; model/torch-gated tests skip) | **85 passed, 1 skipped, 1 failed** |
| hardware-simulator | 26 passed, **9 failed** → after fix: **35 passed** | 35 passed |

### The one remaining failure (not hidden, not weakened)

`ai-service/tests/test_real_security.py::TestRealOpenSet::test_uniform_noise_stays_below_high_threshold`

The CPU-retrained artifact scores a fixed uniform-noise image at **0.8045**
confidence; the test requires `< 0.80`. The original MPS-trained artifact
passed this test. The test was **not** modified — this is a genuine,
marginal (0.0045) property deviation of the retrained artifact, recorded
here and in the README. All other open-set tests (blank grey, blank white,
supported-classes) pass.

### Simulator failures found and fixed

The 9 simulator failures were caused by `hardware-simulator/camera.py`
creating its capture-upload `httpx.Client` with the default
`trust_env=True`: on this host the ambient `no_proxy` env var contains
bracketed IPv6 entries (`[::1]`) that httpx 0.29 cannot parse, so client
construction raised `InvalidURL`. Fix (scoped, one call site): the upload
client now uses `trust_env=False` — station→backend uploads target the
project's own local backend and must not be rerouted/broken by ambient
proxy env. Suite went 26/9 → **35 passed**.

## 3. Model retraining

- **Dataset:** TrashNet `dataset-resized.zip` (42,834,870 bytes) downloaded
  from the canonical Hugging Face mirror (`garythung/trashnet`, CC BY 4.0)
  into the gitignored `ai-service/data/raw/`. **sha256 verified against the
  pipeline pin:** `c060e8abfe5d6de0578ca15be1ed8ad0794a865d333c3473d53d1d9ad6e38b8c` ✔
- **Command:** `python -m app.training.train --data-dir data/raw` — all
  defaults (epochs_head 8, epochs_finetune 4, batch 32, lr 1e-3 / 1e-4,
  val_ratio 0.20, seed 42). Device: CPU. ImageNet-pretrained
  MobileNetV3-Small weights downloaded by torchvision.
- **Data:** 2,527 images; mapped distribution other=1041, paper=594,
  plastic=482, metal=410 — identical to the original report.
- **Artifact:** `ai-service/models/model.onnx` (gitignored, not committed),
  4,319,270 bytes (**4.32 MB**),
  sha256 `9ad8eae09ce5c93c0c46590bec29f24f76cdb7009bb29fe10bc8d010c090b132`.

### Measured metrics vs the original report

Verified twice: at the end of training and via
`python -m app.training.train --eval-only` (identical result).

| Metric | Original (MPS) | This run (CPU) | Δ |
|---|---|---|---|
| Accuracy (val, 505) | 0.8772 | **0.8713** | −0.59 pt |
| Macro-F1 | 0.873 | **0.867** | −0.6 pt |
| Mean confidence | 0.8620 | 0.8652 | +0.003 |
| Artifact size | 4.32 MB | 4.32 MB | 0 |
| Inference latency (mean) | ~38 ms (project figure) | 18.7–21.2 ms (this VM) | faster here |

The small deviation is expected run-to-run variance (different device /
library versions); no seed-shopping or tuning was done — the first
default-hyperparameter run is the shipped artifact. The training run also
regenerated `ai-service/reports/eval_report.md`, `models/fixtures.json`,
`models/preprocess.json` and the three confidence-band test fixtures, as
the pipeline is designed to do.

## 4. End-to-end proof — RAN AND PASSED

`scripts/e2e_rotary_chain.py` boots its own authenticated mosquitto, the AI
service with the real retrained model, the FastAPI backend on real
PostgreSQL, and the Rotary V2 simulator:

```
ROTARY E2E: 11 passed, 0 failed
```

(handoff-QR mint/claim/replay-rejection, rotary deposit confirmed end-to-end
with real AI + MQTT, exactly 5 points awarded once, mechanism_position-only
terminals, jam → rejection with zero points, duplicate-route idempotency,
zero carriage vocabulary on the wire.)

`scripts/dev_up.sh` + `scripts/dev_health.sh`: **5 ok, 0 failed** —
PostgreSQL, mosquitto :1884, ai-service classifier=real, backend /health,
and a real AI prediction round-trip (source=ai).

### Repairs needed to make the e2e runnable (genuine repo defects)

1. **`scripts/e2e_real_chain.py` was deleted in the rebrand commit
   `971c351`, but `e2e_rotary_chain.py` still imports it as `base`** — the
   rotary e2e could not even start at HEAD. Restored from
   `971c351^` with minimal currency fixes: DB name
   `recycle_vision_e2e` → `ecoloop_e2e`, demo/admin emails
   `@recycle.vision` → `@ecoloop.app` (matching the current seed),
   mosquitto binary resolved via `MOSQUITTO_BIN` env / platform path
   instead of a hard-coded macOS Homebrew path, same for
   `mosquitto_passwd` (also fixed in `e2e_rotary_chain.py`).
2. The restored file's own `main()` is the retired **carriage** chain
   (imports a `simulator` module and `Carriage` hardware that no longer
   exist). Those imports are now guarded and `main()` exits with a clear
   message pointing to `e2e_rotary_chain.py`; the module's role is the
   shared base (constants + helpers) for the rotary chain.

### Environment adaptations for the e2e run (harness only, not repo changes)

- Ran with a cleaned `no_proxy=127.0.0.1,localhost` (the host's bracketed
  IPv6 `no_proxy` breaks httpx clients that keep `trust_env=True`).
- mosquitto was launched through a 3-line wrapper that appends
  `user root` to the generated config: when root starts mosquitto it
  drops privileges to the `mosquitto` user, which cannot read the
  root-owned 0600 password file the script generates in /tmp. On a normal
  dev machine (non-root user) neither adaptation is needed.

## 5. Firmware / mobile

- **Firmware: COMPILED ✔** — `pio run -d firmware/rotary-v2`
  (PlatformIO 6.2.0, esp32dev): **SUCCESS**, RAM 9.0% (29,368 B),
  Flash 32.7% (428,157 B), `firmware.bin` produced. First build took
  ~15 min including platform/toolchain downloads.
- **Mobile: NOT verified locally.** The Flutter SDK is not installed on
  this VM and installing it was judged too heavy for this pass; the
  repo's GitHub CI (`mobile` job: flutter analyze + test) is the standing
  record for the app. No mobile code was changed in this pass.

## 6. Every change made, and why

| File | Change | Why |
|---|---|---|
| `README.md` | Corrected three stale limitations (training-deps coupling — already decoupled in code; pandas pin — pandas is not a dependency; model .gitignore reference → root `.gitignore`); updated test-status and added the retrain record incl. the open-set failure | Docs must match the verified code/reality |
| `hardware-simulator/camera.py` | Capture-upload httpx client: `trust_env=False` + comment | Ambient proxy env broke station→backend uploads (9 test failures) |
| `scripts/e2e_real_chain.py` | **Restored** (deleted in `971c351`) as shared e2e base; rebrand fixes (db/emails), mosquitto path portability, guarded retired carriage imports, `main()` refuses with explanation | `e2e_rotary_chain.py` imports it; e2e was unrunnable at HEAD |
| `scripts/e2e_rotary_chain.py` | `mosquitto_passwd` resolved via PATH instead of hard-coded Homebrew path | Linux portability, same class of fix as above |
| `ai-service/reports/eval_report.md`, `ai-service/models/fixtures.json`, `ai-service/models/preprocess.json`, `ai-service/tests/fixtures/*.png` (3) | Regenerated by the training pipeline for the retrained artifact | Pipeline outputs; kept consistent with the shipped model |
| `COMPLETION-REPORT.md` | This report | — |

No test was weakened, skipped-over, or edited to pass. No push, no merge
to `main`; everything is on the local `complete-ecoloop` branch.

## 7. Still not done — cannot be done from here

1. **Physical field deployment** of the Rotary V2 station: the firmware
   compiles and the simulator honours the mechanism contract, but no real
   station has been built/run; torque/geometry calibration in
   `docs/rotary-v2.md` is unverified against hardware.
2. **Real station-camera accuracy (evidence tier C):** all accuracy
   numbers are TrashNet benchmark (tier A) / simulated pilot (tier B).
   No real station-camera captures exist, so on-station accuracy is
   unestablished — see `docs/ai-validation.md`.
3. **Open-set margin:** the retrained model fails the uniform-noise
   high-confidence test by 0.0045 (see §2). Accepting, recalibrating, or
   retraining with a different seed is a product decision — not done
   unilaterally here.
4. **Support contact placeholder:** the mobile app still shows
   `support@ecoloop.example.edu` — needs Mahmoud's real university
   address (operator input).
5. **HiveMQ credential rotation** (credential exposed in an earlier
   audit, F1) and **production secrets** (`JWT_SECRET`, `STATION_API_KEY`,
   SMTP, `EMAIL_VERIFICATION_REQUIRED=true`) — operator actions on live
   accounts, outside this repo.
6. **Mobile verification on this machine** (Flutter SDK not installed) —
   covered by GitHub CI only.
7. `model.onnx` is **gitignored by design** and therefore not in the
   commit; it exists locally at `ai-service/models/model.onnx`
   (sha256 in §3) and must be restored/regenerated wherever the stack is
   deployed.
