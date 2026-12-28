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

module.exports = { stopClock };
