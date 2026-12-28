---
title: "Device page: Device tab"
description: "Every row on the device page's Device tab: name, Wi-Fi, updates, the remote, setup, help, diagnostics and resets."
sidebar:
  order: 2.3
---

What's on the **Device** tab of [the device page](/using/device-page/).

## This panel

- **Name and address**
  - **Nickname**: give each panel a name, like "Living room" or "Garage", so you can tell them apart. Setup asks for it first, as [Where is this scoreboard?](/get-started/setup-device-page/#name-the-panel). The page's header and the browser tab show it, and so does the panel list in the iPhone app. Up to 32 characters (fewer with accents), and a full box takes no more; emoji are left out, and a name of emoji alone isn't saved. Clear the box to go back to the panel's own name. The nickname doesn't change the panel's network name, its addresses, its Wi-Fi hotspot or its name in Home Assistant.
  - **Your own address**: a second address that's easier to remember, like `scoreboard.local`. Type a name and tap **Save**; the panel checks that nothing else on your Wi-Fi uses it first. **Remove** takes it away. See [An address of your own](/using/wifi/#an-address-of-your-own).
  - **Your address**, **Original address** and **IP address**: the ways to open the device page. **Your address** shows once you have one.
  - **Show how to connect when the panel starts**: off unless you turn it on. When it's on, the panel shows its address for about 8 seconds after it joins Wi-Fi, then the scoreboard. Holding the top button shows the address any time, with a QR code for the device page.
- **Updates**
  - **Check for updates** asks the update server now. The line at the top says what it found, with **Install** when a new release is out. See [Firmware updates](/using/updates/).
  - **Install updates automatically**: off unless you turn it on. Installs a new release between 3 and 5 AM, never during a game the panel follows, or a race, a golf round or a bout on the Scoreboard.
  - **Follow beta** can show here too. Beta versions are test builds for test panels and can have bugs. Leave it off.
- **Wi-Fi**: the networks the panel remembers, in the order it tries them, with **Forget** for each. Forgetting the network the panel is on moves it to the next saved one right away. **Join another network** lists the networks the panel can see, and saves the one you tap or type, with its password, without taking the panel off its Wi-Fi, and offers to switch to it when it's in range. See [Wi-Fi](/using/wifi/#add-a-network-from-the-device-page).
- **Other panels**: how many Game Day panels are on your network. **See the panels** opens [the list](/using/device-page/#your-panels), where you can also search for one that's missing.

## Control it

- **Add a remote**, with no remote paired: tap it and press any button on the remote within 30 seconds to pair it. **Get one** opens the [WiZmote remote](/using/remote/) page.
- **Remote**, once one is paired: its status, **Pair a different remote**, **Unpair remote** and what buttons 1 to 4 show.
- **Home Assistant and webhooks**: the panel tells Home Assistant when your team scores by itself. Here you set the **Heads-up before the start** and an optional web address to post the same events to. See [Game events](/using/game-events/).
- **Light or dark page**: **Phone** follows your phone or computer's light or dark setting, or pick **Light** or **Dark**. It's saved in that browser only, so each phone can have its own. The picture of the panel stays black like the real one either way.

## Set up

- **Time zone** is used for kickoff times and the clock. While it follows your browser, opening the page from a browser in another zone moves the panel to that zone, and the page says **Timezone set** once the panel has it. A move the panel doesn't get is sent again a few seconds later. Tap **choose manually** to pick one from the list instead; the page then leaves it alone until you tap **follow this browser**. The list covers the US zones (Eastern, Central, Mountain, Arizona, Pacific, Alaska and Hawaii), Canada Atlantic and Newfoundland, British Columbia and Yukon, Alberta and Saskatchewan, Manitoba, Mexico City, UK and Ireland, Central Europe, Australia Eastern and UTC. A browser anywhere in the 50 states, Indiana and Kentucky included, gets the one that keeps its time; only the western Aleutian Islands have none. British Columbia, Alberta and Manitoba stopped changing their clocks in 2026, and those three zones stay on that time all year. If you use the phone app there too, keep it up to date: a version that doesn't know the three yet sets the old zone again, unless you picked yours by hand. A new panel starts on US Central.
- **Copy of your settings** is the backup. **Export settings** saves this panel's settings to a file, and **Import settings** loads a saved file back, onto this panel or another one. Wi-Fi networks, the WiZmote pairing and your pictures aren't in the file. See [Back up and restore settings](/using/backup/).
- **Run setup again** opens the setup walkthrough: Quick start or Make it yours, a screen at a time. It opens by itself the first time the page loads on a panel nobody has set up yet. See [Set up on the device page](/get-started/setup-device-page/).
- **Panel size**: only change it if you built your own panel. Click the picture that matches your panel, **128x64**, **64x64**, **192x64**, **256x64** or **128x128**. Two 64x64 panels side by side count as 128x64, and three as 192x64. On 256x64 and 128x128 there's also **Layout**, **One game, full screen** or **Game + other scores**, and on 128x128 **Serpentine**, for a build with one panel mounted upside down. Each change restarts the panel. If the page says **Device did not respond**, or that the panel didn't save the change, make it again. See [Panel sizes and layouts](/using/panel-sizes/).

## Help

### Is everything working?

What the panel can reach right now, one line each: **Wi-Fi**, **Internet**, **Scores from ESPN** and, once you've set a town, **Weather**. Each says **OK** or **Problem** and a few words on what to do, so you can tell a router problem from ESPN being down. When reads fail, the panel tells those two apart by checking whether anything else on the internet answers. Until it has, **Internet** says **Can't tell yet**. **Not read yet** means the panel has just started and nothing has come back so far. When the page can't reach the panel at all, there's one line, **The panel**, instead.

When the panel couldn't verify the server its scores, logos or forecast come from, a notice on the page says which. They still show. The page also says when the panel has no time because it couldn't verify the server it would take it from, and then no scores show until its clock is set. See [The device page says it couldn't verify a server](/help/troubleshooting/#the-device-page-says-it-couldnt-verify-a-server).

### Report a problem

**Report a problem** sends a problem report to Game Day support, with the panel's details, so you don't have to look anything up. Nothing goes until you press **Send**, and closing the box sends nothing.

- **Email** is where we reply.
- **What happened** is what the panel did or showed, and when.
- **Include recent log** (on to start) adds the panel's recent warnings and errors, such as why it couldn't join your Wi-Fi (the network's name is left out). Turn it off and the report goes without them. We'll help you either way.
- **What gets sent**, folded shut, shows the whole report in words: the panel's name, board and size, the firmware, the last restart, memory, chip temperature, Wi-Fi signal and drops, the last ESPN read, the mode, your favorites, any saved crash, the log lines and the level the log is kept at (the **Log detail** setting under [Diagnostics](#diagnostics)). **Show the raw report** shows it exactly as it goes, with your email and what you wrote.

After **Send**, the box says it's sent and that we reply by email within one business day. If it can't get through, it says why, keeps what you wrote, and **Send** becomes **Try again**. If support doesn't answer in time, the report may still have arrived, so look for our email before you try again. Closing the box while it says **Sending...** doesn't stop a report already on its way: open it again to see how the send ended. Until support answers, it says **Your earlier report is still sending...**. Once a report is in, the words you sent are cleared, so pressing **Send** again can't send the same report twice.

Your browser reads the report from the panel and sends it to support.gameday-scoreboard.com itself; the panel never sends it anywhere. [Privacy: Problem reports](https://install.gameday-scoreboard.com/privacy/#problem-reports) says what a report holds, what it never holds, and how long it's kept. A panel on firmware too old for reports says so in the box; update it, or email support.

### Suggest an idea

Opens **Help shape Game Day**, a box for an idea or a change you'd like: a new feature, or something about an existing one you'd do differently. A person reads every idea.

- **Your idea** is the only thing you have to fill in, up to 2,000 characters.
- **About** (optional) is the part of Game Day it's about, or **Something new** or **Not sure**.
- **Email** (optional) is so we can ask you about it, and tell you if it happens. It's never used for anything else.
- **Invite me to try ideas before they ship** (off to start) asks us to invite you to try rough versions of ideas in the Beta Lab.
- **Include my panel details** (on to start) sends the panel's firmware version and its board, like **firmware 2026.12.0 and board waveshare**. The line under it says exactly what goes. It never sends your Wi-Fi name or where you are. Turn it off and nothing about the panel is sent.

Tap **Send**. Your browser sends the idea straight to Game Day at ideas.gameday-scoreboard.com; it doesn't go through the panel. If it can't get through, the box says **Couldn't send. Try again in a minute.** and keeps your words, even if you close the box or reload the page.

The line shows only while your browser can reach Game Day's ideas service and it's taking ideas. With no internet, or when it's closed, it isn't in the list.

In the box, **Or try what's coming next in the Beta Lab** opens the Beta Lab, where you can try ideas and new features before they ship.

### Diagnostics

The numbers support may ask you for. **Last restart** says why the panel last restarted and when (power on, restart, update, crash, froze or a power dip), and **Trouble since power on** names any crash, freeze or power dip since it was plugged in. Under them are **Free memory** and **Free PSRAM**, the **Chip temperature**, **Power dips**, the **Last ESPN read** and the **Firmware** version and build. Under **Signal**, the panel's Wi-Fi signal, it draws the last day of signal, says when the signal is weak, and counts **Wi-Fi drops** with the cause of the last one. **ESPN data** is how much the panel has downloaded from ESPN since it started, for anyone on a capped internet plan.

**Log detail** sets how much the panel writes to its log: **INFO** normally, which keeps the log to what matters. When you're chasing a problem, or support asks for a log, set it to **DEBUG** for every ESPN read and network step. **WARN**, **ERROR** and **NONE** keep less. It goes back to INFO the next time the panel restarts. Home Assistant has the same setting as **Log Level**. A [problem report](#report-a-problem) says which level the log was kept at, so a report with no warnings shows whether the panel was quiet or set to keep errors only.

While a new release waits, **Diagnostics** also shows **Update ready on the ticker**: when the ticker last started saying so. See [Update ready on the ticker](/using/updates/#update-ready-on-the-ticker).

### Restart or reset

- **Reboot** restarts the panel and keeps everything. The page says it's restarting and reconnects when the panel is back.
- **Reset Wi-Fi** starts setup for 15 minutes and keeps the saved networks. **Factory reset** erases every setting, the saved networks and your pictures. Both restart the panel into setup, so the page can't follow it. See [The top button and resets](/using/buttons-and-resets/).

### FCC information

**Show on panel** puts the panel's model, FCC ID and FCC statement on its own screen for about 80 seconds, then the panel goes back to what it was showing. A panel that was switched off turns on for it and stays on. One that is dimmed or dark for the night lights up for it, then goes back to the night setting. See [FCC information](/fcc/).
