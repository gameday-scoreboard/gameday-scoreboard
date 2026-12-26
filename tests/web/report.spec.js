// The device page's Report a problem form against mock_device.py, which
// answers GET /gameday/report with a report recorded from a Waveshare panel
// (tests/fixtures/report/report-waveshare.json). The help desk is routed here:
// every post to it is kept, so a test can show nothing went before Send.
const fs = require("fs");
const path = require("path");
const base = require("@playwright/test");
const { expect } = base;

const test = base.test.extend({
  page: async ({ page, baseURL }, use) => {
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.route(
      (url) => url.origin !== new URL(baseURL).origin,
      (route) => route.fulfill({ status: 404, body: "" }),
    );
    await page.route("https://site.api.espn.com/**", (route) => route.fulfill({ json: { events: [] } }));
    await use(page);
    expect(errors, "uncaught errors on the page").toEqual([]);
  },
});

const RECORDED = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "fixtures", "report", "report-waveshare.json"), "utf8"));
const HELP_DESK = "https://support.gameday-scoreboard.com/report";
const PRIVACY = "https://install.gameday-scoreboard.com/privacy/#problem-reports";

const reset = (request, data = {}) => request.post("/_reset", { data });
// Every post to the help desk, answered by `answer`.
const helpDesk = async (page, answer = (route) => route.fulfill({ json: { ok: true } })) => {
  const posted = [];
  await page.route(HELP_DESK, (route) => {
    posted.push({ body: JSON.parse(route.request().postData()), type: route.request().headers()["content-type"] });
    return answer(route);
  });
  return posted;
};
const open = async (page) => {
  await page.goto("/#device");
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportModal")).toBeVisible();
};
// The facts list as [label, text] pairs.
const facts = (page) => page.locator("#reportFacts").evaluate((dl) => {
  const out = [];
  for (const dt of dl.querySelectorAll("dt")) out.push([dt.textContent, dt.nextElementSibling.textContent]);
  return out;
});
const fact = async (page, label) => (await facts(page)).find(([k]) => k === label)?.[1];
const raw = async (page) => JSON.parse(await page.locator("#reportRaw").textContent());
const withoutLog = (r) => { const c = { ...r }; delete c.log; return c; };

test("Report a problem shows the whole report, and opening and closing it sends nothing", async ({ page, request }) => {
  await reset(request);
  const posted = await helpDesk(page);
  await open(page);
  const box = page.locator("#reportModal");
  await expect(box.locator("h2")).toHaveText("Report a problem");
  await expect(box.getByRole("link", { name: "What a report holds" })).toHaveAttribute("href", PRIVACY);
  await expect(page.getByLabel("Include recent log")).toBeChecked();
  // What gets sent starts folded, and holds the panel's report once read.
  await expect(page.locator("#reportSent")).not.toHaveAttribute("open", "");
  await page.locator("#reportSent summary").click();
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  // In words, not keys.
  expect(await fact(page, "Panel")).toBe("gameday-61dd00");
  expect(await fact(page, "Board")).toBe("Waveshare");
  expect(await fact(page, "Panel size")).toBe("128x64");
  expect(await fact(page, "Firmware")).toMatch(/^2026\.11\.7 stable, built [A-Z][a-z]{2} \d+, \d+:\d\d [AP]M$/);
  expect(await fact(page, "Last restart")).toBe("Update, 12 s ago");
  expect(await fact(page, "Free memory")).toBe("129 KiB, largest piece 80 KiB, lowest 115 KiB");
  expect(await fact(page, "Wi-Fi signal")).toBe("-38 dBm");
  expect(await fact(page, "Wi-Fi drops")).toBe("0");
  expect(await fact(page, "Last ESPN read")).toBe("OK, 7 s ago");
  expect(await fact(page, "Mode")).toBe("Favorite teams");
  expect(await fact(page, "Favorites")).toBe("None");
  expect(await fact(page, "Saved crash")).toBe("None");
  expect(await fact(page, "Recent log")).toBe("6 lines");
  expect(await fact(page, "Log lines")).toBe(RECORDED.log.lines);
  expect(await fact(page, "Other details")).toBeUndefined();
  // The raw report is one tap away, and it is exactly the panel's.
  await expect(page.locator("#reportRaw")).toBeHidden();
  await page.getByRole("button", { name: "Show the raw report" }).click();
  await expect(page.locator("#reportRaw")).toBeVisible();
  expect(await raw(page)).toEqual({ email: "", what: "", report: RECORDED });

  // Unticked: the log goes from the words and from the raw report.
  await page.getByLabel("Include recent log").uncheck();
  expect(await fact(page, "Recent log")).toBe("Not included");
  expect(await fact(page, "Log lines")).toBeUndefined();
  expect(await raw(page)).toEqual({ email: "", what: "", report: withoutLog(RECORDED) });

  // Typing shows in the raw report too.
  await page.locator("#reportEmail").fill("fan@example.com");
  await page.locator("#reportText").fill("The score froze at halftime");
  expect(await raw(page)).toEqual({ email: "fan@example.com", what: "The score froze at halftime", report: withoutLog(RECORDED) });

  await page.locator("#reportCancel").click();
  await expect(page.locator("#reportModal")).toBeHidden();
  await page.locator("#row-device-report").click();
  await page.keyboard.press("Escape");
  await expect(page.locator("#reportModal")).toBeHidden();
  // A fresh read on the next open shows the page has moved on past the closes.
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  expect(posted).toEqual([]);
});

// The report's panels is how many 64x64 modules wide the screen is.
for (const [panels, name] of [[1, "64x64"], [3, "192x64"], [4, "256x64"]]) {
  test("Report a problem names a " + name + " screen's size", async ({ page, request }) => {
    await reset(request, { report: { panels } });
    await helpDesk(page);
    await open(page);
    await page.locator("#reportSent summary").click();
    await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
    expect(await fact(page, "Panel size")).toBe(name);
  });
}

test("Report a problem sends on Send and shows the ticket and when we'll answer", async ({ page, request }) => {
  await reset(request);
  const posted = await helpDesk(page, (route) => route.fulfill({ json: { ok: true, ticket: 412 } }));
  await open(page);
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  await page.locator("#reportEmail").fill(" fan@example.com ");
  await page.locator("#reportText").fill("  The panel went dark after the update  ");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Sent. Your ticket number is 412. We'll reply to fan@example.com within one business day.");
  expect(posted).toEqual([{
    type: "application/json",
    body: { email: "fan@example.com", what: "The panel went dark after the update", report: RECORDED },
  }]);
  await expect(page.locator("#reportSend")).toBeHidden();
  await expect(page.locator("#reportText")).toHaveValue("");

  // The help desk's reply without a number (a repeat it folded into a
  // ticket it doesn't name): the answer time still shows. Unticked log here.
  await page.unroute(HELP_DESK);
  const again = await helpDesk(page);
  await page.locator("#reportCancel").click();
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportSend")).toHaveText("Send");
  await expect(page.locator("#reportEmail")).toHaveValue("fan@example.com");
  await page.getByLabel("Include recent log").uncheck();
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  await page.locator("#reportText").fill("It happened again tonight");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Sent. We'll reply to fan@example.com within one business day.");
  expect(again.map((p) => p.body)).toEqual([{ email: "fan@example.com", what: "It happened again tonight", report: withoutLog(RECORDED) }]);
});

test("Report a problem says why a send failed and offers Try again", async ({ page, request }) => {
  await reset(request);
  let answer = "down";
  const posted = await helpDesk(page, (route) => answer === "down" ? route.abort()
    : answer === "refuse" ? route.fulfill({ status: 429, json: { error: "We already have 3 reports from this scoreboard today and will reply to those. Reply to our email to add more." } })
    : answer === "bad" ? route.fulfill({ status: 400, json: { error: "The report didn't come through as expected.", details: ["report.panels must be 0 to 4"] } })
    : answer === "html" ? route.fulfill({ status: 502, body: "<html>Bad gateway</html>" })
    : route.fulfill({ json: { ok: true, ticket: 7 } }));
  await open(page);
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");

  // Checked here first, as the help desk checks them: nothing goes.
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Type the email address we should reply to.");
  await page.locator("#reportEmail").fill("fan@example");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Type the email address we should reply to.");
  await page.locator("#reportEmail").fill("fan@example.com");
  await page.locator("#reportText").fill("dark");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Tell us what happened.");
  expect(posted).toEqual([]);

  await page.locator("#reportText").fill("The clock is an hour off");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Couldn't reach Game Day support. Check that this phone or computer is online, then try again.");
  await expect(page.locator("#reportSend")).toHaveText("Try again");
  await expect(page.locator("#reportText")).toHaveValue("The clock is an hour off");

  answer = "refuse";
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("We already have 3 reports from this scoreboard today and will reply to those. Reply to our email to add more.");
  answer = "bad";
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("The report didn't come through as expected. report.panels must be 0 to 4");
  answer = "html";
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Support couldn't take the report (HTTP 502). Try again in a minute.");
  await expect(page.locator("#reportSend")).toHaveText("Try again");

  answer = "ok";
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Sent. Your ticket number is 7. We'll reply to fan@example.com within one business day.");
  expect(posted.length).toBe(5);
  for (const p of posted) expect(p.body).toEqual({ email: "fan@example.com", what: "The clock is an hour off", report: RECORDED });
});

test("Report a problem on firmware without the report, or with no room for it, sends nothing", async ({ page, request }) => {
  await reset(request, { fail: ["report"] });
  const posted = await helpDesk(page);
  await open(page);
  await page.locator("#reportSent summary").click();
  await expect(page.locator("#reportStatus")).toHaveText("This panel's firmware can't gather a report. Install the latest update, or email support@gameday-scoreboard.com.");
  await expect(page.locator("#reportFacts dt")).toHaveCount(0);
  await expect(page.locator("#reportRawBtn")).toBeHidden();
  await page.locator("#reportEmail").fill("fan@example.com");
  await page.locator("#reportText").fill("The panel restarts every hour");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("The panel's report isn't ready yet. Wait for it under What gets sent.");

  await reset(request, { fail: ["report_full"] });
  await page.locator("#reportCancel").click();
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportStatus")).toHaveText("Couldn't read the panel's report (no room for the report). Close this and open it again.");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("The panel's report isn't ready yet. Wait for it under What gets sent.");

  // The panel back: opening again reads it fresh.
  await reset(request);
  await page.locator("#reportCancel").click();
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  expect(posted).toEqual([]);
});

test("Report a problem names favorites, the saved crash, the log level and keys it doesn't know", async ({ page, request }) => {
  const crash = { count: 2, reason: "task watchdog", time: 1796500000, build_time: 1796400000, version: "2026.11.6",
    report: "Task watchdog got triggered\nBacktrace: 0x42001234:0x3fca0000" };
  const log = { ...RECORDED.log, level: 3, dropped: 2 };
  await reset(request, { report: { favs: ["nfl:6", "", "", "", "nfl:999999"], mode: 5, crash, log,
    health: { ...RECORDED.health, fl_read_s: 30 }, extra: true } });
  await open(page);
  await page.locator("#reportSent summary").click();
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  expect(await fact(page, "Favorites")).toBe("Dallas Cowboys, nfl:999999");
  expect(await fact(page, "Mode")).toBe("Live games");
  expect(await fact(page, "Saved crash")).toMatch(/^2 crashes, last a task watchdog on [A-Z][a-z]{2} \d+, \d+:\d\d [AP]M running 2026\.11\.6$/);
  expect(await fact(page, "Crash report")).toBe(crash.report);
  expect(await fact(page, "Recent log")).toBe("6 lines, kept at info, 2 missed");
  expect(await fact(page, "Other details")).toBe("extra true, fl_read_s 30");
  await page.getByRole("button", { name: "Show the raw report" }).click();
  expect((await raw(page)).report).toEqual({ ...RECORDED, favs: ["nfl:6", "", "", "", "nfl:999999"], mode: 5, crash, log,
    health: { ...RECORDED.health, fl_read_s: 30 }, extra: true });

  // A panel with no room for its log says so, rather than "0 lines".
  await reset(request, { report: { log: { ring: false, dropped: 0, lines: "" } } });
  await page.locator("#reportCancel").click();
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  expect(await fact(page, "Recent log")).toBe("Not kept on this panel (no room)");
});

test("Report a problem gives up on a report that stops partway, and on support not answering", async ({ page, request }) => {
  await reset(request, { fail: ["report_stall"] });
  await page.clock.install();
  let held = null;
  const posted = await helpDesk(page, (route) => { held = route; });
  await page.goto("/#device");
  const headers = page.waitForResponse((r) => r.url().endsWith("/gameday/report"));
  await page.locator("#row-device-report").click();
  await headers;
  // The panel's answer started and then stopped: the 15 s limit still holds.
  await expect(page.locator("#reportStatus")).toHaveText("Reading the panel's report...");
  await page.clock.fastForward(16000);
  await expect(page.locator("#reportStatus")).toHaveText("Couldn't read the panel's report. Close this and open it again.");

  // Support takes the post but never answers: the report may be in, so the
  // page doesn't say the owner is offline.
  await reset(request);
  await page.locator("#reportCancel").click();
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  await page.locator("#reportEmail").fill("fan@example.com");
  await page.locator("#reportText").fill("The ticker stopped");
  await page.locator("#reportSend").click();
  await expect.poll(() => posted.length).toBe(1);
  await page.clock.fastForward(21000);
  await expect(page.locator("#reportMsg")).toHaveText("Support didn't answer in time. Your report may have arrived: check your email before you try again.");
  await expect(page.locator("#reportSend")).toHaveText("Try again");
  await held.fulfill({ json: { ok: true } }).catch(() => {});
});

test("Report a problem leaves a box opened again alone when an earlier send lands", async ({ page, request }) => {
  await reset(request);
  let held = null;
  const posted = await helpDesk(page, (route) => { held = route; });
  await open(page);
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  await page.locator("#reportEmail").fill("fan@example.com");
  await page.locator("#reportText").fill("The score froze");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Sending...");
  await expect.poll(() => posted.length).toBe(1);
  await page.locator("#reportCancel").click();
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  await page.locator("#reportText").fill("new words");
  await held.fulfill({ json: { ok: true } });
  // Send comes back once the earlier post is answered, the new words stay, and
  // the box says how the earlier one ended.
  await expect(page.locator("#reportSend")).toBeEnabled();
  await expect(page.locator("#reportSend")).toBeVisible();
  await expect(page.locator("#reportText")).toHaveValue("new words");
  await expect(page.locator("#reportMsg")).toHaveText("Sent. We'll reply to fan@example.com within one business day.");
});

// Closed while it says Sending...: how the send ended waits for the next open.
const closedWhileSending = async (page, posted) => {
  await open(page);
  await expect(page.locator("#reportStatus")).toHaveText("Everything below goes with your email and what you wrote.");
  await page.locator("#reportEmail").fill("fan@example.com");
  await page.locator("#reportText").fill("The score froze");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Sending...");
  await expect.poll(() => posted.length).toBe(1);
  await page.locator("#reportCancel").click();
  await expect(page.locator("#reportModal")).toBeHidden();
};

test("Report a problem closed while sending says on the next open that support refused it", async ({ page, request }) => {
  await reset(request);
  let held = null;
  const posted = await helpDesk(page, (route) => { held = route; });
  await closedWhileSending(page, posted);
  // Opened while the post is still out: it says so, and Send waits.
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportMsg")).toHaveText("Your earlier report is still sending...");
  await expect(page.locator("#reportSend")).toBeDisabled();
  await page.locator("#reportCancel").click();
  await held.fulfill({ status: 429, json: { error: "We already have 3 reports from this scoreboard today and will reply to those. Reply to our email to add more." } });
  await expect(page.locator("#reportSend")).toBeEnabled();
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportMsg")).toHaveText("We already have 3 reports from this scoreboard today and will reply to those. Reply to our email to add more.");
  // Not sent, so the words stay for another try.
  await expect(page.locator("#reportText")).toHaveValue("The score froze");
  // Said once: the open after that starts clean.
  await page.locator("#reportCancel").click();
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportMsg")).toHaveText("");
  expect(posted.length).toBe(1);
});

test("Report a problem closed while sending says Sent. on the next open, and won't send it twice", async ({ page, request }) => {
  await reset(request);
  let held = null;
  const posted = await helpDesk(page, (route) => { held = route; });
  await closedWhileSending(page, posted);
  await held.fulfill({ json: { ok: true, ticket: 88 } });
  await expect(page.locator("#reportSend")).toBeEnabled();
  await page.locator("#row-device-report").click();
  await expect(page.locator("#reportMsg")).toHaveText("Sent. Your ticket number is 88. We'll reply to fan@example.com within one business day.");
  // The words that went are cleared, so Send can't file the same report again.
  await expect(page.locator("#reportText")).toHaveValue("");
  await page.locator("#reportSend").click();
  await expect(page.locator("#reportMsg")).toHaveText("Tell us what happened.");
  expect(posted.length).toBe(1);
});
