---
title: "Device settings and help in the app"
description: "The app icon, setup, Wi-Fi, updates, the remote and smart home events in the Game Day app, and how to report a problem or send an idea."
sidebar:
  order: 4.4
---

This page uses Android's names. On iPhone some of them sit elsewhere: see [Where things are](/get-started/the-app/#where-things-are).

## App icon, setup, Wi-Fi and updates

**App icon** changes the Game Day icon on your home screen: it's under **App** on Android, and in **Settings**, under **Team logos**, on iPhone. **Stadium gold** is the standard icon, and there are seven more: **Floodlight white**, **Home and away**, **LED blue**, **Twilight**, **Midnight teal**, **Signal blue sky** and **Light mode**. Tap one to switch. On iPhone a message says the icon changed. On Android the change can close the app; open it again from the new icon.

**Copy diagnostics** puts what support needs on the clipboard to paste into an email. It never includes passwords.

On Android, **Device > Run setup again** goes through setup again. Once the panel runs firmware with setup on its device page, it opens **Quick start** or **Make it yours**, with **Use my location** on **Where's home?**. On older firmware it opens the walkthrough from setup: your teams, what the panel shows, the ticker and switching, and the timezone. See [Set up your panel](/get-started/setup/).

:::note[Coming in the next app update]
On iPhone, once the panel runs firmware with setup on its device page, **Walk through the settings again** opens **Quick start** or **Make it yours**, with **Use my location** on **Where's home?**. See [Set up your panel](/get-started/setup/).
:::

On Android, setup uses the panel as its second screen: each choice shows on the panel as you make it, the same as setup on the device page. Moving the **Brightness** slider changes the panel while your finger moves. **Where's home?** starts with a big **Use my location** button and a smaller **Type a city instead** under it. Once your location finds your town, the app asks **Add all 5?** (the number of home teams it found) while the panel shows their logos, and **Add all** adds them in one tap. On the demo panel, a line at the bottom of setup says what its screen shows. See [What the panel shows during setup](/get-started/setup-device-page/#what-the-panel-shows-during-setup).

:::note[Coming in the next app update]
On iPhone, setup uses the panel as its second screen too.
:::

**Add network** under **Wi-Fi networks** lists the networks the panel can see, strongest first, with how strong each signal is, as on the device page. It leaves out the network the panel is on and marks the ones it already knows **Saved**. Tap one to fill in its name, then enter the password, or leave it blank for an open one. Type the name of a hidden network instead. **Look again** looks once more. The list shows once the panel runs firmware that sends it. See [Wi-Fi](/using/wifi/#add-a-network-from-the-device-page).

**Forget** on the network the panel is on says what happens before you confirm: the panel moves to your next saved network now, or stays on it if it's the only one. The move needs firmware that does it. A panel that hasn't updated yet stays connected until it restarts. See [Wi-Fi](/using/wifi/).

On Android, **Panel size** is one row showing the size, like **128x64**. Tap it to see four: **128x64**, **64x64**, **256x64** and **128x128**. Change it only if you built your own panel. Go by the total size: it doesn't matter how many panels make it. On **256x64** or **128x128**, **Layout** picks **One game, full screen** or **Game + other scores**. On **128x128**, turn on **Serpentine** if one panel is mounted upside down because the HUB75 cable between them is short. Each change asks first, then restarts the panel. If the panel doesn't save a change, the app says **The panel didn't save that change, so it isn't restarting. Try again.** Only on a panel set to 64x64, the hint under **Live pictures** adds "On a single 64x64 panel, only the win chance chart at halftime and the final." and the one under **Team records** adds "Not on a single 64x64 panel." The demo panel can switch to every size. See [Panel sizes and layouts](/using/panel-sizes/).

:::note[Coming in the next app update]
On Android, a panel on firmware newer than v2026.12.1 also has **192x64**, for three 64x64 panels side by side, in **Panel size** and in setup. It has no **Layout**.
:::

:::note[Coming in the next app update]
On iPhone, **Matrix** becomes **Panel size**, with the same four sizes, **Layout** and **Serpentine**.
:::

:::note[Coming in the next app update]
On iPhone, a panel on firmware newer than v2026.12.1 also has **192x64**, for three 64x64 panels side by side, in **Panel size** and in setup. It has no **Layout**.
:::

:::note[Coming in the next app update]
On iPhone, **Device** comes in groups. Each row shows its setting, like the firmware version or the Wi-Fi network, and opens a short page:

- **This panel**: **Name**, with **Rename**, then **Home** (your town and time zone) and **Updates**.
- **Connections**: **Wi-Fi networks**, with the panel's address and **Network name** at the top, then **Remote** and **Home Assistant and webhooks** (what was **Game events**).
- **Keep it safe**: **Copy of your settings** (what was **Backup**), and **Run setup again**, which is what **Walk through the settings again** was.
- Then **Panel size**, **Panel health** (what was **Diagnostics**, now with **Log detail**), **Restart and reset**, **Show how to connect when the panel starts** and **FCC information**.

**Teams** has one **Two teams at once**, after **When favorites play**, with **Switch every** under it while the panel takes turns. It's the same timer as **Switch every** in **Live games**, so changing one changes both. **Teams > Live games** says where to find **Two teams at once**.
:::

On Android, when **Check for updates** in **Device > Updates** can't reach the update server, the app says **Could not reach the update server. Try again in a minute.**, as the device page does. The firmware line under it says the same until a check gets through, and reads **Checking for updates** while a check runs. An update the panel already found still shows there with **Install**. A check on a slow connection can take up to a minute. The panel needs firmware that tells the app how the check went. On the demo panel every second check fails, so you can see both. See [Firmware updates](/using/updates/).

:::note[Coming in the next app update]
On iPhone, **Check for updates** says when it can't reach the update server too, instead of **You're up to date**.
:::

:::note[Coming in the next app update]
On iPhone and Android, **Device > Home** has three more timezones: **British Columbia and Yukon**, **Alberta and Saskatchewan**, and **Manitoba**. British Columbia, Alberta and Manitoba stopped changing their clocks in 2026, and these stay on the same time all year. A panel that follows your phone gets the right one when you open the app there.

The panel needs firmware that has them. Until then the app sets the closest US timezone, which can be an hour slow in winter: US Pacific for British Columbia and Yukon, US Mountain for Alberta, and US Central for Manitoba. A phone in Saskatchewan gets US Central. If you pick one of the three by hand, the app says it needs newer firmware and which timezone the panel is on for now.
:::

:::note[Coming in the next app update]
On Android, when an update's download fails, the app says so within about 10 seconds: **The update didn't install.**, with the version the panel is still on. Tap **Install** to try again.
:::

:::note[Coming in the next app update]
On iPhone, if an update starts but doesn't install, for example because the download broke, the app says **The update didn't install**, with the version the panel is still on, within about 10 seconds, and you can tap **Install** again. A panel that does restart for the update shows **Restarting** until it's back.
:::

## Remote and smart home events

**Remote** has the device page's picker for each of buttons 1 to 4 (**Buttons 1 to 4** on iPhone, **Remote buttons** on Android): **Its own favorite**, a favorite team, a sport, a playlist, **All favorites** or **Nothing**. A button on its own favorite says which favorite that is, and one whose team, playlist or sport is gone says which favorite it plays for now. While a WiZmote is paired, your favorites and playlists show the buttons set to them. See [The numbered buttons](/using/remote/#the-numbered-buttons). They show once the panel runs firmware with the pickers.

The pickers group their choices by sport, as on the device page: your playlists first, then under each sport **All NFL live games** for each league, **My football teams**, your favorites in that sport, and **Another NFL team...**, which opens every team in that league. A team that isn't one of your favorites goes on the button only: **Favorites** marks it **Button only**, and tapping it in **Add a favorite** makes it a full favorite. With 16 favorites already, the app says your favorites are full and leaves the button as it was. While a league button is in use, **Home** says so under **Live games**. See [One league's live games](/using/remote/#one-leagues-live-games) and [A team on a button only](/using/remote/#a-team-on-a-button-only). They show once the panel runs firmware with those choices.

The pickers also offer **Live games**, after **All favorites**: a press switches the panel to Live games with the leagues it already has (see [The numbered buttons](/using/remote/#the-numbered-buttons)). It shows once the panel runs firmware with that choice.

The pickers also offer the pages under **Showing**, after **Nothing**: **Scoreboard**, **Clock**, **Smart board** and **Effects**. A press puts the panel on that page. Picking **Effects** saves the effect the panel is set to right then, and the picker shows it with its palette, like **Effects: Rain, Ocean**. Tap **Change** under that button to open its own **Effect**, **Palette**, **Speed** and **Intensity**. Changing them changes only the button, not what the panel is playing now. Tap **Done** to close them. See [The numbered buttons](/using/remote/#the-numbered-buttons). They show once the panel runs firmware with those choices.

The pickers also offer your [effect playlists](/using/effects/#effect-playlists) under **Showing**, after **Effects**, each by name, like **Effect playlist: Party**. Only effect playlists with effects in them are listed. See [A button that plays an effect playlist](/using/remote/#a-button-that-plays-an-effect-playlist).

:::note[Coming in the next app update]
On iPhone and Android, the pickers also offer **Keep score** under **Your own games**: a press starts a game of your own on the panel. The line under the button says what the remote does until the game ends. It shows once the panel runs firmware with [Keep score](/using/keep-score/#from-the-wizmote).
:::

**Device** also has **Smart home events** (**Game events** on iPhone): how long before your game starts the panel sends its heads-up, a web address on your network the events also go to, and **Send a test event**. See [Game events for your smart home](/using/game-events/).

:::note[Coming in the next app update]
On Android, once the panel's firmware can tell it, **Send a test event** says when Home Assistant isn't connected. The line under the web address says when the panel couldn't save the address or the heads-up, and when it was too low on memory to post the last event. After a failed save, press **Save** to try again.
:::

:::note[Coming in the next app update]
On iPhone, once the panel's firmware can tell it, **Send a test event** says when Home Assistant isn't connected. The line under the web address says when the panel couldn't save the address or the heads-up, and when it was too low on memory to post the last event. After a failed save, tap **Save** to try again. To see these on the demo panel, tap **Break the demo's smart home events** in the menu under its name.
:::

## Report a problem and get help

On Android, **App > Help** has **Report a problem**, after **Email support**, for the panel you're looking at. It has **Email**, **What happened**, **Include recent log** (ticked to start) and a folded **What gets sent**; tap **Send** to send it. **What gets sent** opens the panel's report in plain words, with **Show the raw report** for exactly what goes. Untick **Include recent log** to leave the panel's recent warnings out. Nothing goes until you tap **Send**, and leaving the page sends nothing. On the demo panel, **Send** sends nothing. It needs firmware v2026.12.0 or newer on the panel; on older firmware the page says to update. See [what a report holds](https://install.gameday-scoreboard.com/privacy/#problem-reports).

:::note[Coming in the next app update]
On Android, when the panel doesn't answer, the top of **Report a problem** says its report couldn't be read, with **Read it again**, and **Send** becomes **Email support**: it opens an email to support with what you typed and your phone's diagnostics. With no mail app on the phone, it copies them for you to paste.
:::

:::note[Coming in the next app update]
On iPhone, help has **Report a problem** too, after **Email support**. When the panel doesn't answer, the top of the page says its report couldn't be read, with **Read it again**, and **Send** becomes **Email support**: it opens an email to support with what you typed and the app's details, which you see before it goes.
:::

On Android, **App > Help** also has **Return or warranty claim**.

:::note[Coming in the next app update]
On iPhone, help has **Return or warranty claim** too, and in both apps help has a link to our **Discord**.
:::

## Help shape Game Day

On Android, **App > Help** starts with **Help shape Game Day: Suggest an idea or a change**, while we're taking ideas. It's one box for any idea, about the panel or the app:

- **Your idea** is the only thing you have to fill in.
- **About** picks what it's about, like the ticker or big plays, or **Something new** or **Not sure**.
- **Email** is optional, so we can ask you about it and tell you if it happens. It's never used for anything else.
- **Invite me to try ideas before they ship** asks us to invite you to the Beta Lab when your idea gets a first version there.
- **Include my panel details** is ticked to start with, and lists exactly what goes with your idea: the app's version, and your panel's firmware version and board. Your Wi-Fi name, address and location never go. Untick it to send none of them.

Tap **Send**. If the idea can't be sent, the app says so and keeps everything you wrote, so you can tap **Try again**. The line under the box, **Or try what's coming next in the Beta Lab.**, opens the Beta Lab in your browser.

Under that, on a panel whose firmware has previews, **Try it on my panel** lists what's on the Beta Lab's shelves in your panel's size, with **Stop** to end one early. See [Try it on my panel](/get-started/app-panels/#try-it-on-my-panel).

:::note[Coming in the next app update]
On iPhone, help starts with **Help shape Game Day** too.
:::
