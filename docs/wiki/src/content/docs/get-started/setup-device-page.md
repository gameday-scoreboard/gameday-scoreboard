---
title: "Set up on the device page"
description: "The questions setup asks on the panel's own page: panel size, name, teams, town and what shows between games, and what the panel shows while you answer."
sidebar:
  order: 2.5
---

The first time you open the device page of a panel nobody has set up yet, setup opens over the page by itself. That includes the page you pressed **Factory reset** on: it reloads by itself once the app has the panel back on your Wi-Fi. Its top line says what the panel shows right now, like **On your panel now: DAL 21, PHI 17, 3rd quarter**, or **No games on right now**. Then pick one of two ways through:

- **Quick start**, about 1 minute: the panel's name, where home is and what the panel is for.
- **Make it yours**, about 3 minutes: the panel's name, then a few questions about what you watch and what the panel does between games.

On a panel you built, both ways start with **Which panels does it drive?** (see [Pick the panel size](#pick-the-panel-size) below). A Game Day Scoreboard never asks: its size is set when it's made.

Each choice goes to the panel as you make it. **Skip** leaves that setting as it is and moves on, **Back** goes to the screen before, and **Skip setup** on the first screen closes it. Everything can be changed later on the page's tabs, and **Run setup again** on the Device tab opens it later. If a choice doesn't get to the panel, the page says **Device did not respond** near the bottom of the screen and most questions go back to what the panel has: tap the choice again. For a team or a playlist it can say **Couldn't read the panel's list, so nothing was saved. Try again.** instead. On **What's this panel for?** and **Between games** your choice stays marked, and **Next** sends it again. If you tapped **Next** before the panel answered, the page sends your choice again by itself once it hears the panel didn't get it.

## What the panel shows during setup

While setup is open, the panel answers each choice on its own screen, so you can see what you picked from across the room:

- At first it says **SETTING UP** (**SETUP** on a single 64x64 panel) in gold, and **Your choices show up here**.
- The name you give it under **Where is this scoreboard?** shows under **This panel is** (**This is** on 64x64) in the biggest letters that fit, like **Living room**: as soon as you tap one, or when you tap **Next** after typing one. A long name takes two lines. On a 64x64 panel, a name too long for two lines of big letters takes up to four lines of smaller ones, without **This is**. It stays until your next choice.
- **Where's home?** shows your town in big letters as you typed it, like **Coppell, TX**, its weather now in blue, like **54° Cloudy**, and how many home teams **Add all** offers in green, like **5 home teams nearby**: the same number as the button, so the panel and the page agree. A town with no home teams near it says **No home teams nearby** in gray. On a 64x64 panel the town drops its state (**Coppell**), a long one takes two lines, and the count takes two lines (**5 home teams**, then **nearby**) when there's room. The weather comes in a few seconds after the town is found, even while a game is live, whether the Weather card is on or not. Until the town and its weather come in, the weather line says **Looking it up**; a town the panel can't find says **Town not found** (**Not found** on 64x64), and the page says **Couldn't find** and the town. It stays until your next choice; adding the teams shows them in the row of logos.
- With **Use my location** in the app, **Where's home?** shows your home teams' logos too, dim, under the town: they're offered, not added yet, and the last line says **Add all 5 on your phone** (**Add all 5?** on 64x64). Tap **Add all** and they slide into the row under **YOUR TEAMS**, lighting up as they go. **No thanks** takes them off the screen, and so does going on to another step without adding them: if you come back to **Where's home?**, it shows your town and the count without the dim logos.
- Each team you add, one at a time or with **Add all**, joins a row of logos under **YOUR TEAMS** (**TEAMS** on 64x64). The newest has a gold line under it and its name in green below, like **FC Dallas added** (**+FC Dallas** on 64x64); several added at once say how many, like **5 teams added** (**+5 teams**). A team you take off leaves the row and says so in gray, like **FC Dallas taken off** (**-FC Dallas** on 64x64), and with every team taken off the panel says **No teams yet**. The logos get smaller as the row grows; on a 64x64 panel with a long list, the oldest teams drop off the screen to make room.
- Moving the **Brightness** slider shows **BRIGHTNESS** (**BRIGHT** on 64x64), the level as a number like **40%**, a white bar that follows your finger and **slide on your phone** (**slide** on 64x64). 3 seconds after you stop, the panel goes back to what it showed before.
- **What's this panel for?** and **Between games** step the setup screen aside, so the panel shows what it will really look like.
- **Nothing, dark until a game** (or **Game days only**) is the one that doesn't: the panel says **BETWEEN GAMES** (**BETWEEN** on 64x64), **Dark until your next game** (**Dark until next game** on 64x64), with your next game's logo and start, like **Sun 3:25 PM**. It stays lit until **You're all set**.
- Each tap under **Celebrations** on **Big moments** plays a sample on the panel, for up to 4 seconds: exactly what a score of your first team plays, in its colors, like **TOUCHDOWN!** with fireworks for a football team or the quick flash. With no team picked yet, it's the panel's own **GAME DAY!**. **Nothing** shows **No celebrations** for 2 seconds.

The Game Day app shows your home teams' logos and their count on the panel too.

**You're all set** is the payoff: the panel shows **ALL SET** with every team's logo, with confetti when **Celebrations** is **Fireworks and confetti**, then your next game, like **YOU'RE ALL SET** and **Next: vs PHI, Sun 3:25 PM** (**vs** at home and at a neutral site like a bowl game, **at** on the road), then its own screen, about 7 seconds in all. With **Nothing, dark until a game** and no game coming up soon, it says **Dark until your next game** once more and fades out; it comes back on before your next game.

**You're all set**, **Done**, **Skip setup** or closing setup gives the panel back. If the page is closed some other way, like a phone going to sleep, the panel goes back on its own 2 minutes after the last choice. With setup closed, brightness or teams changed anywhere else, on the page's tabs, in the app or in Home Assistant, never bring up the setup screen.

## Pick the panel size

On a panel you built, setup's first screen asks **Which panels does it drive?** and shows five pictures: **128x64**, **64x64**, **192x64**, **256x64** and **128x128**. Pick the one that matches the panels on your board. Go by the total size: it doesn't matter how many panels make it, so two 64x64 panels side by side are **128x64**, three are **192x64**, and two 128x64 panels side by side are **256x64**.

Nothing is picked when the screen opens, so **Next** waits until you tap a picture. Then **Next** restarts the panel at that size, which takes about 10 seconds, and setup goes on at **Where is this scoreboard?** once the page is back. If you pick the size the panel already runs at, **Next** just goes on. **Skip** keeps the size it started at. If the panel couldn't save the size, the page says so within a few seconds and the screen stays open, so you can tap **Next** again or **Skip**.

The panel's own screen stays laid out for the size it started at until the restart. A [factory reset](/using/buttons-and-resets/#factory-reset) erases the size along with everything else, so setup asks it again. The bigger sizes and how to wire them are on [Panels](/diy/panels/#bigger-screens-256x64-and-128x128).

The Game Day app asks the same question, with the same pictures and words, at the start of setup on a panel you built.

## Name the panel

Both ways start with **Where is this scoreboard?** Tap **Living room**, **Office**, **Game room**, **Garage** or **Bar**, and that's the panel's name right away. For another name, type it under **Or type a name** and tap **Next**. The name shows at the top of the device page and in the Game Day app, the same on every phone, instead of the panel's own name with its six letters and numbers. It's the panel's **Nickname**, which you can change later on the Device tab.

A name can be up to 32 characters, fewer with accents, and the box stops there. Emoji are left out, and **Next** asks for words if you type only emoji. Running setup again shows the name the panel already has, and **Skip** keeps it.

## Quick start

1. **Where is this scoreboard?**, as above.
2. **Where's home?** Type your city or town and tap **Find**. The page says the place the panel found, like **Found Coppell, Texas.**, and it becomes the Weather card's town. If the panel can't find it, the page says **Couldn't find** the town and asks for the city and state, or a ZIP code; tap **Find** again and the panel looks once more. **Find** with nothing typed puts the cursor in the box and says what to type, and **Next** with nothing typed goes on and leaves the panel's town as it was. If the weather service isn't answering, it says **Waiting on the forecast** and when it tries again. The card itself stays as it was (off on a new panel). The page has no **Use my location** button: browsers share your location only with secure (https) pages, and the panel's page is plain http on your home network.

   Under it, the teams near you:
   - **Home teams** shows the pro teams of the nearest metro area, like **Home teams, Dallas-Fort Worth**, all ticked. Tap a logo to untick it, then **Add all** adds the ticked ones to your teams, leagues in season first, since your teams' order is the order they take the panel. Around Hartford, New Haven, Springfield, MA and Albany, NY it lists the Connecticut Sun first, then the New York and Boston teams. That's more than the 16 teams a panel holds, so untick the ones you don't follow: **Add all** stops at 16 and says **That's the most favorites the panel holds**.
   - **College teams in** your state shows its schools, football schools first and the rest under **More**, none ticked. Tap a logo to add that school.
   - A town with no metro area or state the table knows says **No home teams near** it.
   - **Start a playlist** offers one chip per league among your teams, like **NFL**: a playlist of every live game in that league, your teams in it taking over. Making it doesn't start it; play it from **Playing** on the Home tab.

   **Search for another team** opens the team chooser, where you find a team by name or by its sport and league, and the teams you pick show under **Your teams**. Close it with its close button or **Escape** to go back to setup.
3. **What's this panel for?** Tap one of four:
   - **My teams**: your teams' games, and their next game in between. This is **Favorite teams** with **Turn on for the game** off and **After the final** on **Stay on the scoreboard**.
   - **Every game**: every live game in your sports, all day. Your teams take over when they play. This is **Live games** with **Favorites take over** on; the leagues stay as they were.
   - **Game days only**: dark until one of your teams plays, or a driver, golfer or fighter you follow does. On before kickoff, off after the final, or after a race, a golf round or a bout you follow that is still on then. This is **Favorite teams** with **Turn on for the game** on and **After the final** on **Turn off**.
   - **Clock and scores**: a clock most of the time. Your teams' games take the panel while they're on. This is **Favorite teams** with the **Clock** card on and **Next game** off, under **What takes turns**.

   With a team picked, **My teams** is marked; with none, **Every game** is, and the other three say **Pick a team first** and take you back to Where's home. Tapping a second setup puts back what the first one changed and the second doesn't. If you run setup again and pick a different one, what **Game days only** or **Clock and scores** set before is undone: **Turn on for the game** goes off, **After the final** goes back to **Stay on the scoreboard**, and **Next game** comes back on. **Next** keeps the one marked. The **Brightness** slider under them moves the panel as you drag it. None of the four touches the night schedule.
4. **You're all set** plays the panel's payoff: **ALL SET** with your teams' logos, then your next game (see [What the panel shows during setup](#what-the-panel-shows-during-setup)). It says in a sentence what the panel does now, like **The Dallas Cowboys' games, and their next game in between.**, and lists your teams' next games under **Your week**, up to five, with the day and time. **Want to make it yours?** asks the rest of the Make it yours questions. **Done** closes setup.

## Make it yours

1. **Where is this scoreboard?**, as above.
2. **What you watch**: **Pro**, **College** or **Both** turns on every league of that kind. Under them is the same list of sports as in the team chooser, and each sport names its leagues that are on. **Live games** shows those; tap a sport to turn one of its leagues on or off.
3. **Where's home?**, as above, following What you watch: **Pro** shows no college row, **College** shows it first, and a home team in a league you left out starts unticked.
4. **Brightness**: the same slider, and **Dim the panel overnight?**, **No** on a new panel. **Yes** shows the night schedule: **Starts at** (11 PM on a new panel), **Ends at** (7 AM), **Overnight, the panel should** (**Dim** or **Go dark**) and, for Dim, **Night brightness**. On **Dim**, a game of yours that runs late, or a race, a golf round or a bout you follow, stays at full brightness until it ends. On **Go dark**, the panel is dark for those hours, during a game too. These are the same settings as **Night schedule** on the Display tab.
5. **Between games**: what the panel shows when your teams aren't playing. Tick one, or tick several and the panel takes turns: **Other live games**, **A countdown to the next game**, **A clock**, **The weather**, **Planes overhead** and **A light show**. What the panel does now is ticked. With two or more ticked, **Each one stays up for** sets the time for all of them, a minute to start, and a game of your teams still takes the panel while **Games take over** is on. **Other live games** and the countdown are both the Scoreboard, so ticking one unticks the other, and one always stays ticked. **The weather** and **Planes overhead** need your town and the countdown needs a team: a card that can't be ticked yet says which, and a tap on it opens **Where's home?**. Under **Or**, **Nothing, dark until a game** clears the ticks and keeps the panel dark until one of your teams plays. Several ticked are the panel's own [list](/using/rotation/): while one is playing, its order, its pictures and its Smart board stay, the line under the cards counts them, and a list that is full says so. A list you stopped is replaced by what you tick. A tick also undoes an **After the final** setting that would get in its way: **Turn off**, or another page when only the Scoreboard is left. **Choose what to show** on the Home tab changes it later. On firmware from before the list, this screen has four choices and takes one.
6. **Big moments**: **Celebrations**, as **Fireworks and confetti**, **A quick flash** or **Nothing**, and **When two of your teams play at once**, **My first team** or **Take turns**.
7. **You're all set**, as above.
