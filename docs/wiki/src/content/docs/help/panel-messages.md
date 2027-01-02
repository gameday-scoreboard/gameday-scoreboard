---
title: "What the panel is telling you"
description: "Every message and icon the Game Day Scoreboard panel shows when it needs you or something is wrong, what each means and what to do."
sidebar:
  order: 3
---

The panel says what's going on in words on the screen, or in the ticker along the bottom. Find the words you see below. Your panel's own six characters, like `2f6a70`, and its own IP address stand in for the examples here.

## What's on your panel?

Pick the picture that matches the screen.

<div class="not-content" style="display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:12px;margin:1rem 0 1.5rem">
<a href="#while-it-starts-and-sets-up" style="text-decoration:none;color:inherit"><img src="/panel-help/setup.png" alt="The panel showing Scan to set up and a QR code" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><strong>Ready to set up</strong><br><small>Scan to set up and a QR code: new or reset, not on Wi-Fi yet</small></a>
<a href="#when-the-wi-fi-is-the-problem" style="text-decoration:none;color:inherit"><img src="/panel-help/wifi-lost.png" alt="The panel showing Can't find, the network name, Still trying and New Wi-Fi? Press the top button" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><strong>Lost its Wi-Fi</strong><br><small>Set up before, can't reach your Wi-Fi now</small></a>
<a href="/help/troubleshooting/#the-screen-is-dark" style="text-decoration:none;color:inherit"><img src="/panel-help/dark.png" alt="A dark panel" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><strong>A dark screen</strong><br><small>Turned off, no power, or its night schedule</small></a>
<a href="#red-green-blue-and-white-screens" style="text-decoration:none;color:inherit"><img src="/panel-help/color-test.png" alt="The panel lit red, green, blue and white" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><strong>The color test</strong><br><small>Red, green, blue, white, at each power-up until the button is pressed</small></a>
</div>

Something else? Find the words you see in the tables below.

## While it starts and sets up

These show on the start-up screen, under **GAME DAY**. On the 128x64 panel the QR code sits on the left half with the words beside it. On a single 64x64 panel the words and the QR code take turns. A 128x128 screen shows a bigger QR code with the words under it, without **GAME DAY** or the moving bar, and 192x64 and 256x64 screens keep the code on the left with bigger words. A line that is split in two below can run together on those.

| The panel says | What it means | What to do |
| --- | --- | --- |
| **Starting up** | The panel has power and is starting up. | Wait a few seconds. |
| **Scan to set up or open the Game Day app**, with a QR code | The panel has no Wi-Fi network yet. | Set it up in the Game Day app, or scan the QR code. See [Set up your panel](/get-started/setup/). |
| **Join Wi-Fi / Game Day / 2f6a70 / to set up** (**Game Day 2f6a70 / Join its Wi-Fi to set up** on a 192x64, 256x64 or 128x128 screen) | The panel's own hotspot is up, named `Game Day 2f6a70`. | Join that network from any phone or laptop to set it up without the app. |
| **Connecting to** and a network name | The panel is joining a network it already knows. | Wait. |
| **Joining** and a network name | The panel was given a network, in the app, on its hotspot page or over USB, and it's joining it. | Wait. If the name is wrong, pick again where you picked it. |
| **Connected** and your network's name, with confetti | The panel just joined the Wi-Fi you gave it. Setup worked. | Nothing. It shows for about 4 seconds. |
| **Next: Pick a team in the Game Day app** | The panel just joined your Wi-Fi with no team picked yet, set up from the app. It asks this once, for up to 45 seconds. | Pick a team in the app, or skip it: the panel shows live games without a team. |
| **Scan to pick a team**, with a QR code | The panel just joined the Wi-Fi you gave it on its hotspot page. It shows for up to 45 seconds. | Scan the QR code with your phone's camera to open the panel's device page and pick a team, or skip it: the panel shows live games without a team. |
| **Open in a browser gameday-2f6a70.local** (**Browser:** and the address on a 64x64 panel) | The panel's device page address, for 8 seconds at start-up. It shows only with **Show how to connect when the panel starts** turned on. | Open it in a browser on the same Wi-Fi. |
| **Loading scores** (**Loading** on a 64x64 panel) and a team, **live games** or **your teams** | The panel is loading its first scoreboard: at start-up, after you change the team, or back on the Scoreboard after an hour or more on another page or turned off, with no game on. It shows for up to 10 seconds. | Wait. |

| The panel says | What it means | What to do |
| --- | --- | --- |
| **Unplug it to use saved Wi-Fi again** | The panel is in setup after a Wi-Fi reset and still knows its old networks. | Set it up on a new network, or unplug it and plug it back in to go back to the old one. It goes back by itself after 15 minutes. |

| The panel says | What it means | What to do |
| --- | --- | --- |
| **Can't join**, a network name, **Check the name and password in the app** (**Check the name and password** for a network typed on the hotspot page or sent over USB, **Check name / and password** on a 64x64 panel) | During first setup or after a Wi-Fi reset, the network the panel was just given didn't work: the name or the password is wrong, or the panel can't see that network. It shows for 30 seconds. | Check both in the app, which asks for them again, or type them again on the hotspot page. After a Wi-Fi reset, close the app instead and the panel goes back to its saved networks a minute later. |

After **Can't join**, a new panel goes back to **Scan to set up**.

## While you run setup

These show while setup is open on the device page or in the app, once the panel is on Wi-Fi. See [What the panel shows during setup](/get-started/setup-device-page/#what-the-panel-shows-during-setup).

| The panel says | What it means | What to do |
| --- | --- | --- |
| **SETTING UP** (**SETUP** on a 64x64 panel) and **Your choices show up here** | Setup is open, and the panel shows each choice as you make it. | Make your choices. The panel goes back to its own screen when you close setup, or 2 minutes after the last choice. |
| **Looking it up** under your town | You answered **Where's home?** and the panel is finding the town and its weather. | Wait a few seconds. |
| **Town not found** (**Not found** on a 64x64 panel) under your town | The panel couldn't find the town you typed. The page says **Couldn't find** and the town. | Type the town and state, like `Portland, Maine`, or a ZIP code. |
| **BETWEEN GAMES** (**BETWEEN** on a 64x64 panel) and **Dark until your next game** (**Dark until next game** on a 64x64 panel) | You picked **Nothing, dark until a game** or **Game days only**: the panel stays dark between games. | Nothing. It stays lit until **You're all set**, then comes back on before your next game. |
| **ALL SET** with your teams' logos, then **YOU'RE ALL SET** (**ALL SET** on a 64x64 panel) and your next game | You tapped **You're all set**. Setup is done. | Nothing. The panel goes to its own screen after about 7 seconds. |

## When the Wi-Fi is the problem

A panel that was on your Wi-Fi and lost it walks you through the fix on its screen, one step at a time, and the Game Day app shows the same words at each step. The panel shows no QR code until you press the top button, and none once your phone is connected. Your network's name stands in for `Home WiFi` here. On a 64x64 panel the words are shorter, and the hotspot's name and password show as words only, with no code to scan.

| The panel says | What it means | What to do |
| --- | --- | --- |
| **Can't find Home WiFi / Still trying. / New Wi-Fi? Press / the top button** (**Can't find / Home WiFi / Press the / top button** on a 64x64 panel) | The panel has been off its Wi-Fi for more than about 10 seconds, and it can't see your network. Most often the router is off or restarting. It keeps trying. | If the router or internet is down, wait: the panel rejoins by itself. If you have a new router, press the top button once. See [New router or Wi-Fi password](/help/new-wifi/). |
| **Can't join Home WiFi / Password changed? / Press the top button** (**Can't join / Home WiFi / Press the / top button** on a 64x64 panel) | The panel can see your network, and joining it fails, again and again. Most often its password changed. | Press the top button once, then give the panel the new password. |
| **Got it! / Now open / the Game Day / app**, with a QR code and a bar that shrinks (no bar on a 128x128 screen) | You pressed the top button. For 3 minutes, the bar, the app can give the panel a network. The QR code opens the app, or a page about the fix on a phone without it. | Open the Game Day app on your phone. |
| **No app? / Scan to / connect / your phone**, with a QR code, taking turns with **Wi-Fi name: / Game Day 2f6a70 / Password:** and eight letters and numbers | About 20 seconds after the press, with no phone connected yet. The QR code joins your phone to the panel's own Wi-Fi, named `Game Day 2f6a70`. The eight characters are its password, new each time the panel loses its Wi-Fi. On a 64x64 panel the name and the password take turns with **Got it!** and its QR code. | Without the app, scan the code with your phone's camera, or join that network in your phone's Wi-Fi settings and type the password. A page opens where you pick your network. If the phone says the password is wrong, it remembers an old one: forget the network and join again. With the app you don't need it. |
| **Phone connected / Type the password / for Home WiFi / on your phone** (**Connected! / Look at / your phone** on a 64x64 panel) | Your phone is connected to the panel, in the app or on the panel's own Wi-Fi, and the panel couldn't join because of the password. | Type your network's password on your phone. |
| **Phone connected / Pick your Wi-Fi / on your phone** (**Connected! / Look at / your phone** on a 64x64 panel) | Your phone is connected to the panel, and the panel couldn't see your network. | Pick your network on your phone, or close the app if your router was only off: the panel rejoins by itself. If no phone of yours is setting it up, one is still on the panel's **Game Day** Wi-Fi: turn off that phone's Wi-Fi, or have it forget **Game Day**. |
| **Joining Home WiFi** (**Joining / Home WiFi** on a 64x64 panel) | The panel is joining the network you gave it. It takes a minute at most, then the panel says **Back on** or **Didn't join**. Reloading the **Joining** page on your phone starts the minute again. | Wait. If the name is wrong, pick again on your phone. |
| **Didn't join Home WiFi / Check the password / on your phone** (**Didn't join / Home WiFi / Check the / password** on a 64x64 panel) | The network you gave the panel didn't work. It shows for 30 seconds, then the panel asks again while your phone stays connected. | Check the password on your phone and send it again. |
| **Back on Home WiFi** (**Back on / Home WiFi** on a 64x64 panel) | The panel is on your Wi-Fi again, by itself or after you gave it a network. It shows for about 5 seconds, then the board comes back. | Nothing. |

The press lasts 3 minutes. Once the bar runs out, the hotspot's password leaves the screen and the panel says to press the top button again. Press it again to see the password.

| The panel says | What it means | What to do |
| --- | --- | --- |
| **Waiting for** and a network name, with **Power cut? Routers take a few minutes to start** | The panel just started and hasn't found its Wi-Fi yet. After a power cut the panel is up in seconds, and the router takes a few minutes. | Wait. The panel joins by itself once the router is back. If it still can't after 3 minutes, it says **Can't find** or **Can't join** and your network. With a new router or password, press the top button: the panel stops waiting and says **Got it!**. |
| **Wi-Fi needs sign-in / use home or a hotspot**, with a QR code, or **Wi-Fi needs a sign-in** on the board | The network wants a sign-in on a web page, like many bar, hotel and dorm networks. The panel can't sign in. | Set it up on a home network or a phone hotspot. The message goes by itself once scores come through. |

### On the hotspot page

When you join the panel's own hotspot on a phone or laptop, a page opens. On a panel that lost its Wi-Fi it asks for that network's password and says these:

| The page says | What it means | What to do |
| --- | --- | --- |
| **Password for** and your network's name | The panel can't get back on this network. | Type the network's password and tap **Save**. To move the panel to another network, tap **Use a different network** and pick it from the list. |
| **Your router looks off, the panel rejoins by itself** | The panel can't see your network at all. | If the router is off or restarting, wait: there's nothing to type. If you have a new router or a new network name, tap **Use a different network**. |
| **Wi-Fi password changed?** | The panel sees the network named below it but can't join it, most often because the password changed. | Type the new password. If it's the same as before, check the Wi-Fi security setting on your router. |
| **Joining** and a network name | The panel is trying the network. It takes up to a minute. | Keep the page open. |
| **Couldn't join** a network, **Check the password** | The network turned the password down, or the panel couldn't join it within a minute. | Type the password again. **Show password** shows what you type. |
| **Not saved** | No network was picked, the name or password was too long, or the save didn't come from the panel's own page. Nothing on the panel changed. | Tap **Back to the list**, pick your network and save again. If it says it again, see [Without the app](/get-started/setup/#without-the-app-use-the-panels-hotspot). |
| **Back on** and a network name | The panel is on your Wi-Fi again. | Tap **Open my scoreboard**, or close the page. |
| **Look at your scoreboard** | Your phone left the panel's hotspot before the panel could answer. | Check the scoreboard: when your board is back, it's done. If it still says **Can't find** or **Can't join** your network, join the hotspot again. |

## On the scoreboard

These show on the board or in the ticker.

| The panel says | What it means | What to do |
| --- | --- | --- |
| **Pick a team in the Game Day app, or hold the button for a code to scan** | Nobody has picked a team or a mode yet. | Pick one in the app, or hold the top button for about 1.5 seconds and scan the QR code to open the device page. See [Pick your team](/get-started/pick-your-team/). |
| **Getting ready** | The panel is on Wi-Fi but hasn't set its clock yet. It can't read scores before it has. It shows for at most the first 30 seconds after the panel joins Wi-Fi. | Wait a few seconds. If it lasts, see [Troubleshooting](/help/troubleshooting/#the-panel-says-getting-ready-for-a-long-time). |
| **Can't get online** | The panel is on your Wi-Fi, but there's no internet: neither ESPN nor two other addresses answered. | Restart the router if your other devices can't get online either. See [Troubleshooting](/help/troubleshooting/#the-panel-says-cant-get-online). |
| **Waiting on ESPN** | ESPN, where the scores come from, isn't answering. If it stays up, your internet works. | Wait. The panel keeps trying. If it lasts for hours, see [Troubleshooting](/help/troubleshooting/#the-panel-says-waiting-on-espn). |
| **Update ready: open the Game Day app** at the start of the ticker, or **Important update ready** | A new release is waiting and **Install updates automatically** is off. It shows for an hour a day, from 5 PM or the first time after that the ticker is on screen, never during a live game the panel follows. **Important** marks a release that fixes something broken, like scores that stopped. | Install it from the app, or with **Install** on the device page. See [Updates](/using/updates/). |
| **no update yet** at the end of the ticker | Three reads from ESPN in a row failed, and none has worked since the panel started. The line ends with why: **waiting on ESPN** or **can't get online**. | As for those two, above. |
| **no update for 12 min** at the end of the ticker | Three reads in a row failed. The score on the board is from that many minutes ago. The line ends with why: **waiting on ESPN** or **can't get online**. | As for those two, above. The board catches up once a read works. |
| **Good night**, **Screen off until 7:00 AM**, **Press the top button to turn it on** (**Good night**, **Off until** and the time on a 64x64 panel) | The [night schedule](/using/brightness-and-clock/#night-schedule) is about to turn the screen off. It shows for 8 seconds. | Nothing. The panel comes back on at that time. To keep it on tonight, press the top button. |
| **No upcoming game** | ESPN lists no next game for your team. | Nothing. Between seasons the panel shows a clock instead, below. |
| **Looking for a live game** | In Live games, the panel is checking what's on. With one league picked, it names it, like **Looking for a live NHL game**. With favorites, your first favorite's card usually shows instead while it checks. | Wait. |
| **No live games right now** | In Live games, nothing is being played in the leagues you picked. | Nothing. The panel shows today's later games and recent final scores, and picks up the next game when it starts. |
| **No live NFL games, showing CHI** | In Live games with nothing on, the panel shows your own team until a game starts. | Nothing. |
| **Favorites: add teams in the app or on the page** | The panel is in Favorite teams with no favorites. | Add a favorite, or switch to Live games. See [Favorite teams](/using/favorites/). |
| **Later today** | A card before the games still to come today, each with both logos, the start time and the TV channel. | Nothing. |
| **Tomorrow** | The same card before games that start after midnight where you are. | Nothing. |
| **Yesterday's NHL scores**, or another day and league | A card before that day's final scores. | Nothing. |
| **Next: BOS at NYR Thu 6:00 PM** | No game is left today. This is the next one. | Nothing. |
| **National Championship**, or a bowl or round, over two teams and a time | No game is left today in the [tournament](/using/playlists/#tournament-rows-bowl-games-nfl-playoffs-and-ncaa-volleyball) the panel is playing. This is the next one. | Nothing. |
| A clock, with **Next:** and a date, or only the date | Your team is between seasons. The clock is in your team's colors, or gray with no team picked. Under it is the next game once it's on the schedule. | Nothing. See [Brightness and the clock](/using/brightness-and-clock/). |
| **Postponed**, **Canceled** or **Suspended** | The game stopped without being played out. | Nothing. If it goes on later the same evening, the panel [picks it up again](/using/modes/#how-a-teams-game-is-shown). |
| **Sat TBD** | ESPN hasn't set the game's start time yet. | Nothing. The time shows once ESPN has it. |

Your own [message](/using/messages/) also steps aside while three reads from ESPN in a row have failed (**no update** in the ticker), while the Wi-Fi wants a sign-in, and while the panel says **Can't get online**.

A running [effect](/using/effects/) gives the screen back when the Wi-Fi is lost, and for **Wi-Fi needs sign-in**, the heat and power marks, a banner, the button's address and a firmware install: the panel goes back to the Scoreboard, the board shows the line, and the device page and Home Assistant show the page change. It does the same when it can't set its clock after joining Wi-Fi, which the board shows as **Can't get online** or **Waiting on ESPN**. If the internet drops later, the effect stays up.

**Waiting on ESPN** also shows in Live games when its look for games on fails, in Favorite teams until ESPN has answered for every favorite, not only the first, and after **No live NFL games, showing CHI** when your team's card can't be read. The panel says **No upcoming game** only once ESPN itself has answered that there is none, so a panel that can't reach ESPN for days keeps saying **Waiting on ESPN**, or **Can't get online** with no internet.

## On the Golf, F1, UFC, Weather and Flights pages

These show in place of the page, under its name, like **GOLF**, **UFC**, **Weather** or **Flights**. On the F1 page the name is **F1**, or the session that's on, like **RACE**. The panel keeps trying on its own.

| The panel says | What it means | What to do |
| --- | --- | --- |
| **Loading the leaderboard**, **Loading the race weekend** or **Loading the fight card** | The page is reading for the first time. | Wait. |
| **Waiting for the clock** | The Golf page doesn't have the time yet. | Wait. If it stays, check the internet connection. |
| **No tournament this week**, **No race on the calendar** or **No fight card listed right now** | There's nothing to show yet. | Nothing. |
| **The bouts aren't listed yet** | The card is announced without its fights. | Wait. |
| **No race data right now, trying again** | The F1 page can't read the race calendar. | Check the internet connection. |
| **No scores right now, trying again** | The Golf page can't read the leaderboard, and the last one it has is over an hour old during a round. The Scoreboard goes back to your teams a few seconds later at most. | Check the internet connection. The page catches up once a read works. See [Golf](/using/golf/#when-the-leaderboard-cant-be-read). |
| **Waiting for timing** | A session is on, and the F1 page has no timing for it yet. | Wait. |
| **No timing right now, trying again** | A session is on, and the F1 page hasn't had a good read of the timing for two minutes. | Wait. The timing comes back by itself. See [F1](/using/f1/#what-it-cant-show). |
| **No fight data right now, trying again** | The UFC page can't read the fight card, or its reads have stopped working. | Check the internet connection. The page catches up once a read works. |
| **Pick your town at** and an address, like **Pick your town at gameday-74de74.local**, or **Set your town on the device page** | The Weather or Flights page has no town to work from, and the panel couldn't find one by itself. Flights uses the town you set for Weather. | Open the device page in a browser on the same Wi-Fi and type your town or ZIP code under **Choose what to show** on Home. If the panel shows no address, hold the top button for about 1.5 seconds to see it. See [Set your town](/using/weather/#set-your-town). |
| **Town not found** | The Weather page couldn't find the town you set. The device page says **No place found**. | Type the town and state, or a ZIP code. See [Set your town](/using/weather/#set-your-town). |
| **Getting the forecast** | The Weather page is reading the forecast. | Wait. |
| **Waiting on the forecast** | The weather service isn't answering. | Wait. The panel keeps trying. See [Weather page messages](/using/weather/#messages). |
| **Can't get online** | There's no internet, so the Weather page can't read the forecast. | Restart the router if your other devices can't get online either. |
| **Looking for planes** | The Flights page's first read hasn't come back yet, or you just changed your town and the panel is reading the sky there. | Wait. |
| **No planes within 10 mi**, or your own distance | Nothing is flying that close to home right now. | Nothing. To see the nearest plane farther out, or the weather or the clock instead, see [When the sky is empty](/using/flights/#when-the-sky-is-empty). |
| **Quiet sky**, **Looking out 50 mi** | No plane is within your distance, so the next read looks out to 50 miles: within 3 minutes, unless you set **Read adsb.lol every** longer. | Nothing. |
| **Quiet sky**, **No planes within 50 mi** | Looking farther out found no plane within 50 miles either. | Nothing. |
| **Can't reach flight data** | The Flights page can't read the planes. | Check the internet connection. |
| **Flight data paused**, with **Back in 20 min** or **Daily limit, back in 3h** | Your home's free daily reads from adsb.lol are used up. The line under it says when they come back. | Wait: they come back at midnight UTC. With more than one panel on Flights, raise **Read adsb.lol every** on each, see [More than one panel](/using/flights/#more-than-one-panel). An ADS-B receiver on your own network has no limit. |

## When you hold the button

The top button shows the panel's address and resets it. See [Buttons and resets](/using/buttons-and-resets/).

| The panel says | What it means |
| --- | --- |
| A QR code with **Scan to open settings or type the address**, then the address and the IP address | You held the top button for about 1.5 seconds. It shows for 20 seconds. The QR code opens the panel's device page. On the 128x64 panel the QR code stays on the left while the words and then the address show beside it. On a 64x64 panel the words, the QR code and the address take turns. |
| **In a browser, open** the address **or** the IP address (just the address and the IP address on a 64x64 panel) | You held the top button on a Wi-Fi that wants a sign-in, where a phone often can't reach the panel. It shows for 20 seconds, with no QR code. |

Nothing resets until you let go, and the screen says what letting go will do.

| The panel says | Let go and |
| --- | --- |
| **Keep holding to reset Wi-Fi in 5s**, counting down | Nothing resets. |
| **Let go to reset Wi-Fi**, then **Hold 10s more to erase all**, counting down | The Wi-Fi resets. The panel says **Wi-Fi reset / Restarting**. |
| **Let go to erase all**, then **Hold 10s more to cancel**, counting down | Factory reset. The panel says **Erasing all / Restarting**. |
| **Let go to cancel** | Nothing resets. |

## Icons in the corner

A small icon pulsing slowly in the top right corner says something happened to the panel's heat or power. The panel stays at your brightness, and there is nothing to clear. Every two minutes the bottom line says why, for 15 seconds.

| You see | What it means | What to do |
| --- | --- | --- |
| An orange thermometer and **Running warm** | The controller's chip reads 75 C or more. | Keep the panel out of direct sun and give it air behind it. The icon goes once the chip reads under 70 C. |
| A red plug and **Power dipped** | The panel restarted because its power dipped. It lit up at half brightness for 3 seconds, then went to your brightness. | Use the power supply that came with it, not a phone charger or a USB port. The icon goes once the panel has run 10 minutes without another dip. |

More in [Troubleshooting](/help/troubleshooting/#the-panel-shows-a-thermometer-or-a-plug-in-the-corner).

## Red, green, blue and white screens

If the whole panel lights red, green, blue and white in turn, then a white line runs down it and a screen of details ends with **Press button**, the panel is running its factory check. Press the top button once. The panel says **Button OK** and goes back to normal.

## During an update

The panel shows no message of its own while it updates. It restarts when the update is done and comes back on its start-up screen, or stays off if it was off. The device page shows how the update is going. See [Updates](/using/updates/).

| The panel says | What it means | What to do |
| --- | --- | --- |
| **Adding picture storage. Keep me plugged in** | An older Waveshare panel is making room for a [picture library](/using/pictures/#the-picture-library), about a minute after an update. It happens once. | Leave it plugged in for a few minutes. It restarts once or twice, and your settings stay. If it stays dark afterward, [contact support](/help/support/), or on a board you built, [install the firmware over USB](/diy/install/). |
| **Picture storage not added. Restart me to try again** | Making room for the picture library stopped partway. The panel works as before. | Unplug it and plug it back in, or tap **Reboot** on the device page. It tries again about a minute later. If the message comes back, [contact support](/help/support/). |
| **Picture storage not added. The next update tries again** | Making room for the picture library stopped partway, and this firmware has used all its tries. The panel works as before. | Nothing for now: a restart won't help, and the panel tries again after its next update. To have the library sooner, [contact support](/help/support/), or on a board you built, [install the firmware over USB](/diy/install/). |

| The device page says | What it means |
| --- | --- |
| **Update available** and a version | A newer release is out. Press **Install** to install it. |
| **Important update** and a version | A newer release that fixes something broken is out. Install it when you can. |
| **Installing** and a version | The update is running. Keep the panel powered. The page reconnects when the panel is back. |
| **You're up to date** | The panel has the latest release. |
| **Could not reach the update server. Try again in a minute.** | After you tap **Check for updates**, the check didn't get an answer. |
| **Not checked yet** | The panel hasn't checked for updates since it started. It checks once its first scores and logos are in, within 2 minutes of starting, or tap **Check for updates**. |
| **You're ahead of the latest release** | The panel runs a newer version than the latest release, like a beta. Nothing to install. |
| **The update to** a version **didn't take and the panel went back to** another | The new version crashed as it started, so the panel went back to the one it had. It won't install that version on its own again. **Install** tries it once more. |
| **Picture storage wasn't added** | Making room for the [picture library](/using/pictures/#the-picture-library) stopped partway. The panel works as before, without a Pictures tab. The notice says what tries again, a restart or the next update. If it says to restart, it's gone after the restart while the panel tries again, and it comes back if that doesn't work. A **Pictures** tab means the storage was added. |
