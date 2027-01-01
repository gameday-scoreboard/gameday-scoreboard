---
title: "Weather"
description: "Show your town's weather and forecast between games or all day, in °F or °C, with a moving sky, rain chance, wind, sunset, and posters of the UV index, gusts and storms. Free sources are built in, or use your own free Pirate Weather or Tomorrow.io API key."
sidebar:
  order: 12.6
---

Between games the panel can show the weather where you live: the temperature now, an icon for the sky, today's high and low, and the next two days. The [Weather page](#the-weather-page) fills the whole screen with a moving sky, a big picture of the weather, the next 12 hours as a line colored by how warm it gets, or one reading at a time as a poster. Before an outdoor game, the next game's board also shows the forecast for kickoff at the stadium.

The weather is free and needs no account. If you'd rather have it from Pirate Weather or Tomorrow.io, the panel can use [your own API key](#use-pirate-weather-or-tomorrowio-with-your-own-key).

## Set your town

On the [device page](/using/device-page-display/#the-other-screens)'s Display tab, open **Weather** under **The other screens**, type your town in **Town or ZIP code** and press **Look up**. That turns the forecast on between games too. If you turned its card off before and look up the same town, add it back under **What takes turns**. Any of these work:

- A US ZIP code, like `75019`
- A town and state, like `Springfield, IL` or `Portland, Maine`, which picks the right one of several towns with the same name
- A town anywhere else, like `London, Ontario` or `São Paulo`

The panel looks the town up once and shows what it found under the box, like **Found: Coppell, Texas**, within a few seconds, even while it's showing a live game. If it says **No place found**, try the town and state, or a ZIP code. Until then the panel's Weather page says **Town not found**, and the line under the panel's picture on Home says **no place found**, or, when the lookup got no answer or the answer was cut off on the way, a line above the picture says **Waiting on the forecast** or **Can't get online**. The panel tries again a little later. It does the same when it's too short on memory to start the lookup, and the page says **Looking up...** until then.

A panel nobody has given a town finds one by itself once it's online with the clock set: it asks [freeipapi.com](https://freeipapi.com/) where its internet address is, and uses that town until you set one. The town it found works like one you typed, for the Weather card, the Weather page and Flights. The device page asks **Is this your town?** under **Choose what to show** while Weather or Flights is up or in your list: **Yes** keeps it, **Change** opens a box for the right one. An internet address can be off by a town or two, or name your provider's city, so check it. A town you set yourself is never replaced, a town you cleared stays cleared, and the panel asks freeipapi.com only while it has no town.

To hide the card between games and keep the town, tap the **✕** beside **Weather** under **What takes turns** on the Display tab. **Add a card** brings it back with the same town. To forget the town, clear the box and press **Look up**.

## What it shows

The weather card takes 10 seconds of every minute, from 40 to 49 seconds past the minute, so every panel in the house shows it at the same moment, right before [your own countdown](/using/countdowns/#your-own-countdown)'s turn. It comes up wherever the board is between games: the next game's board, the [off-season clock](/using/brightness-and-clock/#the-off-season-clock), Favorite teams' cards, and the finals Live games shows. It never covers a live game, a favorite that has taken the panel, or the panel's own trouble messages. A [message](/using/messages/#a-message-between-games) on **Whenever no game is on** covers it. The ticker keeps running along the bottom.

On a wide board the temperature is big, with **Hi** and **Lo** beside it, the sky in words under it, and the next two days side by side at the bottom. A temperature of 100 or more, or -10 or below, leaves off the degree sign there so the number fits. A single 64x64 panel stacks the same things in smaller letters.

At night a clear sky shows a moon instead of a sun.

## The Weather page

**Weather** is also one of the pages under **Choose what to show**. It uses the town you set above, or the one the panel found by itself. Keep it up from the list there with no town and Home asks for one right there; the panel says **Pick your town at** and its device page's address, like **Pick your town at gameday-74de74.local**.

- **All the time:** add **Weather** to the list under **Choose what to show** on the [device page](/using/device-page/)'s Home tab and tap its picture to keep it up, or set **Select Page** to **Weather** in Home Assistant. It stays up, through restarts and power cuts, until somebody picks another page, and gives way to your own games (see [When your team plays](#when-your-team-plays)).
- **Between games:** set **After the final** to **Show the weather** (under **Between games** on the Display tab). Once your game's final has been up a while, the Weather page goes up, and the scoreboard comes back at the **Turns on** time before your next game. See [After the final](/using/brightness-and-clock/#after-the-final).

The page works whether the weather card's switch is on or off.

Its settings, **Look**, **Degrees** and **Bottom line**, are under **Weather** on the Display tab.

### When your team plays

With **Games take over** on (it's on to start), one of your favorites' games takes the panel from Weather when its start is near: the scoreboard comes up at the **Turns on** time before the start (15 minutes to start), and Weather comes back once the final has been up a while. Another team's game never takes it. While your game has the panel, Home says **Your game has the panel** and which page comes back, with a button to go back to it now. With Weather in [your list](/using/rotation/), tap its picture there instead. A page you pick once the game is near or on stays up for that game. Turn **Games take over** off to keep Weather up through your games: it's under **Before and after a game** on the Teams tab, and **When your team plays** under **Choose what to show** on Home opens it.

### What the page shows

The whole screen is the sky as it is outside your window, moving: the sun and drifting clouds on a nice day, a deck of gray cloud, fog banks, falling rain or snow, or a storm with flashes of lightning. After dark the sky turns deep blue, and a clear night has the moon and twinkling stars. A strip of ground runs along the bottom, white with snow when it's snowing.

Over the sky, top left:

- The temperature now in big numbers, like **62°**
- What it feels like outside, like **Feels like 57°** (**Feels 57°** on a single 64x64 panel)
- The sky in words, like **Some clouds**, or **Storms** for any thunderstorm, heavy ones and ones with hail too

The three start on one edge, a few pixels in from the side of the screen. Each letter has a dark edge in the sky's own color, so it reads over bright clouds and falling snow.

That's the **Sky** look, the one a new panel starts with. **Look** picks another; see [Pick a look](#pick-a-look).

### The line along the bottom

The line on the ground shows one thing at a time and moves on to the next every 5 seconds:

1. The chance of rain in the next 12 hours and the wind, like **Rain 20%  Wind 12 mph**. A single 64x64 panel gives each its own turn.
2. Today's high and low, like **Hi 74  Lo 53**. From 9 PM to midnight it's tomorrow's, like **Tomorrow 81 / 63**.
3. The next hours, one at a time in bigger letters, like **12 PM  68°**. Each time the line comes back to it, it shows a later hour: 2 hours from now, then 4, then 6, then 2 again.
4. The humidity, like **Humidity 48%**.
5. The next sunset, like **Sunset 5:22 PM**, or the sunrise when that comes first. On a single 64x64 panel a sunrise from 10 AM on, as in Alaska in winter, is **Rise 10:15** so it fits.

When rain, snow or storms have a 50% chance or more in the next 12 hours, the chance of rain's turn says when they start instead, in color, like **Storms after 4 PM** or **Rain now**, and the wind gets a turn of its own. When it's 32°F (0°C) or colder and the forecast gives a chance but doesn't say which kind, the line says **Snow**. While a game of your team or a favorite is live, every other turn is its score and clock, like **DAL 21 PHI 17  4:12 - 3rd** (**DAL 21-17** on a single 64x64 panel); two live games take those turns in turn. The rest of the line keeps coming up either way, so on a rainy game day you still see the high and low and the next hours.

The wind is in mph when the page shows °F and in km/h with °C. A turn the forecast has nothing for is skipped.

### Keep the line on one thing

If you'd rather not wait for the one you want, **Bottom line** under **Weather** on the device page holds the line still. **Takes turns** is what a new panel starts with. The others stay on one:

| Bottom line | What stays up |
|---|---|
| **High and low** | **Hi 74  Lo 53**, and tomorrow's from 9 PM to midnight |
| **Rain and wind** | **Rain 20%  Wind 12 mph**. A single 64x64 panel has room for the numbers only, the chance of rain first: **20% 12 mph** |
| **Next hours** | **12 PM  68°** in bigger letters, moving to 4 and 6 hours from now every 5 seconds and back. With four panels in a row or two rows of two, all three at once: **12PM 68° 2PM 73° 4PM 74°** |
| **Humidity** | **Humidity 48%** |
| **Sunset** | **Sunset 5:22 PM**, or the sunrise when that comes first (**Rise 10:15** on a single 64x64 panel for a sunrise from 10 AM on) |

The numbers keep up with the forecast, but nothing else takes the line: a live score doesn't show on the Weather page, and neither does rain on the way. Pick **Takes turns** to get both back. If the forecast doesn't have the one you picked, like a sunset in the far north in winter, the line shows the high and low.

The change shows on the panel right away and stays through restarts and updates.

### Pick a look

**Look** under **Weather** on the device page picks how the page draws the weather:

| Look | What the page shows |
|---|---|
| **Sky** | The sky outside filling the screen, as above. A new panel starts here. |
| **Big picture** | One big drawing of the weather on black, with the same words beside it and the same line along the bottom |
| **Day ahead** | The next 12 hours as a line across the screen, colored by how warm each hour is, with a small picture of the weather in the corner |
| **Posters** | One reading at a time, as big as fits, over a moving picture of it: the UV index, wind gusts, storms, snow and more |
| **Take turns** | A different look each time the page comes up: Sky, Big picture, Day ahead, Posters, then Sky again |

The big picture is at the left of the screen (top middle on two rows of two): the sun with its rays slowly turning, the moon with stars twinkling round it on a clear night, the sun or the moon behind a cloud, gray clouds, a cloud over drifting fog, rain or snow falling from a cloud, or a purple storm cloud whose bolt flashes white. Beside it are the temperature, what it feels like, like **Feels 57°**, and the sky in words; on two rows of two they're under it, with **Feels like** over two lines. On a single 64x64 panel a temperature of 100 or more, or -10 or below, is in smaller numbers so it fits beside the picture.

**Day ahead** draws the next 12 hours as a hill: the line is high where it's warm and low where it's cool, and its color goes from violet in the deep cold through blue at freezing, green in the 50s and gold in the 60s to orange and red in the heat, so a warm afternoon and a cold evening show at a glance. A white mark at the left is now, and a white dot runs along the line to the last hour. Under the line are the hours, every 4 hours (every 2 on four panels in a row), and over it the temperature at each of them, like **73°** (a single 64x64 panel has room for the hours only). Above it are the temperature now, what it feels like and the sky in words, with a small picture of the weather in the top right corner (a single 64x64 panel leaves out the words). A day that hardly changes draws nearly flat. If the forecast is missing some hours, the line carries on across the gap from the hour before it to the hour after, and if it's missing the last ones, the line stops where the forecast does. With no hours ahead at all, the page shows the Sky look until the next read brings them.

**Bottom line** works the same on Sky and Big picture, and so do the next hours on bigger screens. Day ahead has its hours under the line instead, so it shows no bottom line: no live score and no rain on the way. Pick **Sky** or **Big picture** to keep those on the page.

**Posters** has no bottom line either. Each poster is up for 5 seconds, then the next one slides in. The weather now is one of them, and the others keep the temperature small in the corner. On three or four panels in a row, the weather now stays up on the left and the posters take turns beside it. A poster shows only when there is something to say:

| Poster | When it shows |
|---|---|
| **Storms**: the hour they start, like **8 PM**, with **Now** if it's this hour | A storm is forecast in the next few hours, and rain is at least 5% likely in its hour |
| **UV**: the index, from **Low** to **Extreme** | The sun is up and it isn't raining |
| **Gusts** | 15 mph (24 km/h) or more |
| **Rain**: today's total, with what is still to come | Any rain today, and no snow falling |
| **Snow**: how deep it is, and how fast it's falling | Snow is falling or on the ground |
| **Heat**: what it feels like, from **High** to **Extreme** | Heat and damp together are hard on the body, as the panel works out from the temperature and the dew point |
| **Moon**: how much of it is lit tonight | At night |
| **Pressure**: with an arrow up or down when it's rising or falling, or **Steady** (a single 64x64 panel and two rows of two say **Rising** and **Falling** too) | Always. The arrow and the word need 3 hours of readings, so they come back 3 hours after a restart |
| **Dew point**: from **Dry** to **Oppressive** (**Soupy** where that doesn't fit) | Always |
| **Visibility** and **Clouds** | Always |

What matters now, like a storm on the way, strong sun or deep snow, goes first, and one of them comes back after every two others. A reading your weather source doesn't have gets no poster: Pirate Weather has no snow depth, and Tomorrow.io has it only in places. With Tomorrow.io, **Rain** is only what is still to come today, up to midnight.

With **Take turns**, the page comes up in the next look each time it goes up: when somebody picks **Weather** under **Choose what to show**, when **After the final** puts it up, when the panel restarts on it, and when the screen comes back on after the night schedule or **Panel on** turned it off. It doesn't change looks while it's up.

The change shows on the panel right away and stays through restarts and updates.

### Bigger screens

Four panels in a row (256x64) or two rows of two (128x128) keep six columns of the next 12 hours as well, two hours apart: the time, the temperature and the chance of rain, like **4PM**, **69°** and **20%**. Four in a row puts them to the right of the sky on a darker band (on black beside the big picture); two rows of two puts them on the ground under it (under the words with the big picture). With the columns always there, the line skips its next hours turn, unless you picked **Next hours**. **Day ahead** has no columns: its line stretches across the whole width instead. Three panels in a row (192x64) show three columns beside the **Big picture** look: 2, 4 and 6 hours from now.

### Messages

When the page has no forecast to show, it says why under **Weather**: **Pick your town at** and the device page's address with no town set, **Town not found** when the town couldn't be found, **Getting the forecast** while it reads, **Waiting on the forecast** when the weather service isn't answering, and **Can't get online** when there's no internet. It keeps trying. For **Waiting on the forecast**, the device page also says in how many minutes, once the panel has checked that your internet works. A live game's score still shows along the bottom, unless **Bottom line** stays on one thing.

The page dims or goes dark with the [night schedule](/using/brightness-and-clock/) like every other page.

While you picked **Weather** under **Choose what to show**, the panel still checks your games now and then for that line: as often as a panel that's off does for **Turn on for the game**, and every minute while one of your games is live. It doesn't send Home Assistant anything about games until the Scoreboard is back.

## Fahrenheit or Celsius

**Degrees** under **Weather** on the device page picks **°F**, **°C** or **Auto**, the setting a new panel starts with. Auto uses °F when your town is in the United States (or one of the few other places that use it) and °C anywhere else. With no town set yet, it goes by the panel's time zone: °F in the US time zones, °C in the others. The device page shows which one Auto picked, like **Auto (°F now)**.

The setting covers the weather card, the Weather page, the kickoff forecast on the board, and the forecast in the ticker ("12C Cloudy at Ryan Field"). Switching it needs no new read: the board changes at once.

## The forecast for kickoff

Before a football, baseball or soccer game at an outdoor stadium, the next game's board shows a small icon for the sky and the temperature expected at kickoff. On a wide board it sits between the two logos, where the game clock goes once the game starts; on a single 64x64 panel it sits between the two scores, as the icon and the number. It goes away when the game starts, and it never shows for a dome or an arena (a venue ESPN lists as indoors).

For a kickoff after sunset at a US stadium, a clear sky shows a moon instead of a sun. Sunset goes by the date and the stadium's state, so a 5 PM kickoff in mid-November shows a sun in Florida and a moon in Massachusetts.

The forecast is ESPN's when ESPN has one for the game, which it usually does for NFL, college football and baseball games a few days out. That's the same forecast the ticker already shows ("54F Clear at Ryan Field"). When ESPN has none, which is most soccer games and games further out, the panel gets the hour of kickoff at the stadium's city itself, as soon as the game is 15 days away or closer: from the National Weather Service for a stadium in the US once kickoff is about six days away, and from Open-Meteo before that and everywhere else. Then the ticker shows that forecast too.

This works without a town set and whether the weather card is on or off. The panel keeps the forecasts of the last 16 games it read, one for each favorite you can add, so with Favorite teams turning its cards, each game's forecast is read at most once every three hours (a game moved to another time or stadium is read again). Like the weather card's, these reads only start while the next ESPN read is at least 25 seconds away, so they never hold up the scores. While ESPN isn't answering and the panel waits to try it again, that wait counts as the gap, so the weather, the kickoff forecast, the ticker's other scores, Flights and F1 and UFC keep updating.

## How often it reads

The panel reads the forecast every 30 minutes, and once right after you set a town, change the time zone or the panel starts. Just after midnight it reads again, and until that read comes in the card already shows the new day's high and low. While a game it follows is live it waits, so the forecast never takes time from the scores, and reads again once the game ends. Two things don't wait. A town with no forecast yet, set during the game or found when the panel starts, gets its first one a few seconds after the town is found, between two score reads. In the US that first one is Open-Meteo's, and the National Weather Service's days follow when the game ends. And while the Weather page is on screen, or the Clock with its [Weather switch](/using/brightness-and-clock/#the-clock-page) on, the forecast keeps its 30 minutes, live game or not.

The hours, sunrise and sunset follow the panel's clock, the nights the clocks change for daylight saving time included: a forecast read the evening before already names the hours after 2 AM by the new time. On the night the clocks spring forward, the columns, the next hours on the line and the day ahead count only the hours that come: 2 hours after midnight is 3 AM, and no column is left empty for the 2 AM the clock skips.

The weather now, the temperature and the sky at this moment, is read apart from the forecast, every 15 minutes, by the same rules: it waits during a live game unless the Weather page, or the Clock with its Weather switch on, is on screen. Airports send a report about once an hour, and a new one within minutes when the weather turns, so a storm is on the panel soon after the station reports it.

If a read fails, the panel tries again a little later, waiting longer each time it fails. The device page says when the last good read was and which service the forecast came from, and after a failed read how many minutes are left before the next try, counting down while the page is open. With no internet, and no forecast or one over three hours old, it says **Can't get online** instead. A forecast more than 3 hours old leaves the rotation until a read works again.

## Where the weather now comes from

This section and the next are about the usual sources, which a new panel uses. With [your own Pirate Weather or Tomorrow.io key](#use-pirate-weather-or-tomorrowio-with-your-own-key), the weather now and the forecast both come from that service.

The temperature and the sky on the panel now are what the weather station nearest your town reports, not a forecast. The stations are at airports, all over the world, and their reports come from the [Aviation Weather Center](https://aviationweather.gov/) of the US National Weather Service, which needs no account or key.

The panel picks the nearest station with a report less than 90 minutes old and a temperature in it. When that one is down or its last report is older, it takes the next nearest, looking up to about 70 miles (110 km) away. With no station that near, or when the Aviation Weather Center doesn't answer for that long, the weather now is Open-Meteo's estimate for your town. Everything ahead is always the forecast: the next hours, the chance of rain, the high and low, sunrise and sunset. If it's warmer or colder at the station than the forecast's high or low for today, the high or low moves to match. Humidity and wind are the forecast's too, and **Feels like** is the forecast's difference from the temperature, added to the station's. The dew point, how far you can see and gusts on the [Posters](#pick-a-look) are the station's when its report has them.

A station a few miles away can have rain when your street is dry, or the other way round.

The Aviation Weather Center gets your town's place on the map, to about half a mile, and the panel's firmware version. Nothing else about you or the panel goes to it.

Current conditions: NOAA Aviation Weather Center station reports.

## Where the forecast comes from

For a town in the United States, Puerto Rico, Guam, the US Virgin Islands, American Samoa or the Northern Mariana Islands, each day's high, low and sky come from the [National Weather Service](https://www.weather.gov/) (NWS), the US government's forecast. The low is that night's, as the Weather Service gives it. Everywhere else they come from [Open-Meteo](https://open-meteo.com/), a free weather service.

Open-Meteo also finds your town, and has the next hours, the chance of rain, and sunrise and sunset, in every country. When the National Weather Service doesn't answer, Open-Meteo's days fill in until it does, so the forecast is never blank for it. The line under your town, under **Weather** on the Display tab, says which one the days came from, like **Forecast from the National Weather Service**.

Neither one needs an account or key. Your town and the panel's time zone go to Open-Meteo, the time zone so that its days are your days. The National Weather Service gets the town's location and the panel's firmware version. Nothing else about you or the panel goes to either. For the kickoff forecast the panel sends Open-Meteo the stadium's city, like "Green Bay, WI", and asks the National Weather Service or Open-Meteo about that city's location. When the National Weather Service doesn't answer, Open-Meteo has that read too.

To find its town when none is set, the panel asks [freeipapi.com](https://freeipapi.com/), a free service with no account or key, where its internet address is. The request carries the address it comes from and nothing else. It asks up to three times each time it starts, and stops for good once it has a town or you set or clear one.

## Use Pirate Weather or Tomorrow.io with your own key

The sources above need nothing from you, and a new panel uses them. If you'd rather have your weather from [Pirate Weather](https://pirateweather.net/) or [Tomorrow.io](https://www.tomorrow.io/weather-api/), forecast services that cover the whole world, the panel can read either one with an API key from a free account of your own:

1. Sign up at [pirateweather.net](https://pirateweather.net/) or [tomorrow.io](https://www.tomorrow.io/weather-api/) and copy your API key.
2. On the device page's Display tab, open **Weather** under **The other screens** and tap the one you signed up with under **Weather from**, at the bottom.
3. Paste the key into the box that opens and press **Save**. The panel keeps a key for each, so you can switch between them.

What changes with your own key:

- **All of your town's weather comes from that service**: the weather now, the next hours, the chance of rain, the highs and lows, and sunrise and sunset. The high is the day's and the low is that night's.
- **The line under your town names it**: **Forecast from Pirate Weather**, or **Powered by Tomorrow.io**.
- **It replaces the airport weather stations.** The usual sources check those about every 15 minutes, and your own source is read every 30, so rain that just started can take longer to show.

Finding your town and the [forecast for kickoff](#the-forecast-for-kickoff) stay with the usual sources.

If your source can't be used, the panel goes back to the usual sources by itself, keeps trying, and says why under the key. When those don't answer either, as with the internet out, its last forecast stays up for up to 3 hours:

| What it says | What to do |
|---|---|
| The service **didn't take the key** | A new Pirate Weather key can take 20 minutes to start working. The panel tries the key again by itself, within the hour, or once your game is over if it follows a live one. To try right away, press **Clear** and paste it in again. |
| **This key's free calls are used up for now** | Wait: Pirate Weather counts by the month, Tomorrow.io by the hour and the day. Or use the key on fewer panels. |
| The service **didn't answer** | Nothing. The panel uses it again once it answers. |

The panel reads your source every 30 minutes, 48 times a day. A free Pirate Weather account has 10,000 calls a month, so up to six panels can share one key. Tomorrow.io lists 500 calls a day and 25 an hour for a free account, so up to ten can, less whatever else uses the key, such as Home Assistant.

A key stays on the panel and goes only to the service it is for. The device page shows that one is saved, never the key itself, and it isn't in a settings backup or a problem report. **Clear** removes the key for the source you have picked, and a factory reset removes both. The service gets the key, your town's location and the panel's firmware version, and nothing else about you or the panel.

Tap **The usual sources** under **Weather from** to go back at any time. Your keys stay saved for the next time.

## In a backup

The town, the switch, **Degrees**, **Bottom line**, **Look** and **Weather from** are kept in a [settings backup](/using/backup/). The key isn't. Restoring leaves a key the panel already has as it was. On a panel with no key, like a new one or one after a factory reset, paste yours in again; until you do, the weather comes from the usual sources.
