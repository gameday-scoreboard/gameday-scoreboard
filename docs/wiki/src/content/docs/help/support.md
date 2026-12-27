---
title: "Get support"
description: "How to reach Game Day Scoreboard support by email, what to include, and where DIY builders and bug reports go."
sidebar:
  order: 5
---

Try [Troubleshooting](/help/troubleshooting/) and [What the panel is telling you](/help/panel-messages/) first. Most problems have a fix there.

## Report a problem from the device page

The quickest way: open the panel's device page, go to the **Device** tab, and tap **Report a problem** under **Help**. Type your email and what happened, and tap **Send**. The report carries the panel's version, board, memory, Wi-Fi signal, last crash and recent warnings for you, and you see all of it under **What gets sent** before it goes. Untick **Include recent log** to leave the recent warnings out. Nothing is sent until you tap **Send**, and closing the form sends nothing. We reply by email within one business day. See [Report a problem](/using/device-page/#report-a-problem).

## Email support

For a Game Day Scoreboard you bought, email [support@gameday-scoreboard.com](mailto:support@gameday-scoreboard.com). We reply within one business day.

Include what you can of this:

- **What happened.** What the panel or the app was doing, and what it said on the screen.
- **The firmware version.** It's on the device page's Device tab, under **Diagnostics**, next to **Firmware**.
- **The controller.** The Game Day Scoreboard controller, or the board you built it on.
- **The panel size.** What **Panel size** on the device page's Device tab shows, like **128x64**.

A photo of the panel showing the problem helps too.

## Ask other owners

The [Game Day Scoreboard Discord](https://discord.gg/zvCpKDwKab) has a help channel, a place for ideas and channels for each sport. It's public, so for an order, a return or anything with your name or address in it, email us instead.

## Built your own, or found a bug?

Email support is for Game Day Scoreboards we sold. For a panel you built on a MoonHub75 board or your own ESP32-S3 board, open an issue on [GitHub](https://github.com/gameday-scoreboard/gameday-scoreboard/issues). Bug reports from any panel are welcome there.

Include the same details as above: what happened, the firmware version, the board and the panel size.

If the panel restarted by itself, it keeps a crash report until it's cleared, even across an unplug. Open `http://<your panel's address>/gameday/crash` in a browser, like `http://gameday-2f6a70.local/gameday/crash`, and paste what it shows into your email or issue. A `count` of 0 means it hasn't restarted unexpectedly.

For anything else, `http://<your panel's address>/gameday/report` gathers what we'd ask for in one page: the firmware version, the board, the panel size, how long it has been running, its memory, the Wi-Fi signal and recent drops, the mode and favorites, the crash report, and the panel's recent warnings and errors, with the log level they were kept at. That's the `level` number in the log part: 3 is INFO, the usual, 5 is DEBUG, 1 is ERROR and 0 is NONE. **Log detail** under Diagnostics (**Log Level** in Home Assistant) set to ERROR or NONE keeps no warnings, so an empty log with a 1 or 0 doesn't mean the panel was quiet. Only warnings and errors from the scoreboard's own parts and its Wi-Fi, update and web connections are kept, never the everyday lines that mention your weather town or the messages you show, and your Wi-Fi network names, IP and MAC addresses and any links other than ESPN's, sharing keys and all, are taken out of them. The page never includes your location, the panel's nickname, your message between games or your webhook. Read it over, then save it and attach it to your email or issue. The panel only shows this page when you open it and never sends it anywhere itself. **Report a problem** on the device page sends this same report from your browser, and only when you tap **Send**.

Built from source? `python3 scripts/crash_report.py <panel address>` in the firmware repo prints the same report and turns its addresses into file and line numbers, using the matching release's firmware or `--elf` for your own build.

## Returns, warranty and missing orders

Use the [return and warranty form](https://support.gameday-scoreboard.com/claim) for a Game Day Scoreboard you bought:

- **Return it for a refund** within 30 days of delivery. Ordered in November or December? You have until January 31, or 30 days from delivery, whichever is later.
- **Something's wrong with it**, covered for 1 year from the first delivery, also if it was a gift or you bought it used.
- **It didn't arrive**, if tracking says delivered and it isn't there, or it's late or stuck.

We reply by email within one business day. If it's covered, we email you a return label, so please don't ship anything before it comes. If it arrived broken or has a defect, the label is free. For a return for a refund, the label's cost comes out of your refund. You can also email [support@gameday-scoreboard.com](mailto:support@gameday-scoreboard.com) with your order number.
