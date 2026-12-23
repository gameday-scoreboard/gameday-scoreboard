// Device page tests against mock_device.py. `npm ci` and
// `npx playwright install chromium` once, then `npm test`.
// PYTHON picks the interpreter for the mock (default python3, python on Windows).
const { defineConfig } = require("@playwright/test");

const PORT = Number(process.env.MOCK_PORT) || 8791;
// Each worker has a mock of its own, on the port after the last one's.
const WORKERS = Number(process.env.WEB_WORKERS) || 1;
const MINE = PORT + Number(process.env.TEST_PARALLEL_INDEX || 0);
const python = process.env.PYTHON || (process.platform === "win32" ? "python" : "python3");

module.exports = defineConfig({
  testDir: ".",
  testMatch: /.*\.spec\.js/,
  workers: WORKERS, // one mock each: the mock is one shared state
  fullyParallel: true,
  forbidOnly: !!process.env.CI,
  reporter: process.env.CI ? [["list"], ["github"]] : "list",
  use: {
    baseURL: `http://127.0.0.1:${MINE}`,
    browserName: "chromium",
    // Match the mock's US Central so only the timezone test sees the page post a zone
    timezoneId: "America/Chicago",
    locale: "en-US",
  },
  webServer: Array.from({ length: WORKERS }, (_, i) => ({
    command: `${python} mock_device.py ${PORT + i}`,
    url: `http://127.0.0.1:${PORT + i}/gameday/state`,
    reuseExistingServer: false,
    timeout: 20000,
  })),
});
