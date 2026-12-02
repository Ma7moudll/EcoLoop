// EcoLoop Admin Dashboard configuration.
// Edit these two URLs if the backend / AI service run on another host or
// port, then reload the page. No build step, no other config needed.
window.ECOLOOP_DASHBOARD = {
  // Backend API (FastAPI). Default: local dev stack (scripts/dev_up.sh).
  backendBase: "http://localhost:8080/api/v1",
  // AI service (FastAPI). Default: local dev stack port.
  aiBase: "http://localhost:8051",
};
