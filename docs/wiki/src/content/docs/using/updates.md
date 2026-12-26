---
title: "Firmware updates"
description: "How the panel checks for new firmware and tells you about it, installing an update from the device page, and installing updates automatically overnight."
sidebar:
  order: 13
---

The panel updates its own firmware over Wi-Fi. There is nothing to plug in. What changed in each release is on the [What's new](/changelog/) page.

## How the panel checks

When it starts, the panel checks for a new release once its first scores and logos are in, or 2 minutes after it starts if that takes longer, and then every 6 hours. **Check for updates** on the device page's Device tab checks right away.

The update section is in the **Panel** box at the top of the **Device** tab: **Check for updates**, the **Firmware** line with what the panel found, then **Install updates automatically** and **Follow beta**.

<img src="/updates/device-tab-firmware.png" alt="The device page on a phone, on the Device tab. The Panel box shows the panel's nickname, address and name, a Check for updates button, a Firmware line that says You're up to date, v2026.12.2, with a Release notes link, and the switches Install updates automatically and Follow beta, both off." width="420" height="640" style="width:320px;max-width:100%;height:auto;border-radius:6px">

The **Firmware** line under it says what it found:

| The box says | What it means |
| --- | --- |
| **You're up to date** and the version | The panel runs the newest release. |
| **Update available** and the version | A newer release is out. The box lists what's in it, with a **Release notes** link, and shows an **Install** button. |
| **You're ahead of the latest release** | The panel runs something newer than the published release, like a test build. Nothing to install. |
| **Not checked yet** | The panel hasn't heard from the update server since it started. The line shows the version the panel runs. Tap **Check for updates**. |

If the check can't reach the update server, the page says **Could not reach the update server. Try again in a minute.** The **Firmware** line says it too, until a check gets through. A check on a slow connection can take up to a minute, and the button says **Checking** until it ends.

If the panel reaches the server but can't verify it's the real one, it installs nothing and the page says **Couldn't verify the update server, so nothing was installed.** See [The device page says it couldn't verify a server](/help/troubleshooting/#the-device-page-says-it-couldnt-verify-a-server).

In the Game Day app on iPhone, the update section is in **Settings > Device**, in the **Panel** box: **Check for updates**, the line with what the panel found, **Install updates automatically** and **Follow beta**.

<img src="/updates/app-iphone-device.png" alt="The Game Day app on an iPhone, on Settings > Device. The Panel box shows the nickname Game room, the address and name, Firmware v2026.12.1, a Check for updates button, a line that says You're up to date, v2026.12.1, and the switches Install updates automatically, on, and Follow beta, off." width="560" height="1218" style="width:280px;max-width:100%;height:auto;border-radius:6px">

On Android, the update section has a page of its own: tap **Updates** on the **Device** tab. The row shows the version the panel runs, with **automatic** after it while **Install updates automatically** is on. The page has **Check for updates**, the line with what the panel found, **Install updates automatically** and **Follow beta**.

<img src="/updates/app-android-updates.png" alt="The Updates page of the Game Day app on an Android phone: a Check for updates button, a line that says You're up to date, v2026.12.1, and the switches Install updates automatically, on, and Follow beta, off." width="440" height="978" style="width:280px;max-width:100%;height:auto;border-radius:6px">

:::note[Coming in the next app update]
On iPhone, the update section gets the same page of its own, under **Updates** on the **Device** tab.

<img src="/updates/app-iphone-updates.png" alt="The Updates page of the Game Day app on an iPhone: Firmware v2026.12.1, a Check for updates button, a line that says You're up to date, v2026.12.1, and the switches Install updates automatically, on, and Follow beta, off. The Device tab is picked at the bottom." width="440" height="957" style="width:280px;max-width:100%;height:auto;border-radius:6px">
:::

## Update ready on the ticker

When a new release is out, the panel says so on its ticker: **Update ready: open the Game Day app**, in front of the usual line.

- It shows for an hour a day. The hour starts at 5 PM in the panel's timezone, or the first time after that the ticker is on screen: later if a game the panel follows is live, the panel is off, or another page is up, like **Flights** or a golf round. A panel that is only on for its games says it as it comes on for one after 5 PM.
- It never shows during a live game, including the moment Live games moves from one game to the next.
- It goes away once the update is installed.
- With **Install updates automatically** on, the panel doesn't show it, since it installs the update overnight by itself.

A release that fixes something broken, like scores that stopped after an ESPN change, is marked important. The ticker then says **Important update ready: open the Game Day app**, and the **Firmware** line on the device page's Device tab says **Important update** and the version, with **It fixes something broken, so install it when you can.** The Game Day app says the same on its update badge.

**Diagnostics** on the device page has a row **Update ready on the ticker** while a release waits: when the ticker last started saying so, or that it hasn't yet since the panel restarted. A panel with **Install updates automatically** on says the ticker doesn't show it.

## Installing an update

Is the panel in Home Assistant? Update Home Assistant to 2026.9 or newer before you install anything newer than v2026.12.1 on the panel. An older one removes the panel's entities and adds them again, and helpers you built on them delete themselves. See [Update Home Assistant before the panel](/using/home-assistant/#update-home-assistant-before-the-panel).

1. Open the device page and tap **Install** next to **Firmware** on the Device tab.
2. Confirm. The panel downloads the update and restarts.

While it installs, the box says **Installing** and the version, with **Keep the panel powered. It reboots when done and this page reconnects.** Leave the panel plugged in until it's back. The page reloads by itself once the panel answers on the new version.

A slow connection is fine: the download can stall for up to 20 seconds at a time and carry on where it stopped. If the power goes out or the download fails partway through, the panel keeps running the firmware it had. A new version only starts once it's fully downloaded and checked. If the download fails and the panel stays on, the page says **The update didn't install. Try again.** and the box shows **Install** again.

You can install an update at any time, during a game too. Your team, favorites and settings stay as they were.

## Install updates automatically

**Install updates automatically** on the Device tab is off unless you turn it on. With it on, the panel installs a new release by itself overnight:

- only between 3 and 5 AM in the panel's timezone
- each panel at its own minute in the first hour, so a house with several panels doesn't download all at once
- never while a game the panel follows is live, or while an [F1](/using/f1/) session, a [golf](/using/golf/) round or a [UFC](/using/ufc/) bout is on the Scoreboard: it waits, and the second hour leaves room for a late game to finish
- only with the panel online: it reads the release feed again first, unless it read it in the last two hours, and installs on that answer. If the network is down at its minute, it reads the feed as soon as the network is back, and if the feed doesn't answer, it asks again every 10 minutes until 5 AM, so a router that restarts at night doesn't cost the night
- one try a night; if that try fails, it tries again the next night

With the switch off, the panel still checks and the device page tells you when an update is out, but nothing installs until you tap **Install**. Home Assistant has the same switch; see [Home Assistant (optional)](/using/home-assistant/).

## An update that didn't take

If a new version crashes as it starts, the panel goes back to the firmware it had. It remembers that version (only when the new version was fully installed; a download cut off partway, or a power cut, brownout or power glitch in the new version's first minute, doesn't count against it) and doesn't install it on its own again, so it never restarts into the same bad update every night. A later release still installs, and **Install** on the device page still tries the one that failed.

The **Firmware** line says when this happened: **The update to** a version **didn't take and the panel went back to** the version it runs now, with **Install tries it again.**

## Beta versions

Beta versions are test builds of the next release, for test panels. They can have bugs. Panels you own run the published releases. **Follow beta** on the device page's Device tab switches a panel to them.

1. Open the device page and tap **Device** at the bottom.
2. Turn on **Follow beta**, under **Install updates automatically** in the **Panel** box. The panel looks for the newest beta right away.
3. Tap **Check for updates** if the **Firmware** line doesn't show a beta yet. When one is out, it says **Update available** and the beta's version, with an **Install** button.

In the Game Day app, **Follow beta** is the last switch of the update section, under **Install updates automatically**. The pictures under [How the panel checks](#how-the-panel-checks) show where it is on iPhone and Android.

<img src="/updates/follow-beta.gif" alt="A short clip of the Panel box on the Device tab. Follow beta is turned on, then Check for updates is tapped. The button says Checking, and the Firmware line changes from You're up to date, v2026.12.2 to Update available: v2026.12.3-beta.3274, with an Install button and You have v2026.12.2." width="520" height="396" style="width:420px;max-width:100%;height:auto;border-radius:6px">

After the panel updates to a new beta, the device page shows a **New beta** box with what's new and a few things to try. **Got it** closes it, and it comes up once for each beta in each browser. **Something's broken** opens **Report a problem**. The box needs the internet, and panels with **Follow beta** off never show it.

:::note[Coming in the next app update]
On iPhone and Android, the app shows the same **New beta** list the first time you open it on a panel that updated to a new beta. It comes up once for each beta on each phone. **Something's broken** opens **Report a problem** under **App**.
:::

A beta carries the number of the release it's building toward, then `-beta.` and a build number: 2026.12.2-beta.3260 is build 3260, a beta of 2026.12.2. The build number keeps counting up from one beta to the next and never starts over at 1, so a big number is normal, and a later beta always has a bigger one. Turn **Follow beta** off and the panel stays on its beta until that release comes out, then installs it like any update.
