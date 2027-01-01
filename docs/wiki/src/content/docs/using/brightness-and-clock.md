---
title: "Brightness, panel on and off, and the clock"
description: "Set the panel's brightness, turn it off and on, dim it or turn it off at night on a schedule, have it come on for your games and go off after them, and switch between the scoreboard and the clock."
sidebar:
  order: 17
---

On the device page, **Panel on**, **Brightness** and **Choose what to show** are on the Home tab, under the panel's picture, and **Night schedule** is on the Display tab, under **At night**. The Game Day app and Home Assistant have the same settings.

## Brightness

**Brightness** runs from 1 (dimmest) to 255 (brightest). A new panel starts at 255, full brightness. The device page shows it as a percent, so 255 reads 100% and 128 reads 50%. The panel keeps your setting through restarts.

A WiZmote remote's brightness buttons move the same setting, a tenth of full at a time, and **NIGHT** dims the panel right down to a night level, about 8% of full. See [WiZmote remote](/using/remote/).

## Night schedule

The night schedule dims the panel, or turns its screen off, between two times you pick, so a panel in the living room isn't lighting up the house at 2 AM. It's off on a new panel. Open **Night schedule** on the device page's Display tab:

1. Under **Overnight, the panel should**, pick **Dim** or **Go dark**. **Stay on** turns the schedule off.
2. Set **Starts at** and **Ends at**. A new panel starts at 11 PM to 7 AM. The night can run past midnight.
3. With **Dim**, set the **Night brightness**, 1 to 255 like **Brightness** (16 to start). **Go dark** turns the panel off for those hours, whatever is on.

The Game Day app on iPhone has the same choice, **Overnight, the panel should**. On Android it's two settings: a **Night schedule** switch, and **Screen at night** on for dim or off for dark.

:::note[Coming in the next app update]
The Android app gets the one choice, **Overnight, the panel should**, with **Stay on**, **Dim** and **Go dark**.
:::

With **Go dark**, the panel says so before it goes dark. For 8 seconds it shows **Good night**, **Screen off until 7:00 AM** and **Press the top button to turn it on** (**Good night**, **Off until** and the time on a 64x64 panel). Then it really turns off: **Panel on** goes off on the device page, in the app and in Home Assistant. In the morning it comes back on by itself. A panel you turned off yourself, or that [After the final](#after-the-final) turned off, stays off in the morning too. A panel that starts up during those hours goes dark without the message.

The panel then stays dark until the end time. A live game of your team doesn't keep it on or turn it on, and neither does a race, a golf round or a bout you follow: a late game goes dark at the start time, partway through. To see the rest of it, press the top button or **Turn on for tonight**.

With **Dim**, a live game for your team or one of your favorites keeps the panel at its normal brightness until the game ends, so a late game still shows. That holds when you pick another page, like the clock, during the game, in Favorite teams and Live games alike. Then the night setting comes back until the end time, on whatever page is up.

A race, a golf round or a bout you follow does the same while the panel is on **Scoreboard**, or plays [a list of screens](/using/rotation/) with the Scoreboard in it:

- **[F1](/using/f1/)**, for the driver you follow: a race, a sprint or qualifying, until the session ends. Its result stays up after that at the night brightness.
- **[UFC](/using/ufc/)**, for a fighter you follow: their bout, until its result comes down.
- **[Golf](/using/golf/#the-golf-page)**, for a golfer you follow on the PGA Tour: while they're on the course. Some of its tournaments are in Asia and Europe and play through the night in the US, so a golfer you follow there can keep a dimmed panel bright at 3 AM. Pick another page, like the clock, to have the night brightness back. The LPGA and the DP World Tour don't send the holes a golfer has played, so a golfer you follow there leaves the panel at the night brightness, with the Golf page up too. A playoff they're in keeps it bright on all three tours, until it's over.

If the panel can't get the race or the bout from ESPN for 40 minutes, or the golf scores for an hour, it goes to the night brightness until it can.

In Live games the sport's chip has to be on too, and a chip with nobody followed stays at the night brightness.

A game of your own on [Keep score](/using/keep-score/) keeps the panel lit at its normal brightness until you're done, with **Dim** and **Go dark** alike.

While night mode is on, the device page says so on Home, like **Night mode until 7:00 AM**, so a dark panel doesn't look broken. With the screen off, the line under **Panel on** says **Screen off for the night, until 7:00 AM**. While the screen is off at night, the panel rests: it draws nothing, turns no cards and sends Home Assistant nothing about games. It only checks the score of a game it was showing, once a minute while that game is live, so if you turn the panel on it's on the same game, with the score current. In Live games it also looks for another game of yours when that one ends, so [After the final](#after-the-final) knows when yours are over. After an hour or more dark with no game on, it starts over instead and says **Loading scores** and your team, or the live games it follows, for the second or two it takes to catch up.

You can always get past the schedule. During its hours, any of these turns night mode off for the rest of that night and brings the panel back to its normal brightness:

- **ON**, the brighter button, **NIGHT** (at the night level instead) or a numbered button on the [WiZmote](/using/remote/), except one set to **Nothing** or an empty slot
- picking a team or a mode, or changing your favorites, in the app or on the device page
- **Panel on** on the device page, or the panel's light turned on in Home Assistant
- **Turn on for tonight** on the device page: under **Panel on** while the screen is off, next to **Night mode until** while it's dimmed
- a quick press of the [top button](/using/buttons-and-resets/), when the panel has gone dark for the night

The device page then says **Night mode off until 11:00 PM**, the next start time. To go back to the schedule before then, press **Back to night mode** there, or **NIGHT** on the remote. The next night the schedule runs as usual. On the night the clocks go back, night mode stays off until the end time, through the repeated hour too. An automation in Home Assistant that turns the panel's light on during the night counts too: the panel comes on and stays on until the next night. Turn it off again and it stays off, in the morning too.

The Game Day app has these too: **Turn on for tonight** and **Panel on**, on **Home**, turn night mode off for the rest of the night. **Turn on for tonight** is under **Night mode until**, or under **Panel on** while the screen is off for the night. The app then says **Night mode off until 11:00 PM**, with **Back to night mode**. See [The Game Day app](/get-started/the-app/#home).

The schedule runs on the panel's own clock, set from the internet, in the timezone under **Time zone** on the Device tab. Until the panel has the time after it starts, it stays at its normal brightness, or off if it was off for the night before a restart ([Turning the panel off and on](#turning-the-panel-off-and-on)).

A running [effect](/using/effects/) dims with the night brightness like the board. Screen-off puts the panel back on the Scoreboard; picking Effects while the panel is dim or dark for the night turns night mode off for the rest of the night, like **Panel on**.

## Turning the panel off and on

**Panel on** turns the panel's lights off and on. While it's off, the panel rests: it draws nothing, turns no cards and sends Home Assistant nothing about games, but it still takes the [Smart board](/using/smart-board/) rows Home Assistant sends. With **Turn on for the game** on, it watches for your next game, and for a race, a golf round or a bout you follow, so it can turn on for it; with it off, it reads nothing from ESPN until you turn it back on. Either way, a game it was showing when you turned it off gets its score checked once a minute while that game is live. Back on, the board is on the same game, with the score current, and no celebration plays for a score that came while it was off. Off for an hour or more with no game on, it starts over instead and says **Loading scores** and your team, or the live games it follows, for the second or two it takes to catch up. In Live games, a restart during a game also comes back to that game while it's still on.

You can also turn it off and on with:

- a quick press of the button on top of the scoreboard
- **ON** and **OFF** on a WiZmote
- the panel's light in Home Assistant

A few things turn a dark panel back on by themselves, since they mean someone wants to look at it: picking a team or a mode in the app, on the device page or in Home Assistant, a numbered button or **NIGHT** on the remote, and the brighter button on the remote, which brings back the brightness the panel had. Editing the [playlist](/using/playlists/) that's playing doesn't: change its sports or teams and a panel that's off stays off.

During the night schedule's hours, anything that turns the panel on also turns night mode off for the rest of the night, so it comes on at its normal brightness and stays on. [Night schedule](#night-schedule) lists them. Only **Turn on for the game** leaves the night setting in place.

A panel that's off stays off when it restarts, so an update at 3 AM or a Wi-Fi outage overnight doesn't light up the room. Turn it on again as you always do.

A power cut brings it back on, until the night schedule turns it off again, and unplugging it counts as one. A crash brings it back on too, unless it's during the night schedule's hours or **After the final** had turned it off. So does [Reset Wi-Fi](/using/buttons-and-resets/#reset-wi-fi) or a [Factory reset](/using/buttons-and-resets/#factory-reset), since setup needs the screen.

A dip in the power can also lose the panel's clock. A panel that was off in the night schedule's hours then stays off while it gets the time again, usually a few seconds. If that takes over two minutes, as when your internet is out too, it comes on, and goes back off once it has the time. The morning is the same as without the restart: a panel the schedule turned off comes back on, and one you turned off yourself stays off. If you turn it on, or pick a team, before it has the time, it stays on for the rest of the night.

## Before and after your games

The panel can turn itself on before your games and decide what it does once they're over, so it doesn't have to be lit all day. Both are on the device page's Display tab, and both are off on a new panel.

### Turn on for the game

**Turn on for the game**, under **Before a game**, turns a panel you switched off back on before a game of your team or one of your favorites starts. Pick how long before under **Turns on**: 5 minutes to 2 hours, 15 minutes to start. It wakes the panel once per game, so if you turn it off again before the start, it stays off for that game. On Android, the Game Day app calls it **Game-day wake**. In Live games it wakes for your first favorite's games, and with **Favorites take over** on, for any favorite's. If you turn the panel off in Live games while another team's game is on, it looks up your first favorite's next game once that one is over. During the night schedule's hours it still turns the panel on, but the night setting holds: dimmed until the game is live, or dark until the end time with **Go dark**.

:::note[Coming in the next app update]
The Android app calls it **Turn on for the game** too.
:::

It also turns the panel on for a race, a golf round or a bout you follow, with or without a favorite team picked, while the panel is on the Scoreboard:

- **[F1](/using/f1/)**, for the driver you follow: the **Turns on** time before a race, a sprint or qualifying. Practice doesn't count.
- **[UFC](/using/ufc/)**, for a fighter you follow: when the bout before theirs is over. ESPN gives no time for each bout, only for the card, so the **Turns on** time counts only for the first bout of the night.
- **[Golf](/using/golf/#the-golf-page)**, for a golfer you follow on the PGA Tour: once they've finished their first hole, usually within five minutes. The leaderboard doesn't say when they tee off. The LPGA and the DP World Tour don't send the holes a golfer has played, so a golfer you follow there doesn't turn the panel on for a round. A playoff they're in turns it on, on any of the three tours. On the PGA Tour, if you turned the panel off during their round, the playoff turns it back on only when the panel has seen their round end first, so one that starts within a few minutes can leave it off.

In Live games the sport's chip has to be on too, and a chip with nobody followed doesn't turn the panel on. Like a game, each one turns the panel on once: turn it off again and it stays off until the next session or bout, even one that follows right after. For golf it stays off while any golfer you follow is still out. While the night schedule has the screen off, the panel stays dark for all three, and comes on in the morning if one is still on. On a dimmed night it comes on dimmed, and goes to its normal brightness once the race, the round or the bout is on.

### After the final

**After the final**, under **Between games**, picks what the panel does once the final has been up a while (30 minutes, 10 for baseball, so the second game of a doubleheader isn't missed). On Android, the Game Day app calls it **After the game**. Under **The panel should**, pick one:

- **Stay on the scoreboard**, where a new panel starts: the final, then your next game's card.
- **Turn off**: the panel turns off. With **Turn on for the game** on, it comes back on before your next game. If that game starts within the **Turns on** time, the panel stays on, whether **Turn on for the game** is on or off. See [More about Turn off](#more-about-turn-off).
- **Show the clock**: the time and your next game, in that team's colors, until the **Turns on** time before that game, then the scoreboard. The countdown to the next game waits while the clock is up; the other cards you turned on under **What takes turns**, like your own countdown, the weather, your message and pictures, still get their turns. A picture [pinned as the idle screen](/using/pictures/#when-the-librarys-pictures-show) stays up in place of the clock.
- **Show the Smart board**: your own rows of text, usually from Home Assistant, until the **Turns on** time before your next game, then the scoreboard. It only takes over while the panel is on the Scoreboard. See [Smart board](/using/smart-board/).
- **Show effects**: the [effect](/using/effects/) the Effects page is set to, whenever no game of yours is on, until the **Turns on** time before your next game, then the scoreboard. A panel with no game coming up, between seasons, plays it in place of the off-season clock and "No upcoming game". The countdown to the next game waits while the effect is up; your own countdown, the weather, your message and your pictures still get their turns, and the effect comes back after each one. A picture [pinned as the idle screen](/using/pictures/#when-the-librarys-pictures-show) stays up in place of the effect. It only takes over while the panel is on the Scoreboard. See [Between games](/using/effects/#between-games).
- **Show flights**: the planes near your town until the **Turns on** time before your next game, then the scoreboard. It only takes over while the panel is on the Scoreboard. See [Flights](/using/flights/).
- **Show the weather**: the Weather page, with the weather now, the next few hours and the chance of rain for your town, until the **Turns on** time before your next game, then the scoreboard. It only takes over while the panel is on the Scoreboard. See [The Weather page](/using/weather/#the-weather-page).

A [message](/using/messages/#a-message-between-games) on **Whenever no game is on** shows in place of the clock, the Smart board, the effect, Flights or the Weather page, and the device page says so under **The panel should**. To see the page you picked, change **Show it** under **Message between games** to a time, like **Every 2 minutes**.

:::note[Coming in the next app update]
The Android app calls it **After the final** too, with the same **The panel should**.
:::

A race, a golf round or a bout the Scoreboard puts up by itself ([F1](/using/f1/), [Golf](/using/golf/#the-golf-page) or [UFC](/using/ufc/)) isn't cut off by any of these, in Favorite teams and Live games alike. It stays up until it's over, except that a bout takes the screen from a race or a round while it's on, and a race from a round. One the panel can't read for 40 minutes (an hour for golf) gives the Scoreboard back to your teams until it can, and the choices below still wait for it to be over. Once it is:

- **Turn off** turns the panel off about five minutes later, if your game's final has been up its time too. With no game of your team that day, it turns the panel off only if **Turn on for the game** turned it on for the race, the round or the bout; one that was on already stays on. A panel **Turn on for the game** turned on in Live games, with a team picked, also waits until no other live game is on. Pick another page in the middle of it and the panel no longer waits: once the final has had its time, it goes off about five minutes after you pick.
- The clock, the Smart board, the effect, Flights or the Weather page goes up, if you have a favorite team picked. With none, the panel stays on the Scoreboard.

One that starts while that page is up gets the screen, and the page comes back after it. One that starts after **Turn off** has turned the panel off turns it back on with **Turn on for the game** on, and the panel goes off again as above. A round on the LPGA or the DP World Tour doesn't turn it back on. With **Turn on for the game** off it stays dark: turn the panel on yourself to see it. For F1, over is when the session ends, a while after the flag, and not when its result leaves the Scoreboard.

A [remote](/using/remote/#the-numbered-buttons) button set to a team, a playlist, a sport or Live games, or to the **Scoreboard** page, ends the clock, the Smart board, the effect, Flights or Weather between games: the panel shows what you pressed and stays there, and that page comes back after your next game's final.

Anything that turns the panel on still does: **Panel on**, the remote, picking a team, or Home Assistant. With **Turn on for the game** on, a panel that **Turn off** put to sleep also comes back on by itself when a game of yours goes live without a start time to wake for, like one ESPN lists as TBD.

The app and the settings backup have the same settings.

#### More about Turn off

- If the game **Turn on for the game** lit the panel for is postponed or never starts, the panel goes off too, about as long after as it would after a final of that sport. It stays on if you picked another page, team or playlist in the meantime, or turned the panel off and on yourself.
- If you switch to **Turn off** after the game was already called off, the panel stays on.
- Pick the clock or another page during your game, and the panel still waits for that game's final before it turns off.
- In Live games, if your team was playing in a game that wasn't the one on the board when you picked the page, the panel stays on until you go back to the Scoreboard.

## Choose what to show: the scoreboard or the clock

**Choose what to show** picks the page the panel shows: the **Scoreboard**, a **Clock** page, [Effects](/using/effects/), the [Smart board](/using/smart-board/), [Flights](/using/flights/) or [Weather](/using/weather/#the-weather-page). F1, Golf and UFC are sports you follow, which the Scoreboard puts up itself (see [F1](/using/f1/)).

- On the device page it is a list: add the pages you want, and tap one's picture to keep it up (see [Your own rotation](/using/rotation/)).
- The app picks one page, under **Showing** on its first tab (**Choose what to show** on iPhone).
- Home Assistant picks one with **Select Page**.

:::note[Coming in the next app update]
On Android, the app calls **Showing** **Choose what to show**, as the device page does.

In both apps it's the same list as on the device page, once the panel runs firmware with the list. Tap a picture there to keep it up, and the scores keep coming in behind it. With older firmware it still picks one page.
:::

The page you pick stays up through restarts and power cuts, until somebody picks another. Effects is the one exception: after a crash or a freeze the panel starts on the Scoreboard, in case the effect caused it.

#### Scores while another page is up

- With one page picked in the app or Home Assistant, the panel stops reading scores from ESPN, apart from a check once a minute of a live game it was showing.
- A list that plays, or keeps one of its screens up, keeps the scores coming behind it so your next game can take over.
- Weather checks your games now and then for its bottom line, and every minute while one is live.
- Home Assistant gets nothing about games until the Scoreboard is back.

Back on the Scoreboard, the same game is up with the score current, usually in under a second. If ESPN or your Wi-Fi is slow, the board comes up as it was and updates when the score lands. After an hour or more on another page with no game on, it says **Loading scores** and your team, or the live games it follows, usually for a second or two. Turned off, or dark at night, the panel rests the same way on any page (see **Panel on** and night mode above).

### The Clock page

The Clock page shows the time, and in most looks the date, in the panel's timezone, the one under **Time zone** on the [device page](/using/device-page-device/#set-up)'s Device tab. Pick how it looks under **Look**: on the device page, **Clock** on the Display tab, or **Clock settings** under **Choose what to show** while the Clock is up:

- **Digital:** the time in big white digits, like **7:05**, and one small line under it with the date and AM or PM, like **FRI DEC 5 PM**. Nothing on it moves. Turn off **Show date**, under the looks while Digital is picked, and the small line goes away and the numbers get as big as the screen allows. It starts on, and stays as you left it when you try another look.
- **Nixie tubes:** orange digits glowing in glass tubes, like a clock from the 1960s. On the hour the tubes run through all ten digits. On 128x64 and 192x64 there's room for AM or PM but not the date.
- **Wall clock:** a cream dial with a red second hand, and a calendar page beside it where there's room. A 64x64 panel has the day of the month in a small window on the dial. 64x64 and 128x64 don't show AM or PM.
- **Night dial:** a black dial with green glowing hands and marks, for a dark room. Wider screens have the time in figures and the date beside it, and 128x128 has the date in the corners. A 64x64 panel shows only the dial.
- **Flip cards:** white digits on split cards that flip over as the time changes.
- **Old scoreboard:** digits made of light bulbs on a green board. A bulb lights along the bottom each second, or round the edge on 128x128.
- **Ballpark sky:** the one the panel starts on. The time in the sky over a ballpark. The sun and moon cross it, and it turns to sunset and night with the time of day, by your town's sunrise and sunset when you've set a [town for the weather](/using/weather/#set-your-town), or 6:30 AM and 6:30 PM when you haven't. The panel reads those times with the town's forecast, even with the Weather card off.

**Weather**, a switch under the looks, puts the temperature and a small picture of the sky beside the date on every look: a sun, a moon, cloud, fog, rain, snow or a storm. It's off until you turn it on. The weather is your town's, the one you set as the [town for the weather](/using/weather/#set-your-town), and the temperature is in the degrees picked under **Degrees** there. With no town, the device page says **Set your town in Weather first** under the switch, and the clock stays as it is without weather. While the Clock is up the panel reads the forecast every half hour, even with the Weather card off, and during a live game of yours too. If no read works for three hours, the weather comes off the clock until one does.

With Weather on, **Ballpark sky** has your town's sky too: a few clouds when it's partly cloudy, gray with the sun, moon and stars hidden when it's overcast or foggy, and rain, snow or a storm falling behind the time. The temperature goes on the stadium's sign after the date.

Where the weather goes depends on the look and the size:

- On 64x64 the small line reads like **WED 23** and then the weather, with no room left for AM or PM. Wall clock and Night dial put it on the dial under the hands, and Old scoreboard puts it between AM or PM and the day.
- On 128x128, Wall clock and Night dial show the temperature in the top right corner in place of AM or PM, without the picture.
- On 128x64 and 192x64, the Nixie tubes get a little shorter to make room for a line with the date and the weather under them.
- Digital shows it on its small line, so with **Show date** off there is none.

Every look is laid out for each panel size. On 192x64 and 256x64, Digital, Wall clock and Night dial have some black at the sides. On 192x64 and 256x64, Nixie tubes and Flip cards show the seconds too. The looks follow **Brightness** and the night schedule like any other page. Your pick and the Weather switch stay through restarts and are in the settings backup.

Every time on the panel, on this page and everywhere else, is 12-hour. There's no 24-hour setting, whichever timezone you pick.

### The off-season clock

Separate from the Clock page, the scoreboard shows a clock of its own when there's no game to follow, so the panel isn't stuck on "No upcoming game" for months between seasons:

- **In Favorite teams**, when none of your favorites has a game scheduled, the clock is in your first favorite's colors.
- **In Live games** with nothing live, while the board shows your first favorite, between seasons the clock is in that team's colors. Under the time is its next game once it's on the schedule, like "Next: at PHI Mar 26 7:05 PM" (or "vs" at home and at a neutral site, like a bowl game), or the date until then. Football teams get it only when ESPN lists no game at all, so a bye week never shows it; other leagues get it once the next game is more than 10 days away.
- **In Live games** with no favorites, when there has been no game in the last week and none is coming, the clock is gray.

Favorite teams follows the same rule as Live games' first favorite: the clock comes up once every favorite (in the playlist, when one is playing) is between seasons, with no game listed or the next one more than 10 days away (football only with no game listed). A favorite whose game is about to start still takes the panel. It's in the colors of the favorite whose game comes first, with that game under the time, like "Next: at PHI Mar 26 7:05 PM". While the clock is up, the panel checks for a new date every 6 hours instead of every 15 minutes, so it uses less data.

On a single 64x64 panel the date goes under the time, and the next game goes in the ticker. See [Show: Favorite teams, Live games](/using/modes/).

Two cards under **What takes turns** on the [device page](/using/device-page-display/#what-takes-turns) change when this clock shows. With **Clock** off, the next game's board stays up between seasons instead, and in Live games with nothing in the last week and no favorite to show, the board says there are no live games. With **Next game** off, the clock shows whenever the panel is waiting for a game, in season too, with the next game under the time. A game in progress or just over still takes the panel, and in Favorite teams so does one about to start. In Live games, Next game matters only while nothing is live and the board shows your first favorite; the other teams' games and the final scores aren't affected.

## Heat and power protection

The panel stays at your brightness when it runs warm or its power dips, and there is nothing to clear. It tells you what happened:

- **Running warm.** When the controller's chip reads 75 °C (167 °F) or more, a small thermometer pulses slowly in the top right corner, and every two minutes the bottom line says **Running warm** in orange for 15 seconds. Both go away once the chip reads under 70 °C (158 °F). Keep the panel out of direct sun and give it some air behind it.
- **Power dipped.** When the panel restarts because its power dipped, as on a phone charger or a supply too weak for it, it lights up at half your brightness for 3 seconds, then goes to your brightness and stays there. A small plug pulses in the top right corner, and every two minutes the bottom line says **Power dipped** in red. Both go away once the panel has run 10 minutes without another dip. Use the power supply that came with the panel, not a phone charger or a USB port.

The device page shows the same words by its picture of the panel, with a sentence on what to do and no button, and the chip temperature and the count of power dips under Diagnostics.
