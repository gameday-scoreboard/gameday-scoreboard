---
title: "The device page"
description: "The web page your panel serves: its live picture, which you can tap to change what it shows, the Home tab, a search for settings, and what is on the Teams, Display and Device tabs."
sidebar:
  order: 2
---

Every panel serves its own web page. There are three ways in:

- **Scan the code.** Hold the button on top of the scoreboard for about 1.5 seconds and point your phone's camera at the QR code the panel shows. Right after setup on the hotspot page, the panel shows that code by itself.
- **Type the name.** On any phone or computer on the same Wi-Fi, open the panel's `gameday-xxxxxx.local` name, with your panel's six characters, like `gameday-2f6a70.local`.
- **Type the IP address**, if your phone won't open `.local` names. The same button hold shows both under the code. See [Wi-Fi](/using/wifi/) for more on the address.

There is nothing to install and no account. The Game Day app shows the same settings, so a change in one shows up in the other.

The page needs a browser from the last few years: iOS or iPadOS 14.5, Safari 14.1 on a Mac, or a version of Chrome, Edge or Firefox from the end of 2020 or later. On an older one, parts of it are off the screen, or it stays blank or on **connecting**: open it on a newer phone, tablet or computer.

It works with no internet connection except for what your browser reaches itself: the team logos, the **On now** list and the golfer search from ESPN, a new release's full notes from GitHub, and [Report a problem](/using/device-page-device/#report-a-problem) and [Suggest an idea](/using/device-page-device/#suggest-an-idea), which go to Game Day.

A change is saved on the panel the moment you make it, from the page, the app, Home Assistant or the remote, so you can unplug the panel right after and it comes back with the change.

A website open in the same browser can't use the page or change your panel: the panel refuses requests from websites.

Everything on the page is a web request to the panel, so a script or a command on your computer can make the same changes. See [Local API](/using/local-api/).

## Getting around

The page has four tabs, the same as the Game Day app: **Home**, **Teams**, **Display** and **Device**. A Waveshare board with a storage area has a fifth, **Pictures**, between **Teams** and **Display**: your [picture library](/using/pictures/#the-picture-library). On a phone the tabs sit in a bar at the bottom of the screen; on a computer they're under the panel's name at the top.

**Home** is what you use every day. **Teams**, **Display** and **Device** are each a short list, and every line in the list says what it's set to now, like **Night schedule: 11 PM to 7 AM, dim**. Tap a line to open its page. On a phone, the link at the top of that page takes you back. On a computer the list stays on the left, with the open page beside it.

A line shows only when your panel can use it. A single 64x64 panel has no **Games at once**, for example, and **Remote** takes the place of **Add a remote** once you've paired one.

The open tab and page are kept in the address, so a reload stays where you were, and your browser's Back button works.

What's on each tab:

- **Home**: [on this page](#home), below.
- **Teams**: [Teams tab](/using/device-page-teams/).
- **Display**: [Display tab](/using/device-page-display/).
- **Device**: [Device tab](/using/device-page-device/).

### Find a setting

The magnifying glass at the top opens **Find a setting**. Type what you want to change in your own words, like "dark", "confetti" or "ticker". The list under the box shows each setting that fits, where it is and what it's set to. Tap one to go right to it. Type a team that isn't one of your favorites and the first line offers to add it.

### The header

The top of the page shows the panel's name, or its nickname if you gave it one. It shrinks into a slim bar as you scroll down. A red **Not answering** pill shows next to it only while the page can't reach the panel.

With another Game Day panel on your network, a button at the right end of the header says how many there are, like **4 panels**. It opens [Your panels](#your-panels). With just one panel there's no button.

### Your panels

The list has a card for every Game Day panel on your network, this one first with **You're here** beside its name:

- **A picture** of what its screen shows right now, a new one every few seconds. It says **Screen off** while the panel is off, and **Playing an effect** on Effects, which can't be copied.
- **Its name**, the nickname if you gave it one, or **Game Day** and its six characters if you didn't, with what it's showing under it: the game and score, the weather, the clock.
- **Its addresses**, the IP address and the `gameday-xxxxxx.local` name. Tap one to copy it.
- **Its size and firmware version**, or **Update ready** when a newer one is out.
- **A power button**, the same as **Panel on** on that panel's own page.

The **Link scoreboards** switch under the list has them all [split the live games and celebrate together](/using/team-up/), or each work alone again.

A neighbor's panel on the same Wi-Fi shows up here too. Switch it off when Home asks to link them, and the list says **Not yours** on its card: the **Link scoreboards** switch, **Turn all off** and the count leave it alone. **It's mine** on the card brings it back in. Each browser remembers this for each panel's page, and a card you tap takes it along to that panel's page.

Tap a card to open that panel's page, on the tab you were on. **Turn all off** at the top turns every panel off at once, and **Turn all on** turns them back on.

A panel that stops answering stays at the end of the list, with **Not answering** and when it was last seen, so you can tell an unplugged one from a missing one. **Remove** takes it off the list; it comes back by itself if it answers again.

The panels find each other, and the page puts together what each one has found with the ones your browser has seen before. A new panel shows up within a few seconds of joining your Wi-Fi. If one is missing:

- Its firmware may be older than this list. Open its own page once and update it.
- Your Wi-Fi may not let devices look for each other, as some routers and access points don't. **Search the whole network** at the bottom of the list asks every address on the panel's network, about 250 of them, and takes around 15 seconds. The browser remembers what it finds.
- It may be on another network, like a separate [IoT network](/using/wifi/#iot-network-iot-vlan-or-iot-subnet). The search looks only at the network this panel is on.

Only pages on your home network can read the list or use its buttons; a website can't.

## Home

### The live picture

Home opens with a live picture of the panel's screen, drawn as LED dots: the game, the clock, the planes on Flights, the sky on Weather. The line under it says **Live from your panel**. The picture is new about every 2 seconds on the Scoreboard and about twice a second on every other screen. The page asks for it only while Home is open in front of you, and the panel stops sending once nobody has looked for 30 seconds. The dots shrink to fit, so a 256x64 screen shows whole on a phone.

**Tap a part of the picture to change it.** Tap a team to pick your teams, the clock or the field to change what's drawn there, or the bottom line to choose what scrolls. The same parts are buttons under the picture. Back brings you home again, with the picture at its full size and ready for the next tap.

| On the panel now | Tap | It opens |
| --- | --- | --- |
| One live game | A team | **Your teams**, or **Leagues** while you follow Live games |
| | The score | **Games at once** |
| | The clock or the field | **Clock and field**, which is [Field and win chance](/using/device-page-display/#field-and-win-chance) |
| | The bottom line | **Line at the bottom** |
| Two or four games at once | The games | **Games at once** |
| | The bottom line | **Line at the bottom** |
| The next game, a final, or what's between games | The picture | **What takes turns** |
| | The bottom line | **Line at the bottom** |
| F1, Golf or UFC | Anywhere | That sport's page |
| Clock | Anywhere | **Clock**, with its [looks](/using/device-page-display/#the-other-screens). **Time zone** is a button under the picture |
| Weather, Flights, Effects or Smart board | Anywhere | That screen's settings |
| A message you put up from this page | Anywhere | **Show a message** |
| A picture you put up from this page | Anywhere | **Pictures** |
| A game you're keeping score of | Anywhere | The scorekeeper |
| Nothing, the screen is off | Anywhere | **Night schedule** |

With several games, the next game or a final up, **Your teams** is a button under the picture only. If your panel can't use a part, as with **Games at once** on a single 64x64 panel, its button isn't there and that spot opens your teams.

The picture isn't always live:

- **Not live: waiting for your panel** means the panel has missed two reads in a row, so you're looking at the last picture. If it stays gone, the picture dims and says **Panel not answering since** and a time, until it answers again.
- **On your panel now, with an old score** means the picture is live but the panel hasn't been able to read ESPN three times in a row, or it's on a Wi-Fi that wants you to sign in on a web page.
- **The panel's screen is off** shows while **Panel on** is off or the night schedule has the screen dark.
- Effects can't be copied, so the page names the one that's playing, like **Playing the Matrix effect**, and the next one as soon as an effect playlist moves on.

Until the first picture arrives, the page draws the score itself: both logos, the score, the clock and the bottom line, with **UPCOMING**, **LIVE**, **FINAL** or **NO GAME** above it. The last play shows under the bottom line whenever that line doesn't already have it, like with **Last play** off. A panel on older firmware that can't send its picture keeps that drawn score, and on other screens the page names what's up, like **Showing flights**. When the score may be old, its corner says why: **Waiting on ESPN** or **Can't get online**. With no game it says why, like **No live games right now** or **Waiting on ESPN**, in the panel's own words, and what to do under it. See [Panel messages](/help/panel-messages/).

### Under the picture

- **Panel on** turns the panel's lights on or off.
- **Brightness** is shown as a percent.
- **Refresh** reads your teams from ESPN again right away. Use it when the score looks wrong, for example after a game moved. Home Assistant calls it **Refresh Now**. The Game Day app calls it **Refresh** on iPhone and **Refresh scores** on Android.

:::note[Coming in the next app update]
The Android app calls it **Refresh** too.
:::

A line by the picture says **Running warm** or **Power dipped** while the panel shows that mark in its corner, with one sentence on what to do and no button. The panel stays at your brightness for both, so there is nothing to clear. See [Heat and power protection](/using/brightness-and-clock/#heat-and-power-protection).

During the [night schedule](/using/brightness-and-clock/#night-schedule)'s hours, the page says what the panel is doing. With the panel dimmed, a line says **Night mode until** and the time it ends. While a live game, race, round or bout of yours has it at normal brightness, the line says **Night mode paused**. With the screen off, the line under **Panel on** says **Screen off for the night, until** that time.

**Turn on for tonight** turns night mode off until the next start time, and the line then says **Night mode off until** that time, with **Back to night mode** to go back to the schedule.

When something is wrong, a line above the picture says what, like **Can't get online** or **Waiting on ESPN**, the same words the panel shows, and what to do. **Your internet is fine** shows only once the panel has checked that it is. **Check the connection** opens [Is everything working?](/using/device-page-device/#is-everything-working).

### Link your scoreboards

With two or more panels that aren't linked yet, a card asks whether to link them. **Link them** turns on [Link scoreboards](/using/team-up/) for the ones you leave switched on, so each shows a different live game and your team's big scores run from one to the next. **No thanks** puts the card away for good, on every phone. You can still link them later with **Link scoreboards** in [your panels](#your-panels).

### Choose what to show

**Choose what to show** says what is on the panel now and lists everything you want it to show, in order: screens (**Scoreboard**, **Clock**, **Weather**, **Flights**, **Effects** and **Smart board**) and your own pictures. **+ Add** puts another one in the list, and the panel goes round them, each up for the time under its name. Tap one's picture to keep just that one up, and the play button to go on. With one thing in the list, it stays up. See [Your own rotation](/using/rotation/).

The screens' pictures are examples, so the clock, the scores and the rows on your panel are your own. The Game Day app, and **Select Page** in Home Assistant, put one screen up. See [Brightness and the clock](/using/brightness-and-clock/).

While any screen but the Scoreboard stays up, a line under the list opens that screen's settings, like **Weather settings**. They're on the Display tab too, whatever the panel shows.

**Weather** and **Flights** need your town. With no town, a box asks **Where's the panel?**: type a ZIP code or a town and tap **Show weather** (or **Show planes**). A town the panel found by itself asks **Is this your town?** with **Yes** and **Change**. Once it's set, the town shows with a **Change** button. See [Weather](/using/weather/#set-your-town). A line under the picture says what the screen is doing, like **Weather · Coppell, Texas · 71°F and cloudy · updated 1 min ago** or **Flights · 8 planes nearby, from adsb.lol, read 20 s ago**.

**When your team plays** says whether a game takes over from Weather, Flights or your list, and opens the page where you change it. While a game has taken over from Weather or Flights, **Back to Weather now** (or Flights) goes back early. From your list, tap a picture in it instead.

**F1**, **Golf** and **UFC** aren't under **Choose what to show**: they're sports you follow, set up on the Teams tab, and the Scoreboard puts them up while they're on. See [F1](/using/f1/), [Golf](/using/golf/#the-golf-page) and [UFC](/using/ufc/).

### Do something now

Four buttons for right now. None of them changes a setting.

#### Keep score

Turns the panel into the scoreboard for a game of your own, like cornhole or ping-pong. It opens the scorekeeper, which fills the phone until you're done: pick the game, name the two sides and tap **Start the game**, then tap a side when it scores. While a game is on, **Keeping score** at the top of Home shows the score, with **Back to the game**. See [Keep score](/using/keep-score/).

#### Show a message

Puts your words over whatever the panel shows, like a banner, for **Seconds on screen** (10 to start). **Show** puts it up and **Take down** takes it down early. See [Your own messages](/using/messages/#show-a-message-now).

#### Show a picture

On a panel with a [picture library](/using/pictures/#the-picture-library), opens the Pictures tab, where **Show now** puts a photo or GIF on the panel. On any other panel the button is **Add a picture**, and opens **Pictures** on the Display tab, where a picture you add takes a turn between games.

#### Celebrate

Plays a score celebration on the panel right away, the same one as **Try it** under [Celebrations](/using/device-page-display/#celebrations).

### The Scoreboard follows

Two choices pick what the panel follows: **Favorite teams** (only the teams you pick) and **Live games** (games on right now, in leagues you pick). See [Show: Favorite teams, Live games](/using/modes/).

The line under them says why the panel shows what it shows, like **None of your teams are playing. Showing their next games.** or **Dallas Cowboys are on**. With no favorites it offers **Add a team**. With [playlists](/using/playlists/), **Playing** picks the one the panel plays, and it has a row for each sport in your favorites (see [A row for each sport](/using/playlists/#a-row-for-each-sport)). With a playlist that holds [sports](/using/playlists/#sports-in-a-playlist) playing, the line names it and its sports, like **Playing your Sunday playlist: live NFL games, and its teams while they play**.

Under that, **Your teams** (or **Leagues** in Live games) and **Games at once** show what they're set to and open their pages.

While the panel shows another screen, all of this folds into one line, like **Your teams and Live games wait down here while Weather is up.** **Back to scores** puts the Scoreboard back on the panel.

### Up next

In Favorite teams, the **Up next** list has one row per favorite: the live score, the final, or the next kickoff and channel. The row the panel is showing now is highlighted. **No game scheduled** means ESPN lists no game for that team, and **Not checked yet** means the panel hasn't read that team from ESPN yet.

## Under every tab

The bottom of the page shows the firmware version, a link to the source code, where the scores come from, and the copyright line and license. **GPLv3** links to the license notice.

## If a change doesn't save

- **Device did not respond** means the panel didn't answer. The switch, dropdown, number, slider, time or day goes back, and the page reads the panel again a moment later. The panel may have taken the change, so look at the setting first, and make it again only if it isn't there. The page waits 8 seconds for an answer, and longer for a picture: from half a minute for a small one to just under three minutes for the biggest.
- **Couldn't read the panel's list, so nothing was saved. Try again.** can come up when you tap a favorite, a playlist, an effect playlist or a league in Live games. The page goes back to the list it had.
- **Still reading the panel's settings. Try again in a moment.** means the page just opened. It reads the panel's settings first, usually in well under a second, and in a few seconds on slow Wi-Fi. **Add a favorite** and **New playlist** are dimmed until then. The list under **Choose what to show** appears once they're read. **Brightness** and the bottom line's **Speed** work right away.
- When a picture, a new network, a delete or a **Forget** gets no answer, the page says to check the list before you try again, since the panel may have done it. The page reads the list again by itself, and once more when the panel is back on Wi-Fi.

A message, list address, webhook address, weather town or ADS-B receiver address you typed stays in its box, so press **Save** (or **Look up**) again. It also stays when somebody saves something else from another phone. The **Nickname** and the countdown's **Name** have no button: press Enter to save them again. To drop what you typed and see what the panel has, reload the page.
