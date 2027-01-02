const { expect } = require("@playwright/test");

// Stops the page's clock (page.clock.install() first), so only the test moves
// it. Playwright's pauseAt() wants a time that hasn't passed, and on a busy
// machine one a moment ahead can have by the time it lands. It stops the clock
// before it says so, so the second try can't be late.
const stopClock = async (page) => {
  const pause = async () => page.clock.pauseAt(await page.evaluate(() => Date.now() + 200));
  await pause().catch((e) => {
    if (!e.message.includes("fast-forward to the past")) throw e;
    return pause();
  });
};

// The page gives up on a read of the panel's picture after 4 seconds, and on a
// busy computer every read can take longer. Here its clock stands still while
// a read is out. Call it before the page loads, then the first call of what it
// returns stops the clock (or its stop() does, sooner), and each one moves it
// a step at a time until check() is true.
const pictureClock = async (page, step = 100) => {
  const out = new Set();
  const isPicture = (r) => new URL(r.url()).pathname === "/gameday/screen";
  page.on("request", (r) => { if (isPicture(r)) out.add(r); });
  for (const ended of ["requestfinished", "requestfailed"]) page.on(ended, (r) => out.delete(r));
  await page.clock.install();
  let stopped = false;
  const stop = async () => {
    if (!stopped) await stopClock(page);
    stopped = true;
  };
  const until = async (check, what) => {
    await stop();
    await expect.poll(async () => {
      if (!out.size) await page.clock.runFor(step);
      return check();
    }, what).toBe(true);
  };
  until.stop = stop;
  return until;
};

module.exports = { stopClock, pictureClock };
