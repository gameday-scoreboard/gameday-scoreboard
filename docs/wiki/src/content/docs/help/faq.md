---
title: "FAQ"
description: "Common questions about Game Day Scoreboard: the offseason, 24-hour time, using it outside, Home Assistant, how often it checks scores, running costs, favorites, the remote, updates and how fast support answers."
sidebar:
  order: 4
---

## My team's season is over. What does the panel show?

A clock in your team's colors. On **Favorite teams** that's the favorite who plays next, or your first favorite when none has a game scheduled. On **Live games** with nothing live, it's your first favorite. Under the time is that team's next game once it's on the schedule, like **Next: at PHI Mar 26 7:05 PM**, or the date until then. Nothing is wrong with the panel, and it picks the next season up by itself. See [The off-season clock](/using/brightness-and-clock/#the-off-season-clock).

To keep the board busy, add favorites from leagues that are in season, or switch to **Live games** for whatever is on right now. See [Modes](/using/modes/).

## Does it work during the offseason?

Yes. Between seasons it shows the clock above, with your team's next game when ESPN has one. You can also show the clock page any time: add **Clock** to the list under **Choose what to show** on the device page's Home tab and tap its picture. See [Brightness and the clock](/using/brightness-and-clock/).

## My team is playing. Why does it still show the clock?

The panel is on another page. A **Clock**, **Effects** or **Smart board** page picked in the app, in Home Assistant or with the remote stays up until somebody picks another, even while your team is playing. To go back, set **Showing** in the app to **Scoreboard**, or tap the Scoreboard's picture in the list under **Choose what to show** on the device page's Home tab.

:::note[Coming in the next app update]
The app has the same list on its **Home** tab once the panel runs firmware with the list. Tap the Scoreboard's picture there, or add **Scoreboard** first if it isn't in the list.
:::

With a list playing on the device page, the game takes the panel only while **Games take over** is on. It's under **Before and after a game** on the Teams tab. See [Your own rotation](/using/rotation/#when-your-team-plays).

To have a clock or an effect only between games, leave the panel on the **Scoreboard** and set **After the final** on the Display tab instead. See [Choose what to show](/using/brightness-and-clock/#choose-what-to-show-the-scoreboard-or-the-clock).

## Which leagues does it cover?

The NFL, college football, MLB, the NBA, the WNBA, men's and women's college basketball, women's college volleyball, the NHL, men's college hockey, MLS, the Premier League, the NWSL, La Liga, the Bundesliga, Serie A, Ligue 1, Liga MX, England's Championship, the Women's Super League, the PGA Tour, the LPGA, the DP World Tour, Formula 1 and UFC. See [Pick your team](/get-started/pick-your-team/) for which teams each one has.

It doesn't cover high school or minor league teams, Division II, Division III or NAIA colleges, FCS football teams, cricket, or soccer leagues other than those three.

## How big is it?

About 326 mm wide, 166 mm tall and 37 mm deep (12.8 x 6.5 x 1.5 inches), with the case.

## Can it show 24-hour time?

No. Every time on the panel is 12-hour, like **7:05 PM**: the clock, kickoff times and the rest. There's no 24-hour setting, even with a UK, Central Europe or Australia timezone. See [The Clock page](/using/brightness-and-clock/#the-clock-page).

## Can it turn off at night?

Yes. Open **Night schedule** on the device page's Display tab, pick **Dim** or **Go dark**, and set the hours. **Dim** takes the panel down to a night brightness, and a live game for your team or a favorite, or a race, a golf round or a bout you follow, keeps it bright until it ends. **Go dark** turns the screen off, and it stays dark during a game too. See [Night schedule](/using/brightness-and-clock/#night-schedule).

## Can I use it outside?

The panel is made for indoor use. Keep it, its controller and its power supply out of rain and damp. On a covered patio, put it somewhere out of the wind. It's light, and a gust can knock it over.

## I don't have an iPhone. Can I still set it up?

Yes. The Game Day app is for Android too, and you don't need the app at all. Set the panel up from any phone or laptop through its own hotspot. While the panel shows **Scan to set up**, join the Wi-Fi network it names, like `Game Day 2f6a70`, and a setup page opens. Pick your Wi-Fi network, enter the password and save.

Once it's on your Wi-Fi, the setup page's **Open my scoreboard** button, or the QR code the panel shows, opens the panel's device page in your browser. Pick your team there and change everything the app would. See [Set up your panel](/get-started/setup/) and [The Game Day app](/get-started/the-app/).

## My school's network asks for a MAC address. Where do I find it?

Set the scoreboard up at home first, then open your router's list of connected devices and look for its name, like `gameday-2f6a70`. The MAC address is next to it. The six characters in the name are the last six of the MAC address, so you can check you have the right one. If you use Home Assistant, it's on the scoreboard's device page there too.

The scoreboard can't join Wi-Fi that asks for a username as well as a password, or that wants you to sign in on a web page. Ask the school whether it can register the scoreboard on a network that doesn't need either.

## Does it need Home Assistant?

No. The panel runs on its own and gets its scores from ESPN by itself. If you use Home Assistant, it finds the panel on your network and you can automate the playlist, mode, power, brightness and more. See [Home Assistant](/using/home-assistant/).

## How often does it check scores?

| When | How often |
| --- | --- |
| During a game | Every 10 seconds, about as often as ESPN updates |
| In the hour before the start | Every minute |
| Earlier on the day of the game | At least every hour, and every 15 minutes when it has no start time yet |
| After the final | Every minute for half an hour, ten minutes for baseball, then it looks up the next game |

In Live games with nothing on, the panel waits for the next start time instead of checking every few minutes. When a read fails, it waits longer before the next try.

## Why does the score show before my TV?

Streaming services run behind the game, often by 30 seconds or more, while the panel gets scores straight from ESPN. **Sync with my TV** holds the scores back to match, by up to 90 seconds. See [Sync with my TV](/using/modes/#sync-with-my-tv).

## What does it cost to run?

Nothing beyond the panel and its electricity. There's no subscription and no account. The scores come from ESPN's public feed, and the panel reads them itself over your Wi-Fi.

If your internet plan has a data cap, **ESPN data** under **Diagnostics** on the device page's Device tab shows how much the panel has downloaded since it started. The panel asks ESPN for its scores compressed, so following a live game takes a few kilobytes a read.

## Can I follow more than one team?

Yes. **Favorite teams** holds up to 16 teams from any league, in priority order. Turn on **Only today's games** to cycle through only the favorites playing today. When two favorites play at once, the panel sticks with the higher one, or takes turns between them if you choose **Take turns**. See [Favorite teams](/using/favorites/).

## Can I use a remote?

Yes, the WiZmote, the small battery remote WiZ sells for its smart bulbs. It talks to the panel directly, with no hub. To pair it, tap **Add a remote** on the device page's Device tab, then press any button on the remote within 30 seconds.

- **ON** and **OFF** turn the panel on and off.
- The brightness buttons make it brighter or dimmer, and the night button dims it right down.
- Buttons **1** to **4** jump to your first four favorite teams, unless you pick something else for each under **Remote** on the Device tab, like a playlist or one league's live games.

See [Remote](/using/remote/).

## Will it update itself?

It checks for a new release every six hours, and the device page shows an **Install** button when one is out. If you turn on **Install updates automatically** on the device page's Device tab, the panel installs a new release on its own between 3 and 5 AM, never during a live game it's showing, or a race, a golf round or a bout. That switch is off unless you turn it on. While it's off and a release is waiting, the ticker says **Update ready: open the Game Day app** for an hour a day, from 5 PM or the first time after that it's on screen, never during a live game the panel follows.

Your team and settings stay through an update. See [Updates](/using/updates/).

## How do I return it or make a warranty claim?

You can return it within 30 days of delivery for a refund (an order from November or December until January 31, if that's later), and it has a 1-year warranty. Start either one with the [return and warranty form](https://support.gameday-scoreboard.com/claim), which also takes an order that didn't arrive. We email you a return label. If it arrived broken or has a defect, the label is free; for a return, its cost comes out of your refund. See [Get support](/help/support/#returns-warranty-and-missing-orders).

## How fast does support answer?

Email [support@gameday-scoreboard.com](mailto:support@gameday-scoreboard.com) and we reply within one business day. See [Get support](/help/support/) for what to include.
