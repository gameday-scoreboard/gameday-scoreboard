---
title: "Flights"
description: "The planes flying near your home on the panel as a radar scope, a view out the window or an airport flight board: callsign, airline, route, aircraft type, altitude, speed and distance, from free community flight data or your own ADS-B receiver."
sidebar:
  order: 13.6
---

**Flights** shows the planes flying near your home in place of the scoreboard: the nearest one's callsign, airline, route and aircraft type, how high and fast it's going, and how far away it is and in which direction. It's the fifth page under **Showing**, after the Scoreboard, the Clock, Effects and the Smart board. It needs no account and no setup beyond the town you already gave [Weather](/using/weather/).

## Turning it on

- **All the time:** set **Showing** to **Flights** on the [device page](/using/device-page/)'s Home tab, or **Select Page** in Home Assistant. It stays up, through restarts and power cuts, until somebody picks another page, and gives way to your own games (see [When your team plays](#when-your-team-plays)). While it's up the panel reads only when your teams play next, not their scores.
- **Between games:** set **After the game** to **Show flights** (under **Screen** on the Display tab). Once your game's final has been up a while, Flights goes up, and the scoreboard comes back at the **Turns on** time before your next game. See [Game-day wake and after the game](/using/brightness-and-clock/#game-day-wake-and-after-the-game).

## Setting it up

Flights uses the town you set for [Weather](/using/weather/) as home. If no town is set, the panel says **Pick your town at** and its device page's address, like **Pick your town at gameday-74de74.local**.

Pick **Flights** under **Showing** and it's set up right there: the town (found by the panel itself, or a box that asks for a ZIP code), **Look**, **Within**, **Your window faces**, **When the sky is empty** and **Show the Space Station passing over**. The **Flights** card on the Customize tab keeps the look, distance and window settings, plus your own ADS-B receiver.

The **Flights** card on the device page's Customize tab has these settings:

- **Within**: how far from home a plane can be: 5, 10, 15, 25 or 50 miles, or 10, 15, 25, 40 or 80 km when Weather uses Celsius. A new panel starts at 10 miles (15 km).
- **Facing**: the way your window faces. The panel then shows the nearest plane in that direction, the one you can see, and falls back to the nearest plane anywhere when nothing is that way. **Any direction** shows the nearest plane.
- **Look**: how the panel draws the plane: **Take turns**, **Radar**, **Out the window** or **Flight board**. See [What the panel shows](#what-the-panel-shows).
- **ADS-B receiver** and **adsb.lol key**: both optional, see [Faster updates](#faster-updates).

The card's status line says what the panel is doing, like **8 planes nearby, from adsb.lol, read 20 s ago**. The age at the end counts up from the last good read and starts over at the next one.


### When your team plays

With **Games take over** on (it's on to start), a game of your own teams, the team the panel is set to or one of your favorites, takes the panel from Flights when its start is near: the scoreboard comes up at the **Turns on** time before the start (15 minutes to start), and Flights comes back once the final has been up a while. Another team's game never takes it. While your game has the panel, Home says **Your game has the panel** and which page comes back, with a button to go back to it now. A page you pick once the game is near or on stays up for that game. Turn **Games take over** off, right under **Showing** on Home with Flights up, to keep Flights up through your games.

## What the panel shows

The page is about one plane: the nearest one, or the nearest one the way your window faces. It stays on that plane until another is clearly nearer, so it doesn't flip between two planes at about the same distance. **Look** on the Flights card picks how the panel draws it:

- **Radar**: a radar scope around home with north at the top, its outer ring at your **Within** distance and a line sweeping round it. Every plane nearby is on it where it really is, pointing the way it's flying: your plane in gold with a ring round it, the others in light blue, a plane with an emergency in red. Your plane's details are beside the scope, or under it on a single panel.
- **Out the window**: your plane crossing the sky over a skyline, in the direction it's really flying and higher up the higher it is, with a contrail behind it and up to three other planes far off. The sky follows the time of day: blue by day, orange at sunset, dark with stars at night. A small plane is drawn with a propeller.
- **Flight board**: an airport departure board for your plane. A bar in the airline's colors has its name, the route is big and gold, and the altitude and speed are big numbers.
- **Take turns**: the three looks one after another, 24 seconds each. A new panel starts here.

On a 256x64 or 128x128 screen every look fills the whole screen. See [Bigger screen](/using/panel-sizes/#bigger-screen-256x64-and-128x128).

Each look shows as many of these as fit the panel:

- the callsign, like **AAL2192**, or the registration when the plane has no callsign. During an emergency (squawk 7500, 7600 or 7700, or an emergency the plane declares) it is red.
- the airline, like **American**
- the route in gold, like **DFW > ORD**, when one is known and it fits where the plane is and the way it's heading. Otherwise the registration or the aircraft type.
- the aircraft type, like **737-800**
- the altitude and ground speed, with an arrow on the Flight board when the plane is climbing or descending
- how far away it is and in which direction, like **2.4 mi SW**

When a plane's heading and speed will bring it within about a mile and a quarter of home in the next three minutes, the panel counts down to it in light blue, like **Over in 40s** or just **40s**, depending on the look and the size of the panel.

The panel reads the planes once a minute, and in between it moves each one along its heading at its speed, so the planes on the radar and the distance keep moving.

## When the sky is empty

When no plane is within your **Within** distance, **When the sky is empty** under **Showing** on Home picks what the panel shows until one is:

- **Look farther out**: the panel reads out to 50 miles (80 km when Weather uses Celsius) and shows **Quiet sky, looking out 50 mi** beside a radar scope out to that distance, with the nearest plane in gold: its callsign, how far away it is and in which direction, and its route when one is known. A new panel starts here. Once a plane comes within your distance, the page is about it again. With **Within** already at 50 miles, the panel keeps its distance and says **Quiet sky**.
- **Show the weather**: the [Weather](/using/weather/) page's look for your town, until a plane comes within your distance.
- **Show the clock**: the time, the date, and **No planes within 10 mi** under them.

## The Space Station

With **Show the Space Station passing over** on (it's on to start), the page shows the International Space Station while it is more than 10 degrees above the horizon from your home, whether or not there are planes nearby. A pass lasts a few minutes. The page says **ISS overhead**, where to look, like **Look NW, 62° up** (on a single panel **Look NW** and **62° up**), and whether you can see it:

- **Bright**: the Station is lit by the sun while the sky at your home is dark, so you can see it with your own eyes as a bright, steady dot moving across the sky.
- **Daytime**: the sky at your home is too light to see it.
- **In shadow**: the Station is in the Earth's shadow, so it's dark.

Along the bottom on two panels, the page says what the planes are doing, like **No planes within 10 mi**.

## Messages

Instead of a plane, the panel shows a message when it has none to show:

- **Looking for planes**: the first read hasn't come back yet.
- **No planes within 10 mi**: nothing is flying within your **Within** distance right now. Planes on the ground show only when nothing is in the air. With **Look farther out**, this shows until the next read, a minute at most, has looked farther.
- **Quiet sky**, **Looking out 50 mi**: no plane is within your distance, and the next read, within a minute, looks out to 50 miles.
- **Quiet sky**, **No planes within 50 mi**: looking farther out found no plane either.
- **Can't reach flight data**: the panel couldn't read the planes. It keeps trying.
- **Flight data paused**: the free daily limit is used up (see below). The line under it says when it comes back.

## Where the data comes from

Plane positions come from [adsb.lol](https://www.adsb.lol), a free, community-run network of ADS-B receivers whose data is open under the [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1.0/) license. Routes come from [adsbdb](https://www.adsbdb.com), a free flight route database. Where the Space Station is comes from [Where the ISS at?](https://wheretheiss.at), a free position service. None of them needs an account.

If Flights is useful to you, please support them: [sponsor adsb.lol](https://www.adsb.lol/sponsor), or [share your own ADS-B receiver](https://www.adsb.lol/docs/get-started/introduction) with its network.

The panel reads only while Flights is on screen and the panel is lit. Without a key, adsb.lol allows 500 reads a day for each home internet connection, which at one read a minute is a little over 8 hours of Flights on screen. Other devices in your home that use adsb.lol count toward the same 500. When they run out, the panel shows **Flight data paused** until adsb.lol's day starts over at midnight UTC.

A route is looked up once for the plane the page is about and kept for 3 hours.

The Space Station's position is read every 2 minutes while Flights is on screen, and every 15 seconds once it is within about 1,500 miles of your home, so a pass shows within seconds of the Station rising past 10 degrees. These reads don't count toward adsb.lol's limit.

## Faster updates

- **adsb.lol key:** a free key raises the limit to 1,000 reads a day, and the panel then reads every 30 seconds, still about 8 hours of Flights on screen a day. [Request a key](https://www.adsb.lol/request) from adsb.lol, then paste it into **adsb.lol key** on the Flights card. The device page never shows the key again once it's saved, only **Key saved**, and a [settings backup](/using/backup/) leaves it out.
- **ADS-B receiver:** a receiver on your home network (tar1090, readsb or dump1090) is read every 10 seconds with no limit. Type its address in **ADS-B receiver**, like **192.168.1.50**, and the panel reads `/tar1090/data/aircraft.json` from it. The address of its map, copied from your browser, works too when it has a page name in it, like **http://192.168.1.50/tar1090/** or **http://192.168.1.50/skyaware/**. For a map with no page name, like SkyAware on port 8080, give the whole address of its `aircraft.json`: **http://192.168.1.50:8080/data/aircraft.json**. If the receiver stops answering twice in a row, the panel reads adsb.lol until it answers again.

## Your location

Each read to adsb.lol sends your home rounded to two decimal places, about a kilometer, and the **Within** distance, or 50 miles while the panel looks farther out. A route lookup sends only the plane's callsign. A read of the Space Station's position sends nothing about you: the panel works out where to look itself. Your receiver is read on your own network, so nothing about it leaves your home.
