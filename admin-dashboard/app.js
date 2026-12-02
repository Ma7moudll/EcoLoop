"use strict";
/* EcoLoop Admin Dashboard — all data comes live from the backend analytics
 * API and the AI service. Nothing on this page is sample data: empty states
 * say so, and every number traces to an API response. */
const CFG = window.ECOLOOP_DASHBOARD || { backendBase: "http://localhost:8080/api/v1", aiBase: "http://localhost:8051" };
const TOKEN_KEY = "ecoloop_admin_token";
const GREEN = "#0b6e3f";
const PALETTE = ["#0b6e3f", "#2e86ab", "#e0a458", "#8a6116", "#7d5ba6", "#b3261e"];

let charts = {};
function makeChart(id, config) {
  const el = document.getElementById(id);
  if (!el) return;
  if (typeof Chart === "undefined") {
    el.parentElement.innerHTML = '<p class="empty">Chart library failed to load (CDN unreachable) — the tables below still show the data.</p>';
    return;
  }
  if (charts[id]) charts[id].destroy();
  charts[id] = new Chart(el, config);
}
function esc(v) {
  return v == null ? "" : String(v).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
}
function token() { return sessionStorage.getItem(TOKEN_KEY); }

async function backend(path, options = {}) {
  const r = await fetch(CFG.backendBase + path, {
    ...options,
    headers: { "Content-Type": "application/json", Authorization: "Bearer " + token(), ...(options.headers || {}) },
  });
  if (r.status === 401) { signOut(); throw new Error("Session expired — sign in again."); }
  const body = await r.json().catch(() => ({}));
  if (!r.ok) throw new Error(body.error || body.detail || ("HTTP " + r.status));
  return body;
}

/* ============================== auth ============================== */
const loginView = document.getElementById("login-view");
const appView = document.getElementById("app-view");

document.getElementById("login-form").addEventListener("submit", async (e) => {
  e.preventDefault();
  const err = document.getElementById("login-error");
  err.textContent = "";
  const email = document.getElementById("login-email").value.trim();
  const password = document.getElementById("login-password").value;
  try {
    const r = await fetch(CFG.backendBase + "/auth/login", {
      method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ email, password }),
    });
    const body = await r.json().catch(() => ({}));
    if (!r.ok) throw new Error(body.error || body.detail || "Login failed (HTTP " + r.status + ")");
    sessionStorage.setItem(TOKEN_KEY, body.token);
    const me = await backend("/auth/me");
    if (!me.user || me.user.role !== "admin") {
      sessionStorage.removeItem(TOKEN_KEY);
      throw new Error("This account is not an administrator.");
    }
    enterApp(me.user);
  } catch (ex) { err.textContent = ex.message; }
});

function signOut() {
  sessionStorage.removeItem(TOKEN_KEY);
  appView.hidden = true;
  loginView.style.display = "";
}
document.getElementById("logout").addEventListener("click", signOut);

async function enterApp(user) {
  loginView.style.display = "none";
  appView.hidden = false;
  document.getElementById("who").textContent = user ? (user.name + " · " + user.role) : "";
  refreshAiStatus();
  loadOverview();
}
async function refreshAiStatus() {
  const el = document.getElementById("ai-status");
  try {
    const r = await fetch(CFG.aiBase + "/health");
    const h = await r.json();
    el.innerHTML = h.classifier === "real"
      ? 'AI: <span class="pill ok">trained model</span>'
      : 'AI: <span class="pill warn">development classifier</span>';
  } catch { el.textContent = "AI: unreachable"; }
}

/* ============================== nav ============================== */
const loaded = { overview: false, analysis: false };
document.querySelectorAll(".nav-btn").forEach((b) => b.addEventListener("click", () => showPage(b.dataset.page)));
document.querySelectorAll("[data-refresh]").forEach((b) => b.addEventListener("click", () => {
  if (b.dataset.refresh === "overview") loadOverview();
  if (b.dataset.refresh === "analysis") loadAnalysis();
}));
function showPage(name) {
  document.querySelectorAll(".nav-btn").forEach((b) => b.classList.toggle("active", b.dataset.page === name));
  document.querySelectorAll(".page").forEach((p) => p.classList.toggle("active", p.id === "page-" + name));
  if (name === "analysis" && !loaded.analysis) loadAnalysis();
}

/* ============================== overview ============================== */
async function loadOverview() {
  const grid = document.getElementById("kpi-grid");
  try {
    const [ov, series, mats] = await Promise.all([
      backend("/admin/analytics/overview"),
      backend("/admin/analytics/deposits-timeseries?days=14"),
      backend("/admin/analytics/materials"),
    ]);
    const kpis = [
      ["Users", ov.users], ["Deposits (confirmed)", ov.deposits],
      ["Deposits today", ov.deposits_today], ["Points issued", ov.points_issued],
      ["Recycled", ov.recycled_kg + " kg"], ["CO₂ saved", ov.co2_saved_kg + " kg"],
      ["Stations online", ov.stations_online + " / " + ov.stations_total],
      ["Stations offline", ov.stations_offline],
    ];
    grid.innerHTML = kpis.map(([label, v]) => `<div class="kpi"><span>${label}</span><b>${esc(v)}</b></div>`).join("");

    const hasSeries = series.items.some((i) => i.deposits > 0);
    document.getElementById("overview-series-empty").hidden = hasSeries;
    makeChart("chart-overview-series", {
      type: "line",
      data: { labels: series.items.map((i) => i.date.slice(5)), datasets: [{ label: "Deposits", data: series.items.map((i) => i.deposits), borderColor: GREEN, backgroundColor: "rgba(11,110,63,.12)", fill: true, tension: .25 }] },
      options: { responsive: true, maintainAspectRatio: false, scales: { y: { beginAtZero: true, ticks: { precision: 0 } } } },
    });
    const hasMats = mats.total_deposits > 0;
    document.getElementById("overview-materials-empty").hidden = hasMats;
    makeChart("chart-overview-materials", {
      type: "doughnut",
      data: { labels: mats.items.map((i) => i.material), datasets: [{ data: mats.items.map((i) => i.deposits), backgroundColor: PALETTE }] },
      options: { responsive: true, maintainAspectRatio: false },
    });
  } catch (ex) {
    grid.innerHTML = `<p class="error">${esc(ex.message)}</p>`;
  }
}

/* ============================== AI predict (shared) ============================== */
async function aiPredict(blob, filename) {
  const form = new FormData();
  form.append("image", blob, filename || "frame.png");
  const started = performance.now();
  const r = await fetch(CFG.aiBase + "/predict", { method: "POST", body: form });
  const roundTripMs = Math.round(performance.now() - started);
  const body = await r.json().catch(() => ({}));
  return { status: r.status, body, roundTripMs };
}

function sourceBadge(model) {
  if (model === "real") return '<span class="pill ok">trained model (real)</span>';
  if (model === "development") return '<span class="pill warn">development classifier — NOT the trained model</span>';
  return '<span class="pill warn">unknown source</span>';
}

function renderVerdict(box, outcome) {
  const { status, body } = outcome;
  if (status === 200) {
    box.innerHTML =
      `<div class="result-class">${esc(body.predicted_class)}</div>` +
      `<div class="result-conf">Confidence ${(body.confidence * 100).toFixed(1)}%</div>` +
      `<div class="kv"><span>Gate verdict</span><b>Frame accepted</b></div>` +
      `<div class="kv"><span>Classifier source</span>${sourceBadge(body.model)}</div>`;
  } else if (status === 422) {
    box.innerHTML =
      `<div class="result-class" style="color:var(--bad)">Rejected</div>` +
      `<div class="kv"><span>Gate verdict</span><b>Rejected before classification</b></div>` +
      `<div class="kv"><span>Gate code</span><b>${esc(body.code || "—")}</b></div>` +
      `<p class="muted" style="margin-top:8px">${esc(body.detail || body.error || "")}</p>`;
  } else {
    box.innerHTML = `<p class="error">AI service returned HTTP ${status}: ${esc(body.detail || body.error || "unknown error")}</p>`;
  }
  return status === 200 ? body : null;
}

/* ============================== detect ============================== */
let detectStream = null;
const video = document.getElementById("detect-video");
document.getElementById("detect-start").addEventListener("click", async () => {
  const err = document.getElementById("detect-error");
  err.textContent = "";
  try {
    detectStream = await navigator.mediaDevices.getUserMedia({ video: true });
    video.srcObject = detectStream;
    document.getElementById("detect-capture").disabled = false;
  } catch (ex) {
    err.textContent = "Camera unavailable (" + ex.message + "). Use the file fallback instead.";
  }
});
document.getElementById("detect-capture").addEventListener("click", async () => {
  const canvas = document.getElementById("detect-canvas");
  canvas.width = video.videoWidth || 640;
  canvas.height = video.videoHeight || 480;
  canvas.getContext("2d").drawImage(video, 0, 0, canvas.width, canvas.height);
  const preview = document.getElementById("detect-preview");
  preview.src = canvas.toDataURL("image/png");
  preview.hidden = false;
  canvas.toBlob((blob) => runDetect(blob, "camera-frame.png"), "image/png");
});
document.getElementById("detect-file").addEventListener("change", (e) => {
  const f = e.target.files[0];
  if (!f) return;
  const preview = document.getElementById("detect-preview");
  preview.src = URL.createObjectURL(f);
  preview.hidden = false;
  runDetect(f, f.name);
});
async function runDetect(blob, filename) {
  const box = document.getElementById("detect-result");
  box.innerHTML = '<p class="empty">Detecting…</p>';
  try {
    const outcome = await aiPredict(blob, filename);
    renderVerdict(box, outcome);
    if (outcome.status === 200) {
      box.innerHTML += `<div class="kv"><span>Inference (server)</span><b>${esc(outcome.body.elapsed_ms)} ms</b></div>`;
    }
    refreshAiStatus();
  } catch (ex) {
    box.innerHTML = `<p class="error">Could not reach the AI service: ${esc(ex.message)}</p>`;
  }
}

/* ============================== predict ============================== */
let predictFile = null;
const drop = document.getElementById("predict-drop");
const predictInput = document.getElementById("predict-file");
drop.addEventListener("click", () => predictInput.click());
drop.addEventListener("dragover", (e) => { e.preventDefault(); drop.classList.add("dragover"); });
drop.addEventListener("dragleave", () => drop.classList.remove("dragover"));
drop.addEventListener("drop", (e) => {
  e.preventDefault(); drop.classList.remove("dragover");
  if (e.dataTransfer.files[0]) setPredictFile(e.dataTransfer.files[0]);
});
predictInput.addEventListener("change", () => { if (predictInput.files[0]) setPredictFile(predictInput.files[0]); });
function setPredictFile(f) {
  predictFile = f;
  const img = document.getElementById("predict-preview");
  img.src = URL.createObjectURL(f);
  img.hidden = false;
  document.getElementById("predict-run").disabled = false;
}
document.getElementById("predict-run").addEventListener("click", async () => {
  const box = document.getElementById("predict-result");
  const probsBox = document.getElementById("predict-probs");
  const err = document.getElementById("predict-error");
  err.textContent = ""; probsBox.innerHTML = "";
  box.innerHTML = '<p class="empty">Analyzing…</p>';
  try {
    const outcome = await aiPredict(predictFile, predictFile.name);
    const body = renderVerdict(box, outcome);
    if (body) {
      box.innerHTML +=
        `<div class="kv"><span>Inference (server)</span><b>${esc(body.elapsed_ms)} ms</b></div>` +
        `<div class="kv"><span>Round trip (browser)</span><b>${outcome.roundTripMs} ms</b></div>`;
      if (body.probabilities) {
        const rows = Object.entries(body.probabilities).sort((a, b) => b[1] - a[1]);
        probsBox.innerHTML = "<h3 style='margin-top:14px'>Per-class probabilities</h3>" + rows.map(([cls, p]) =>
          `<div class="prob-row"><span class="name">${esc(cls)}</span>` +
          `<span class="track"><span class="fill" style="display:block;width:${(p * 100).toFixed(1)}%"></span></span>` +
          `<span class="val">${(p * 100).toFixed(1)}%</span></div>`).join("");
      } else {
        probsBox.innerHTML = '<p class="empty">This classifier did not return a per-class breakdown (the development classifier reports only its top class).</p>';
      }
    }
    refreshAiStatus();
  } catch (ex) {
    box.innerHTML = "";
    err.textContent = "Could not reach the AI service: " + ex.message;
  }
});

/* ============================== analysis ============================== */
async function loadAnalysis() {
  loaded.analysis = true;
  const material = document.getElementById("analysis-material").value;
  const days = document.getElementById("analysis-days").value;
  try {
    const [series, facs, stations, top] = await Promise.all([
      backend(`/admin/analytics/deposits-timeseries?days=${days}` + (material ? `&material=${encodeURIComponent(material)}` : "")),
      backend("/admin/analytics/faculties"),
      backend("/admin/analytics/stations"),
      backend("/admin/analytics/top-users?limit=10"),
    ]);

    const hasSeries = series.items.some((i) => i.deposits > 0);
    document.getElementById("analysis-series-empty").hidden = hasSeries;
    makeChart("chart-analysis-series", {
      type: "bar",
      data: { labels: series.items.map((i) => i.date.slice(5)), datasets: [{ label: "Deposits", data: series.items.map((i) => i.deposits), backgroundColor: GREEN }] },
      options: { responsive: true, maintainAspectRatio: false, scales: { y: { beginAtZero: true, ticks: { precision: 0 } } } },
    });

    const facItems = facs.items || [];
    document.getElementById("analysis-faculties-empty").hidden = facItems.some((f) => f.points > 0);
    makeChart("chart-analysis-faculties", {
      type: "bar",
      data: { labels: facItems.map((f) => f.name), datasets: [{ label: "Points", data: facItems.map((f) => f.points), backgroundColor: PALETTE }] },
      options: { indexAxis: "y", responsive: true, maintainAspectRatio: false, scales: { x: { beginAtZero: true, ticks: { precision: 0 } } } },
    });

    const stItems = stations.items || [];
    document.getElementById("analysis-stations-empty").hidden = stItems.some((s) => s.deposits > 0);
    makeChart("chart-analysis-stations", {
      type: "bar",
      data: { labels: stItems.map((s) => s.station_code), datasets: [{ label: "Deposits", data: stItems.map((s) => s.deposits), backgroundColor: PALETTE }] },
      options: { responsive: true, maintainAspectRatio: false, scales: { y: { beginAtZero: true, ticks: { precision: 0 } } } },
    });

    document.getElementById("analysis-stations-table").innerHTML = stItems.length
      ? "<table><tr><th>Code</th><th>Name</th><th>Status</th><th>Bin</th><th>Deposits</th><th>Recycled</th><th>Last seen</th></tr>" +
        stItems.map((s) => `<tr><td><b>${esc(s.station_code)}</b></td><td>${esc(s.name)}</td>` +
          `<td><span class="pill ${s.status === "online" ? "ok" : "bad"}">${esc(s.status)}</span></td>` +
          `<td>${s.bin_full ? '<span class="pill bad">FULL</span>' : '<span class="pill ok">not full</span>'}</td>` +
          `<td>${s.deposits}</td><td>${s.recycled_kg} kg</td>` +
          `<td>${esc(s.last_seen ? s.last_seen.slice(0, 19).replace("T", " ") : "—")}</td></tr>`).join("") + "</table>"
      : '<p class="empty">No stations registered yet.</p>';

    document.getElementById("analysis-topusers").innerHTML = top.items.length
      ? "<table><tr><th>#</th><th>User</th><th>Faculty</th><th>Points</th><th>Deposits</th><th>Recycled</th></tr>" +
        top.items.map((u) => `<tr><td>${u.rank}</td><td><b>${esc(u.name)}</b><br><span class="muted">${esc(u.email)}</span></td>` +
          `<td>${esc(u.faculty_name)}</td><td><b>${u.points}</b></td><td>${u.deposits}</td><td>${u.recycled_kg} kg</td></tr>`).join("") + "</table>"
      : '<p class="empty">No users yet.</p>';
  } catch (ex) {
    document.getElementById("analysis-stations-table").innerHTML = `<p class="error">${esc(ex.message)}</p>`;
  }
}
document.getElementById("analysis-material").addEventListener("change", loadAnalysis);
document.getElementById("analysis-days").addEventListener("change", loadAnalysis);

/* ============================== boot ============================== */
(async () => {
  if (!token()) return;
  try {
    const me = await backend("/auth/me");
    if (me.user && me.user.role === "admin") enterApp(me.user);
    else signOut();
  } catch { signOut(); }
})();
