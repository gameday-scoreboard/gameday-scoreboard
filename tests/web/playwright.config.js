// Device page tests against mock_device.py. `npm ci` and
// `npx playwright install chromium` once, then `npm test`.
// PYTHON picks the interpreter for the mock (default python3, python on Windows).
const { defineConfig } = require("@playwright/test");

// The mock is one panel with one shared state, so each worker has a mock of its
// own, on ports counted up from the first. Change the number here: a worker
// added with --workers has no mock.
const WORKERS = 3;
const FIRST_PORT = Number(process.env.MOCK_PORT) || 8791;
const PORT = FIRST_PORT + Number(process.env.TEST_PARALLEL_INDEX || 0);
const python = process.env.PYTHON || (process.platform === "win32" ? "python" : "python3");

module.exports = defineConfig({
  testDir: ".",
  testMatch: /.*\.spec\.js/,
  workers: WORKERS,
  // The tests in one file too: most of the time is in page.spec.js.
  fullyParallel: true,
  // A test gets 90 s, not Playwright's 30: with the browser slowed 20 times, as
  // on a machine running other builds, a test that loads the page four times
  // needs over 30. Only a test that hangs waits it out.
  timeout: 90000,
  expect: { timeout: 30000 }, // the same for one check: it waits for the page, however slow the machine
  forbidOnly: !!process.env.CI,
  reporter: process.env.CI ? [["list"], ["github"]] : "list",
  use: {
    baseURL: `http://127.0.0.1:${PORT}`,
    browserName: "chromium",
    // Match the mock's US Central so only the timezone test sees the page post a zone
    timezoneId: "America/Chicago",
    locale: "en-US",
  },
  webServer: Array.from({ length: WORKERS }, (_, i) => ({
    command: `${python} mock_device.py ${FIRST_PORT + i}`,
    url: `http://127.0.0.1:${FIRST_PORT + i}/gameday/state`,
    env: { MOCK_TEXT_BOARD: "1" },
    reuseExistingServer: false,
    timeout: 20000,
  })),
});
