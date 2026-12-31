---
title: "Flights"
description: "The planes flying near your home on the panel as a radar scope, a night map, a globe, a view from beside the plane or an airport flight board: callsign, airline, route, aircraft type, altitude, speed and distance, from free community flight data or your own ADS-B receiver."
sidebar:
  order: 13.6
---

**Flights** shows the planes flying near your home in place of the scoreboard: the callsign of the one highest in your sky, airline, route and aircraft type, how high and fast it's going, and how far away it is and in which direction. It's one of the pages under **Choose what to show**. It needs no account and no setup beyond the town you already gave [Weather](/using/weather/).

## Turning it on

- **All the time:** add **Flights** to the list under **Choose what to show** on the [device page](/using/device-page/)'s Home tab and tap its picture to keep it up, or set **Select Page** to **Flights** in Home Assistant. It stays up, through restarts and power cuts, until somebody picks another page, and gives way to your own games (see [When your team plays](#when-your-team-plays)). From the list, the panel keeps reading scores behind it. Picked in Home Assistant, it checks when your teams play next, and a live game once a minute.
- **Between games:** set **After the final** to **Show flights** (under **Between games** on the Display tab). Once your game's final has been up a while, Flights goes up, and the scoreboard comes back at the **Turns on** time before your next game. See [After the final](/using/brightness-and-clock/#after-the-final).

## Setting it up

Flights uses the town you set for [Weather](/using/weather/) as home. If no town is set, the panel says **Pick your town at** and its device page's address, like **Pick your town at gameday-74de74.local**.

Tap **Flights**' picture in the list on Home to keep it up. Home then shows the town the panel found by itself, or a box for your ZIP code or town. **Flights settings** under it opens the rest. The same page is **Flights** on the device page's Display tab, under **The other screens**:

- **Within**: how far from home a plane can be: 5, 10, 15, 25 or 50 miles, or 10, 15, 25, 40 or 80 km when Weather uses Celsius. A new panel starts at 10 miles (15 km).
- **Looks**: the ways the panel draws the plane. Tap each one on or off: one stays on screen, more take turns. See [What the panel shows](#what-the-panel-shows).
- **Beside the radar**: **One plane** has your plane's details in full next to the Radar look. **Closest planes** has a few lines each for the planes nearest you: three on most screens, two on 64x64 and four on 128x128. It's there while Radar is on.
- **Rare planes** and **Which planes**: see [Rare planes](#rare-planes).
- **When the sky is empty** and **Show the Space Station passing over**: what the panel shows with no plane near.
- **ADS-B receiver** and **adsb.lol key**, under **Where the planes come from**: both optional, see [Faster updates](#faster-updates).
- **Read adsb.lol every**, in the same place: 3 minutes to start. It only matters while the panel is on its backup source, see [If adsb.fi doesn't answer](#if-adsbfi-doesnt-answer).

The status line says what the panel is doing, like **8 planes nearby, from adsb.fi, read 20 s ago**, or **Watching for rare planes** while another page is up and rare planes take the panel. The age at the end counts up from the last good read and starts over at the next one.


### When your team plays

With **Games take over** on (it's on to start), one of your favorites' games takes the panel from Flights when its start is near: the scoreboard comes up at the **Turns on** time before the start (15 minutes to start), and Flights comes back once the final has been up a while. Another team's game never takes it. While your game has the panel, Home says **Your game has the panel** and which page comes back, with a button to go back to it now. With Flights in [your list](/using/rotation/), tap its picture there instead. A page you pick once the game is near or on stays up for that game. Turn **Games take over** off to keep Flights up through your games: it's under **Before and after a game** on the Teams tab, and **When your team plays** under **Choose what to show** on Home opens it.

## What the panel shows

The page is about one plane: the one highest in your sky, the easiest one to spot from where you are. A plane about to pass right overhead goes ahead of it, and a [rare plane](#rare-planes) goes ahead of both. The page stays on its plane until another is clearly higher, so it doesn't flip between two planes at about the same height. Eight looks draw it. A new panel has all of them on and shows each for 24 seconds. Under **Looks**, tap off the ones you don't want:

- **Radar**: a radar scope around home with north at the top, its outer ring at your **Within** distance and a line sweeping round it. Every plane nearby is on it where it really is, drawn as a small plane pointing the way it's flying, with your plane in gold. **Beside the radar** picks what is next to it.
- **Tilted radar**: the same radar seen at an angle, with every plane up at its height over the spot it's flying above.
- **Ride along**: your plane from behind, with the ground going by under it.
- **Night map**: the planes over a map of the roads, water and runways around your town. The panel downloads the map of your area once it knows your town.
- **All around you**: the sky as you'd see it turning round on the spot, with each plane in the direction and at the height to look for it.
- **Flight board**: an airport departure board for your plane. A bar in the airline's colors has its name, the route is big and gold, and the altitude and speed are big numbers.
- **The trip**: the plane's route as a line from the airport it left to the one it's flying to, with the plane on the line as far along as it has flown: the part flown in gold, the rest in gray dots. Under it, where the plane is in its flight in light blue, like **Climbing out of DFW**, **Cruising**, **Descending** or **Landing at DAL in 6 min** (**In flight** when the plane sends neither its altitude nor its climb), then the time to go, like **ATL in 1h 52m** (or **From LAX** once it's landing), and the altitude. The time to go is at the plane's speed now, in a straight line, so a plane below 10,000 feet that isn't close to landing there shows no time. The trip needs the plane's route: for a plane with no known route it shows the Flight board's card instead.
- **Globe**: your plane's route across the Earth, with day and night where they are now. For a plane with no known route it shows where the plane is and which way it's flying.

The trip sits out its turn while your plane's route isn't known, and Night map while the panel has no map of your area, unless it's the only look you have on.

On a 256x64 or 128x128 screen every look fills the whole screen. See [Bigger screen](/using/panel-sizes/#bigger-screen-256x64-and-128x128).

Each look shows as many of these as fit the panel:

- the callsign, like **AAL2192**, or the registration when the plane has no callsign. During an emergency (squawk 7500, 7600 or 7700, or an emergency the plane declares) it is red.
- the airline, like **American**
- the route in gold, like **DFW > ORD**, when one is known and it fits where the plane is and the way it's heading. Otherwise the registration or the aircraft type.
- the aircraft type, like **737-800**
- the altitude above sea level and the ground speed, with an arrow on the Flight board when the plane is climbing or descending
- on The trip, how far along its route the plane is and where it is in its flight
- how far away it is and in which direction, like **2.4 mi SW**. **All around you** says where to look instead: which way and how many degrees up. The degrees are from where you are: in a town well above sea level, like Denver, the panel takes the town's own height off the plane's altitude first. Until it has read that height it counts from sea level.

When a plane's heading and speed will bring it within about a mile and a quarter of home in the next three minutes, the panel counts down to it in light blue, like **Over in 40s** or just **40s**, depending on the look and the size of the panel.

The panel reads the planes every 3 minutes, and in between it moves each one along its heading at its speed, so the planes on the radar and the distance keep moving. A plane that turns, or a new one, shows at the next read. For reads every few seconds, see [Faster updates](#faster-updates).

### Rare planes

A military plane, or a notable one, takes the page first when it's within your **Within** distance. For its first 20 seconds on the page it shows with a banner across the top in place of the look: **RARE PLANE MILITARY** on red for a military plane, **RARE PLANE A380** (its type) on gold for a standout type, **RARE PLANE NOTABLE** on gold for another notable one. Under the banner are its callsign, its type, what makes it stand out, like **Biggest airliner**, its altitude and where to look. Then the page goes back to your look, still on that plane. A rare plane first seen while the page looks farther out gets its banner when it comes within your distance. A single panel shows a shorter banner, like **MILITARY** or **RARE A380**.

The two settings are in Flights settings, on the Display tab under **Flights**:

- **Rare planes**: **On Flights** (to start), **Off** or **Take the panel**. Off, a rare plane is picked like any other. **Take the panel** does what On Flights does, and a rare plane also shows over any other page (see [Rare planes on any page](#rare-planes-on-any-page)).
- **Which planes**: **Military**, only planes adsb.lol marks as military, or **Notable** (to start), which adds the planes adsb.lol marks as interesting, like NASA and government planes, and standout types: the A380, the 747, the Beluga, the Dreamlifter, the An-124, the C-5 Galaxy, the B-52, the B-1 and B-2 bombers, the U-2, the AWACS, the E-6, the V-22 Osprey, the Chinook, the Black Hawk, the DC-3, the MD-11 and DC-10, and warbirds like the B-17, the B-29, the P-51 Mustang and the Spitfire.

A rare plane on the ground doesn't count: it has to be up there to look at.

### Rare planes on any page

With **Rare planes** on **Take the panel**, a rare plane within your **Within** distance takes over the panel for 20 seconds with its banner, whatever is on the screen: the scoreboard, the clock, an effect, the weather, a picture in [your list](/using/rotation/). Then the page that was up is back where it was. It's off until you pick it.

It never takes over:

- in **Live games**, a [playlist with a sport in it](/using/playlists/#sports-in-a-playlist) or a tournament row while you have a favorite team. Those follow whole leagues, so the panel can't tell when one of your teams plays. A golfer, driver or fighter alone isn't a favorite team. With no favorite team, planes take over there too.
- in **Favorite teams**, during a game of your own teams, from the **Turns on** time before the start (15 minutes to start) until the final has been up a while. Another team's live game doesn't hold it off.
- in **Favorite teams**, until the panel has read every favorite's game, about a minute for each one after a restart, and on the day of a game whose start isn't set yet
- while the driver, golfer or fighter you follow is on the Scoreboard. **Live games** goes by the sports you tapped, not by who you follow, so there they don't hold it off.
- while the panel is off, or dark for the night
- over a message, a banner, a game you're [keeping score](/using/keep-score/) of, a picture you tapped **Show now** on, or a screen about Wi-Fi or the internet

If one of those starts while the plane is up, the plane makes way at once. While Live games, one of your games or a dark screen holds rare planes off, the status line in Flights settings says so.

Each plane takes over once in 12 hours, so a helicopter that circles all afternoon shows once, and a plane that already had its banner on Flights doesn't come back on another page. At most 3 planes take over in an hour.

To spot one, the panel keeps reading the planes near home while another page is up: every 10 seconds from your own [ADS-B receiver](#faster-updates), or every 5 minutes from adsb.lol without one. A plane can cross your sky in less than 5 minutes, so without a receiver the panel misses some. In **Favorite teams**, with Clock, Effects or the Smart board kept up, it also reads when your teams play, so it knows to stay out of the way.

## When the sky is empty

When no plane is within your **Within** distance, **When the sky is empty** in Flights settings picks what the panel shows until one is:

- **Look farther out**: the panel reads out to 50 miles (80 km when Weather uses Celsius) and the page is about the nearest plane it finds. **Radar**, **Tilted radar**, **Ride along**, **All around you** and **Globe** stay up, show that plane and say **Quiet sky** or **Quiet**. In place of **Flight board**, **The trip** and **Night map** it shows **Quiet sky, looking out 50 mi** beside a radar scope out to that distance, with the nearest plane in gold: its callsign, how far away it is and in which direction, and its route when one is known (a single panel says **Quiet** and the distance under the radar, with the plane's callsign and distance). A new panel starts here. Once a plane comes within your distance, the page is about it again. With **Within** already at 50 miles, the panel keeps its distance and says **Quiet sky**.
- **Show the weather**: the [Weather](/using/weather/) page's look for your town, until a plane comes within your distance.
- **Show the clock**: the time, the date, and **No planes within 10 mi** under them (**Quiet sky** on a single panel).

## The Space Station

With **Show the Space Station passing over** on (it's on to start), the page shows the International Space Station while it is more than 10 degrees above the horizon from your home, whether or not there are planes nearby. A pass lasts a few minutes. The page says **ISS overhead**, where to look, like **Look NW, 62° up** (on a single panel **Look NW** and **62° up**), and whether you can see it:

- **Bright**: the Station is lit by the sun while the sky at your home is dark, so you can see it with your own eyes as a bright, steady dot moving across the sky.
- **Daytime**: the sky at your home is too light to see it.
- **In shadow**: the Station is in the Earth's shadow, so it's dark.

On a screen two panels wide or bigger, the bottom line also says what the planes are doing, like **No planes within 10 mi**.

## Messages

Instead of a plane, the panel shows a message when it has none to show:

- **Looking for planes**: the first read hasn't come back yet.
- **No planes within 10 mi**: nothing is flying within your **Within** distance right now. Planes on the ground show only when nothing is in the air. With **Look farther out**, this shows until the next read, 3 minutes at most, has looked farther.
- **Quiet sky**, **Looking out 50 mi**: no plane is within your distance, and the next read, within 3 minutes, looks out to 50 miles.
- **Quiet sky**, **No planes within 50 mi**: looking farther out found no plane either.
- **Can't reach flight data**: the panel couldn't read the planes. It keeps trying.
- **Flight data paused**: adsb.fi isn't answering and the backup's free daily limit is used up (see below). The line under it says when it comes back.

## Where the data comes from

Plane positions come from [adsb.fi](https://adsb.fi), a free, community-run network of ADS-B receivers. When adsb.fi doesn't answer, they come from [adsb.lol](https://www.adsb.lol), another community-run network, whose data is open under the [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1.0/) license. Routes come from [adsbdb](https://www.adsbdb.com), a free flight route database. Where the Space Station is comes from [Where the ISS at?](https://wheretheiss.at), a free position service. None of them needs an account. The map in **Night map**, **Ride along** and **All around you** is map data © [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors, under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1.0/).

If Flights is useful to you, please support them: [share your own ADS-B receiver](https://adsb.fi) with adsb.fi's network, [sponsor adsb.lol](https://www.adsb.lol/sponsor), or [share your receiver](https://www.adsb.lol/docs/get-started/introduction) with adsb.lol's.

The panel reads planes only while Flights is on screen and the panel is lit, or, with **Rare planes** on **Take the panel**, every 5 minutes with another page up. On screen, it reads adsb.fi every 30 seconds, and adsb.fi has no daily limit.

### If adsb.fi doesn't answer

After two reads of adsb.fi fail in a row, the panel reads adsb.lol, and the status line says **from adsb.lol**. It tries adsb.fi again every 15 minutes and goes back to it the first time it answers.

adsb.lol is read less often, because it has a daily limit. Without a key, adsb.lol allows 500 reads a day for each home internet connection. At one read every 3 minutes, a panel with Flights on screen all day uses 480 of them, so the planes last the whole day, and it never reads sooner than that when Flights takes turns with other pages. Other panels and devices in your home that use adsb.lol count toward the same 500. If they run out, the panel shows **Flight data paused** until adsb.lol's day starts over at midnight UTC.

### More than one panel

On adsb.fi, any number of panels is fine. On adsb.lol, every panel in your home shares the 500 reads, so with more than one on Flights, raise **Read adsb.lol every** under **Where the planes come from** on each of them:

| Panels on Flights | Read adsb.lol every |
| --- | --- |
| 1 | 3 min |
| 2 | 6 min |
| 3 | 9 min |
| 4 | 12 min |
| 5 | 15 min |

The planes keep moving between reads, however long you pick. A panel that reads your own ADS-B receiver doesn't count. The [local API](/using/local-api/) takes any whole number of minutes from 3 to 30.

A route is looked up once for the plane the page is about (the nearest plane while it looks farther out) and kept for 3 hours.

The Space Station's position is read every 2 minutes while Flights is on screen, and every 15 seconds once it is within about 1,500 miles of your home, so a pass shows within seconds of the Station rising past 10 degrees. These reads don't count toward adsb.lol's limit.

## Faster updates

Out of the box, Flights needs nothing from you: the panel reads the planes every 30 seconds and moves them along in between. Two things are optional.

| | How often the panel reads | What you need |
| --- | --- | --- |
| Nothing set up | Every 30 seconds, or every 3 minutes while adsb.fi doesn't answer | Nothing |
| A free adsb.lol key | The same, or every 90 seconds while adsb.fi doesn't answer | To fill in a short form and wait for an email |
| Your own ADS-B receiver | Every 10 seconds | A small radio at home that picks up planes |

A key only helps on the days adsb.fi is down, so most homes can skip it.

### Get an adsb.lol key

A key is a long code from adsb.lol. It's free. adsb.lol is run by volunteers who read each request themselves, so the key can take a while to arrive.

1. Open adsb.lol's [Request a key](https://www.adsb.lol/request) form.
2. Type your **Name** and **email** yourself. If your browser offers to fill in the form for you, don't let it: it can put things in boxes you can't see, and the request may then be turned away. Outlook, Hotmail and Live addresses often don't get adsb.lol's emails, so use another address if you have one.
3. Leave **Company** empty.
4. Leave **Receiver id** empty. That box is only for people who own a plane-tracking radio and share it with adsb.lol.
5. Under **What will you use it for?**, say it in your own words. For example: "A small display at home, a personal project, that shows the planes flying near my house."
6. Under **How are you complying with the ODbL 1.0 licensing terms?**, say how the data is used. That question is about giving adsb.lol credit and not keeping its data to yourself. For example: "It only shows the planes on a screen at home. It doesn't save or share the data, and adsb.lol is credited as the source."
7. Tick the box that says you understand how your details are used. Leave the box about commercial or organisational use unticked for a panel at home.
8. Press **Send request**. A **Thank you** page opens. Keep it open for the next two steps.
9. Under **Verify your email**, press **Send the verification email**. Your email app opens a new message that is already filled in: send it as it is. In Gmail the message stays on screen after it sends, with **Message sent** in the corner: that is all it does, so close that tab. The email has to come from the same email address you typed in the form. If nothing opens, write a new email yourself to the address shown on that page, with the subject `verify`.
10. Under **Check it later**, copy the link and save it somewhere. It shows how your request is doing.
11. Within a minute or so, adsb.lol emails you back with the subject **verify your adsb.lol request**. Open it and press the link in it within 24 hours, or the request is deleted. If it doesn't come, look in your spam folder. A page that says **email verified** opens: your request is now waiting for someone at adsb.lol to read it, and there is nothing more to do today.
12. Wait for the key. adsb.lol emails you a login link when it's ready. Open it and copy the key from the page.
13. Open the panel's device page, or the phone app, and go to **Flights**. Under **Where the planes come from**, paste the key into **adsb.lol key**.

While adsb.fi doesn't answer, the panel now reads adsb.lol every 90 seconds. The box shows **Key saved** and never shows the key again, and a [settings backup](/using/backup/) leaves it out, so keep the key somewhere safe.

With a key, adsb.lol allows 1,000 reads a day in place of 500. Every panel you paste the key into shares them, so with more than one panel on Flights, still raise **Read adsb.lol every** as in [More than one panel](#more-than-one-panel). The panel reads twice as often as that row says.

### Use your own ADS-B receiver

An ADS-B receiver is a small radio, often a Raspberry Pi with an antenna, that picks up planes straight from the air. If you already have one on your home network, the panel can read it every 10 seconds, with no daily limit. If you don't have one, skip this.

1. On a computer, open your receiver's map, the page where you watch planes.
2. Copy the address from the top of the browser, like `http://192.168.1.50/tar1090/`.
3. On the panel's device page or the phone app, go to **Flights**, and paste it into **ADS-B receiver** under **Where the planes come from**.

The line under it says **from your receiver** once it works. If it doesn't, try the address that fits your receiver:

| Your receiver's map looks like | Type this |
| --- | --- |
| `http://192.168.1.50/tar1090/` | The same address, or just `192.168.1.50` |
| `http://192.168.1.50/skyaware/` | The same address |
| `http://192.168.1.50/dump1090/gmap.html` | The same address |
| `http://192.168.1.50:8080/` (SkyAware on port 8080) | `http://192.168.1.50:8080/data/aircraft.json` |

The panel works with tar1090, readsb and dump1090. If the receiver stops answering twice in a row, the panel reads adsb.fi until it answers again.

## Your location

The first time Flights is up for a town, the panel may read the town's forecast from [Open-Meteo](https://open-meteo.com) for its height above sea level, even with the Weather card off. It sends the town's location and the panel's time zone, and keeps the height it gets. With [Pirate Weather](/using/weather/#use-pirate-weather-or-tomorrowio-with-your-own-key) set up, the height comes from there.

Each read to adsb.fi or adsb.lol sends your home rounded to two decimal places, about a kilometer, and the **Within** distance, or 50 miles while the panel looks farther out. A route lookup sends only the plane's callsign. The map of the area comes from our own server, once after each start and every 30 days, even if you never open Flights. The panel asks for the half-degree square your town is in, up to 35 miles on a side, not for the town. A read of the Space Station's position sends nothing about you: the panel works out where to look itself. Your receiver is read on your own network, so nothing about it leaves your home.
