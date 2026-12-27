---
title: "Set up your panel"
description: "Plug in the panel, put it on your Wi-Fi with the Game Day app or its own hotspot, and find its device page."
sidebar:
  order: 2
---

You need a phone and your Wi-Fi password. It takes a few minutes.

Want the steps on paper? [Download the setup guide (PDF)](/setup-guide.pdf). It's two Letter pages: the setup steps, and a wall template the true size of the scoreboard. Print it at **Actual size** or **100%**, so the pin marks come out the right distance apart.

## Plug it in

Connect the power supply that came with the panel. The panel lights up with **GAME DAY** across the top and **Starting up** under it.

A panel that isn't on Wi-Fi yet then shows **Scan to set up** and a QR code. On the 128x64 panel the QR code sits on the left half and the words **Scan to / set up / or open the / Game Day app** sit beside it. On a single 64x64 panel there is no room for both, so the words and the QR code take turns: about 5 seconds of words, then 8 seconds of QR code.

The QR code opens `https://app.gameday-scoreboard.com/setup`. On an iPhone, point the Camera at it: it opens the Game Day app if you have it, or the setup page in your browser if you don't.

## Set it up in the Game Day app

Open the [Game Day app](/get-started/the-app/). It finds the new panel over Bluetooth and lists it as a new panel nearby.

1. Tap the panel to set it up.
2. Pick your Wi-Fi network from the list. The list comes from the panel itself, strongest network first, so it shows what the panel can actually reach.
3. Enter the password.

Setting it up on your phone's hotspot? An iPhone's Personal Hotspot only shows up while its settings screen is open, so open **Settings > Personal Hotspot** on that iPhone and leave it open while you pick from the list. On an iPhone 12 or newer, also turn on **Maximize Compatibility** on that screen: the panel only sees 2.4 GHz Wi-Fi, and the hotspot can be on 5 GHz without it. An Android phone's hotspot settings have a choice of band, named differently from phone to phone: pick 2.4 GHz. If it's still missing, tap the round arrow above the list. The panel looks again, which takes about 10 seconds. A hotspot you just turned on can take a minute to show, so tap it again if you need to.

In the app the list refreshes by itself. While it's on screen the app asks the panel to look again every 30 seconds, so a hotspot you just turned on shows up within about a minute with no tap. Networks already on the list keep their place, new ones are added under them, and the network you picked stays picked. The round arrow still looks again right away.

Right after **Reset Wi-Fi** the panel can take a few seconds to see any networks. The app keeps asking until the list comes in, which takes up to about 20 seconds. If the panel still sees none, the app says so: tap the round arrow to look again, or type your network's name.

While the panel joins, it shows **Joining** and the name of the network the app sent it. If that's the wrong network, you can see it right there. Once the panel is on your Wi-Fi, the app opens it so you can add your teams. On iPhone a short walkthrough takes you through your teams, what the panel shows, the ticker and the timezone.

On Android, setup opens over the app after a first setup, once the panel answers. Once the panel runs firmware with setup on its device page, it offers the same two ways through, with the same screens and words:

- **Quick start**: **Where is this scoreboard?**, **Where's home?**, **What's this panel for?** and **You're all set**.
- **Make it yours**: **Where is this scoreboard?**, **What you watch**, **Where's home?**, **Brightness**, **Between games**, **Big moments** and **You're all set**.

**Where is this scoreboard?** names the panel. Tap **Living room**, **Office**, **Game room**, **Garage** or **Bar**, and that's its name right away. For another name, type it under **Or type a name** and tap **Next**. The name shows at the top of **Home** and in your panel list instead of the panel's own name with its six letters and numbers, the same on every phone and on the device page. It's the panel's **Nickname**: up to 32 characters, fewer with accents. Running setup again shows the name the panel already has, and **Skip** keeps it. **Want to make it yours?** on **You're all set** doesn't ask for the name again.

Each choice goes to the panel as you make it, and **Skip** moves on and leaves that setting as it is. While setup is open the panel shows each choice on its own screen, and moving the **Brightness** slider changes the panel while your finger moves (see [What the panel shows during setup](#what-the-panel-shows-during-setup)). **You're all set** plays the panel's **ALL SET** with your teams' logos, then your next game. On firmware from before the panel's setup screen it plays a score celebration instead (none when **Celebrations** is off or a game is on the panel). It says in a sentence what the panel does now and lists your teams' next games under **Your week**.

**Where's home?** starts with **Use my location**, and **Type a city instead** under it. Android asks for your approximate location only when you tap it, and the app fills in your town from it and puts the panel's clock on your phone's timezone. Then it asks **Add all 5?** with the number of home teams it found, while the panel shows their logos; **Add all** adds them and **No thanks** leaves them out. If you say no to the location, or the phone can't tell where it is, the city box opens: type your city or town and tap **Find**. The line under the box says what the panel found, like **Found Coppell, Texas.**, or **Couldn't find** and the town when there's no such place. If the panel can't reach Open-Meteo, the weather service that looks the town up, it says **Couldn't reach Open-Meteo** instead and tries again by itself. The panel gets only the town's name, and the app doesn't keep your location after setup.

On older firmware the app takes you through your teams, what the panel shows, the ticker and switching, and the timezone, one page each. Setup doesn't come up after **Set up Wi-Fi again**. To go through it later, open the **Device** tab and tap **Run setup again**.

On Android, until a team or a mode is picked, **Home** shows **Make it yours** at the top, however the panel was set up: on its hotspot, from another phone, or with setup skipped. Tap **Start setup** to go through setup. It goes away once a team or a mode is picked, in the app, on the device page or in Home Assistant.

:::note[Coming in the next app update]
On iPhone, once the panel runs firmware with setup on its device page, the walkthrough offers the device page's two ways through, with the same screens and words:

- **Quick start**: **Where is this scoreboard?**, **Where's home?**, **What's this panel for?** and **You're all set**.
- **Make it yours**: **Where is this scoreboard?**, **What you watch**, **Where's home?**, **Brightness**, **Between games**, **Big moments** and **You're all set**.

**Where is this scoreboard?** names the panel. Tap **Living room**, **Office**, **Game room**, **Garage** or **Bar**, and that's its name right away. For another name, type it under **Or type a name** and tap **Next**. The name shows at the top of the Board and in your panel list instead of the panel's own name with its six letters and numbers, the same on every phone and on the device page. It's the panel's **Nickname**: up to 32 characters, fewer with accents. Running setup again shows the name the panel already has, and **Skip** keeps it. **Want to make it yours?** on **You're all set** doesn't ask for the name again.

Each choice goes to the panel as you make it, and **Skip** moves on and leaves that setting as it is. Past the first screen, **Back** at the bottom goes to the screen before, and **Close setup** leaves setup, like **Skip setup**, and gives the panel its own screen back. **You're all set** plays the panel's payoff: **ALL SET** with your teams' logos, then your next game. It says in a sentence what the panel does now and lists your teams' next games under **Your week**.

**Where's home?** starts with **Use my location**, and **Type a city instead** under it. The iPhone asks to use your location only when you tap it, and the app fills in your town from it and sets the panel's timezone. Then it asks **Add all 5?** with the number of home teams it found; **Add all** adds them and **No thanks** leaves them out. If you say no to the location, or the phone can't tell where it is, the city box opens: type your city or town and tap **Find**, or **Next**, which goes on to the next screen once it's found. If there's no such place, the app says **Couldn't find** and the town, and tapping **Next** again goes on without one. The app doesn't send your location to the panel: it gets only the town, as a ZIP code in the US, and the timezone. On older firmware the walkthrough stays as it is. To go through it later, open **Settings > Device > Setup** and tap **Walk through the settings again**.
:::

:::note[Coming in the next app update]
On iPhone, until a team or a mode is picked, the panel's Board shows **Make it yours** at the top, however the panel was set up: on its hotspot, from another phone, or with setup skipped. Tap **Start setup** to go through setup. It goes away once a team or a mode is picked, in the app, on the device page or in Home Assistant.
:::

If the panel can't join, it says **Can't join**, the network's name and **Check the name and password in the app** for 30 seconds, and the app asks for them again.

On slow Wi-Fi, even a brand new panel can still finish joining a few seconds after it says **Can't join**. It keeps that network and its password, and tries it first after a drop or a restart, like any network it joins.

When that happens, the Android app sees the panel join and moves on to it by itself, so you don't type the password again.

:::note[Coming in the next app update]
The iPhone app does the same.
:::

On iPhone the app also says which problem it most likely is: **Check the password** when the panel can see the network (passwords are case sensitive), or **The panel can't see** it when it isn't in the panel's list, which usually means a 5 GHz network. A network that isn't in the list, like a hidden one, goes in with **Type a network name** at the bottom of the list (**Other network...** on Android).

On Android, after the panel can't join, the round arrow above the list looks again, and the list keeps refreshing by itself, so a network you just switched on, like your router's 2.4 GHz band, shows up there.

On Android, **Join** waits for a password the panel can use: 8 to 63 characters (or a 64-character hex key), or none for an open network. A shorter or longer one gets **A Wi-Fi password is 8 to 63 characters.** under the box, and a typed network name longer than 32 characters gets **A network name is 1 to 32 characters.**

:::note[Coming in the next app update]
On iPhone, the list keeps refreshing after the panel can't join, and **Join** waits for a password and a name the panel can use, as on Android.
:::

After those 30 seconds a new panel goes back to **Scan to set up**.

About a second after the panel joins your Wi-Fi, it ends the Bluetooth connection with the app and turns Bluetooth off, and the app carries on over Wi-Fi.

On Android, if the Bluetooth connection drops while the panel is joining, before it says it got on, the app looks for the panel on your Wi-Fi for about 10 seconds. When it answers, setup carries on as usual. When it doesn't, the app says it lost the Bluetooth link and asks you to look at the panel. If it's still asking to be set up, tap **Try again**. If it shows scores, it joined, and the app finds it once your phone is on the same network.

If Bluetooth gets turned off on an Android phone during setup, the app says so right away. Turn it back on and tap **Try again**.

:::note[Coming in the next app update]
The iPhone app looks for the panel on your Wi-Fi when the Bluetooth connection drops too.
:::

## Without the app: use the panel's hotspot

While it shows **Scan to set up**, the panel also starts its own Wi-Fi network, named **Game Day** plus six letters and numbers, like `Game Day 2f6a70`. Once the hotspot is up, the panel takes a turn showing **Join Wi-Fi / Game Day**, those six characters and **to set up**, so you know which network is yours. Two panels in one house each get their own name.

1. On any phone or laptop, join that network. A setup page opens.
2. Pick your Wi-Fi network and enter the password.
3. Save.

If the setup page doesn't open by itself, which is common on laptops and on phones with a VPN on, stay on the **Game Day** network, open a browser and go to `http://192.168.4.1`. It's the same page: the networks the panel can see, then **SSID** and **Password** boxes and **Save**.

The page says **Joining**, names the network, and ends with a big **Open my scoreboard** button. Keep the panel plugged in until it shows **Connected**: a new panel keeps the network only once it has joined it. As the panel joins your Wi-Fi it turns its hotspot off, and your phone goes back to your own Wi-Fi. Once the panel shows **Connected**, tap **Open my scoreboard**: it opens the panel's device page, where you [pick your team](/get-started/pick-your-team/). Nothing to type.

While it joins, the panel shows **Joining** and the network's name. If it can't join within 30 seconds, it says **Can't join**, the name and **Check the name and password** for another 30 seconds. Join the panel's **Game Day** network again and type them again.

If the button doesn't open the page, your phone isn't back on your Wi-Fi yet. Wait a few seconds and tap it again. Or scan the QR code the panel shows next (below) with your phone's camera.

If the page says **Not saved**, no network was picked, or the name or password was too long. Tap **Back to the list**, pick your network and save again. Nothing on the panel changed.

## Use 2.4 GHz Wi-Fi

The panel only joins 2.4 GHz networks. If your router has separate names for 2.4 GHz and 5 GHz, pick the 2.4 GHz one.

Use your main network, not a guest network. A guest network can let the panel join but keep your phone from reaching it afterwards.

Some bar, hotel and dorm Wi-Fi lets the panel join and then wants a sign-in on a web page before anything else gets through. The panel can't sign in to those pages. On a network like that it says **Wi-Fi needs sign-in, use home or a hotspot** with the QR code for the app. Set it up on a home network or a phone hotspot instead. The message goes away by itself once scores come through.

## What the panel shows once it's online

The moment the panel joins the Wi-Fi you just gave it, it says so: **Connected** in big letters over your network's name, with gold confetti, for about 4 seconds. That's your sign that setup worked.

If you set the panel up from the app and it has no team yet, it then says **Next: Pick a team in the Game Day app**. The app is already open on your phone, so there's no QR code and no address. A panel that already has a team goes straight to the board.

If you set it up on the hotspot page, it shows a QR code with **Scan to pick a team**, with or without a team: beside the words on the 128x64 panel, taking turns with them on a single 64x64 panel. Point your phone's camera at it to open the panel's device page, where you pick your team and change settings. See [The device page](/using/device-page/).

The panel shows this for 45 seconds, or until you pick a team. You don't have to pick a team: a panel with none shows live games from every league. A panel with no team asks once and never brings setup back over the board, even after a restart. Pick a team any time later in the app or on the device page.

When the panel starts after that, it goes straight to the board. It says **Loading scores** and your team, or the live games it follows, while the first scoreboard loads, for up to 10 seconds.

Until you pick a team or a mode, the ticker along the bottom says **Pick a team in the Game Day app, or hold the button for a code to scan**.

To get back to the device page any time, hold the button on top of the scoreboard for about 1.5 seconds and let go. For 20 seconds the panel shows the QR code for its device page, **Scan to open settings or type the address**, and its address and IP address. More on the button in [Buttons and resets](/using/buttons-and-resets/).

:::tip
To see the address for a few seconds every time the panel starts, turn on **Show how to connect when the panel starts** under **Name and address** on the device page's Device tab. It's off unless you turn it on. Holding the panel's button shows the address whether it's on or off, with a code to scan.
:::

## Set up on the device page

The first time you open the device page of a panel nobody has set up yet, setup opens over the page by itself. That includes the page you pressed **Factory reset** on: it reloads by itself once the app has the panel back on your Wi-Fi. Its top line says what the panel shows right now, like **On your panel now: DAL 21, PHI 17, 3rd quarter**, or **No games on right now**. Then pick one of two ways through:

- **Quick start**, about 1 minute: the panel's name, where home is and what the panel is for.
- **Make it yours**, about 3 minutes: the panel's name, then a few questions about what you watch and what the panel does between games.

On a panel you built, both ways start with **Which panels does it drive?** (see [Pick the panel size](#pick-the-panel-size) below). A Game Day Scoreboard never asks: its size is set when it's made.

Each choice goes to the panel as you make it. **Skip** leaves that setting as it is and moves on, **Back** goes to the screen before, and **Skip setup** on the first screen closes it. Everything can be changed later on the page's tabs, and **Run setup again** on the Device tab opens it later. If a choice doesn't get to the panel, the page says **Device did not respond** near the bottom of the screen and most questions go back to what the panel has: tap the choice again. For a team or a playlist it can say **Couldn't read the panel's list, so nothing was saved. Try again.** instead. On **What's this panel for?** and **Between games** your choice stays marked, and **Next** sends it again. If you tapped **Next** before the panel answered, the page sends your choice again by itself once it hears the panel didn't get it.

### What the panel shows during setup

While setup is open, the panel answers each choice on its own screen, so you can see what you picked from across the room:

- At first it says **SETTING UP** (**SETUP** on a single 64x64 panel) in gold, and **Your choices show up here**.
- The name you give it under **Where is this scoreboard?** shows under **This panel is** (**This is** on 64x64) in the biggest letters that fit, like **Living room**: as soon as you tap one, or when you tap **Next** after typing one. A long name takes two lines. On a 64x64 panel, a name too long for two lines of big letters takes up to four lines of smaller ones, without **This is**. It stays until your next choice.
- **Where's home?** shows your town in big letters as you typed it, like **Coppell, TX**, its weather now in blue, like **54° Cloudy**, and how many home teams **Add all** offers in green, like **5 home teams nearby**: the same number as the button, so the panel and the page agree. A town with no home teams near it says **No home teams nearby** in grey. On a 64x64 panel the town drops its state (**Coppell**), a long one takes two lines, and the count takes two lines (**5 home teams**, then **nearby**) when there's room. The weather comes in a few seconds after the town is found, even while a game is live, whether the Weather card is on or not. Until the town and its weather come in, the weather line says **Looking it up**; a town the panel can't find says **Town not found** (**Not found** on 64x64), and the page says **Couldn't find** and the town. It stays until your next choice; adding the teams shows them in the row of logos.
- With **Use my location** in the app, **Where's home?** shows your home teams' logos too, dim, under the town: they're offered, not added yet, and the last line says **Add all 5 on your phone** (**Add all 5?** on 64x64). Tap **Add all** and they slide into the row under **YOUR TEAMS**, lighting up as they go. **No thanks** takes them off the screen, and so does going on to another step without adding them: if you come back to **Where's home?**, it shows your town and the count without the dim logos.
- Each team you add, one at a time or with **Add all**, joins a row of logos under **YOUR TEAMS** (**TEAMS** on 64x64). The newest has a gold line under it and its name in green below, like **FC Dallas added** (**+FC Dallas** on 64x64); several added at once say how many, like **5 teams added** (**+5 teams**). A team you take off leaves the row and says so in grey, like **FC Dallas taken off** (**-FC Dallas** on 64x64), and with every team taken off the panel says **No teams yet**. The logos get smaller as the row grows; on a 64x64 panel with a long list, the oldest teams drop off the screen to make room.
- Moving the **Brightness** slider shows **BRIGHTNESS** (**BRIGHT** on 64x64), the level as a number like **40%**, a white bar that follows your finger and **slide on your phone** (**slide** on 64x64). 3 seconds after you stop, the panel goes back to what it showed before.
- **What's this panel for?** and **Between games** step the setup screen aside, so the panel shows what it will really look like.
- **Nothing, dark until a game** (or **Game days only**) is the one that doesn't: the panel says **BETWEEN GAMES** (**BETWEEN** on 64x64), **Dark until your next game** (**Dark until next game** on 64x64), with your next game's logo and start, like **Sun 3:25 PM**. It stays lit until **You're all set**.
- Each tap under **Celebrations** on **Big moments** plays a sample on the panel, for up to 4 seconds: exactly what a score of your first team plays, in its colors, like **TOUCHDOWN!** with fireworks for a football team or the quick flash. With no team picked yet, it's the panel's own **GAME DAY!**. **Nothing** shows **No celebrations** for 2 seconds.

The Android app shows your home teams' logos and their count on the panel too.

:::note[Coming in the next app update]
The iPhone app shows them too. Until then, the panel shows your town and its weather.
:::

**You're all set** is the payoff: the panel shows **ALL SET** with every team's logo, with confetti when **Celebrations** is **Fireworks and confetti**, then your next game, like **YOU'RE ALL SET** and **Next: vs PHI, Sun 3:25 PM** (**vs** at home and at a neutral site like a bowl game, **at** on the road), then its own screen, about 7 seconds in all. With **Nothing, dark until a game** and no game coming up soon, it says **Dark until your next game** once more and fades out; it comes back on before your next game.

**You're all set**, **Done**, **Skip setup** or closing setup gives the panel back. If the page is closed some other way, like a phone going to sleep, the panel goes back on its own 2 minutes after the last choice. With setup closed, brightness or teams changed anywhere else, on the page's tabs, in the app or in Home Assistant, never bring up the setup screen.

### Pick the panel size

On a panel you built, setup's first screen asks **Which panels does it drive?** and shows five pictures: **128x64**, **64x64**, **192x64**, **256x64** and **128x128**. Pick the one that matches the panels on your board. Go by the total size: it doesn't matter how many panels make it, so two 64x64 panels side by side are **128x64**, three are **192x64**, and two 128x64 panels side by side are **256x64**.

Nothing is picked when the screen opens, so **Next** waits until you tap a picture. Then **Next** restarts the panel at that size, which takes about 10 seconds, and setup goes on at **Where is this scoreboard?** once the page is back. If you pick the size the panel already runs at, **Next** just goes on. **Skip** keeps the size it started at. If the panel couldn't save the size, the page says so within a few seconds and the screen stays open, so you can tap **Next** again or **Skip**.

The panel's own screen stays laid out for the size it started at until the restart. A [factory reset](/using/buttons-and-resets/#factory-reset) erases the size along with everything else, so setup asks it again. The bigger sizes and how to wire them are on [Panels](/diy/panels/#bigger-screens-256x64-and-128x128).

The Android app asks the same question, with the same pictures and words, at the start of setup on a panel you built.

:::note[Coming in the next app update]
The iPhone app asks it too.
:::

### Name the panel

Both ways start with **Where is this scoreboard?** Tap **Living room**, **Office**, **Game room**, **Garage** or **Bar**, and that's the panel's name right away. For another name, type it under **Or type a name** and tap **Next**. The name shows at the top of the device page and in the Game Day app, the same on every phone, instead of the panel's own name with its six letters and numbers. It's the panel's **Nickname**, which you can change later on the Device tab.

A name can be up to 32 characters, fewer with accents, and the box stops there. Emoji are left out, and **Next** asks for words if you type only emoji. Running setup again shows the name the panel already has, and **Skip** keeps it.

### Quick start

1. **Where is this scoreboard?**, as above.
2. **Where's home?** Type your city or town and tap **Find**. The page says the place the panel found, like **Found Coppell, Texas.**, and it becomes the Weather card's town. If the panel can't find it, the page says **Couldn't find** the town and asks for the city and state, or a ZIP code. If the weather service isn't answering, it says **Waiting on the forecast** and when it tries again. The card itself stays as it was (off on a new panel). The page has no **Use my location** button: browsers share your location only with secure (https) pages, and the panel's page is plain http on your home network.

   Under it, the teams near you:
   - **Home teams** shows the pro teams of the nearest metro area, like **Home teams, Dallas-Fort Worth**, all ticked. Tap a logo to untick it, then **Add all** adds the ticked ones to your teams, leagues in season first, since your teams' order is the order they take the panel.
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

### Make it yours

1. **Where is this scoreboard?**, as above.
2. **What you watch**: **Pro**, **College** or **Both** turns on every league of that kind. Under them is the same list of sports as in the team chooser, and each sport names its leagues that are on. **Live games** shows those; tap a sport to turn one of its leagues on or off.
3. **Where's home?**, as above, following What you watch: **Pro** shows no college row, **College** shows it first, and a home team in a league you left out starts unticked.
4. **Brightness**: the same slider, and **Dim the panel overnight?**, **No** on a new panel. **Yes** shows the night schedule: **Starts at** (11 PM on a new panel), **Ends at** (7 AM), **Overnight, the panel should** (**Dim** or **Go dark**) and, for Dim, **Night brightness**. On **Dim**, a game of yours that runs late, or a race, a golf round or a bout you follow, stays at full brightness until it ends. On **Go dark**, the panel is dark for those hours, during a game too. These are the same settings as **Night schedule** on the Display tab.
5. **Between games**: when your teams aren't playing, **Other live games**, **A countdown to the next game**, **A clock** or **Nothing, dark until a game**. These are the four setups of What's this panel for under other names, and the one picked there is marked.
6. **Big moments**: **Celebrations**, as **Fireworks and confetti**, **A quick flash** or **Nothing**, and **When two of your teams play at once**, **My first team** or **Take turns**.
7. **You're all set**, as above.

## New router or Wi-Fi password

When the panel loses its Wi-Fi for more than about 10 seconds, it covers the score and says **Can't find** your network, **Still trying.** and **New Wi-Fi? Press the top button**. When it can see your network and the password no longer works, it says **Can't join** your network and **Password changed?** instead. A shorter drop, like a mesh system moving the panel to another access point, never covers the score.

1. Press the top button once. The screen says **Got it! / Now open / the Game Day / app**, with a bar for the 3 minutes the press lasts. The panel turns Bluetooth back on about 30 seconds into the outage, so if it doesn't say **Got it!**, press again a moment later.
2. Open the Game Day app. The panel says **Phone connected** and what to do on your phone: **Type the password** when the password changed, **Pick your Wi-Fi** when it can't see your network.
3. Give it the new network or password, the same way as the first time. The panel says **Joining** and your network, then **Back on** your network, and the board comes back.

The press keeps anyone nearby from moving your panel onto their own network while your Wi-Fi is down. A new panel, or one after Reset Wi-Fi, needs no press. On a DIY panel, press the board's **BOOT** button.

:::note[Coming in the next app update]
On iPhone and Android, the app's Home tab says the panel can't find or can't join its Wi-Fi, with **Fix**. **Fix** connects first, asks for the press, then asks for the new password or lists the networks the panel can see, and ends on **back on** your network. If your router was only off, there's nothing to do: the Home tab says when the panel is back on your Wi-Fi. On iPhone, pointing the Camera at the panel's QR code opens **Fix** for that panel. See [A panel that lost its Wi-Fi](/get-started/the-app/#a-panel-that-lost-its-wi-fi).
:::

Moving the panel to a new network while the old one still works, or the app can't find the panel? Hold the top button past 10 seconds and let go when the screen says **Let go to reset Wi-Fi**. The panel goes back to **Scan to set up**, and your team and settings stay. See [Reset Wi-Fi](/using/buttons-and-resets/#reset-wi-fi).

If the app hands the panel a wrong password while it's in an outage, the panel says **Didn't join** your network and **Check the password on your phone**, and goes back to the network it had. If you've put it on a network from its hotspot page by then, it stays on that one.

Without the app, press the top button, then wait about 20 seconds. The panel says **No app? / Scan to / connect / your phone** beside a QR code: scan it with your phone's camera to join the panel's own Wi-Fi, and the panel's setup page opens. The code takes turns with **Wi-Fi name:** and **Password:**, for a phone that won't scan. The hotspot comes up within a few minutes of the panel losing Wi-Fi. On a 64x64 panel there is no code to scan: join `Game Day` and the panel's six characters in your phone's Wi-Fi settings and type the password on the screen. The password is new each time the panel loses its Wi-Fi, so if your phone remembers the hotspot from last time and can't join, forget that network on the phone and join again with the password on the screen. It leaves the screen when the press's 3 minutes run out; press the top button again to see it.

The page asks for your network's password. Type it and tap **Save**, and keep the page open: it says **Back on** and your network when the panel has joined, or **Couldn't join** so you can type it again. New router with a new name? Tap **Use a different network** and pick it.

A panel that can't get back on its Wi-Fi restarts itself once, 90 seconds into the outage, and not again however long the outage lasts. It never does that while you're connected to it from the app or on its hotspot, or in the 3 minutes after you press the top button.

### If the top button doesn't work

A quick press turns the panel on or off, and a hold of about 1.5 seconds shows a QR code. If neither does anything, the button itself is broken, and no setting brings it back.

While the panel is still on your Wi-Fi, you don't need the button to change networks: use **Join another network** on the device page before the old network goes away. See [Add a network from the device page](/using/wifi/#add-a-network-from-the-device-page).

- **A Game Day Scoreboard you bought:** it's a hardware fault, covered by the 1-year warranty. Start a claim with the [return and warranty form](https://support.gameday-scoreboard.com/claim) or email [support@gameday-scoreboard.com](mailto:support@gameday-scoreboard.com). See [Returns, warranty and missing orders](/help/support/#returns-warranty-and-missing-orders).
- **A panel you built:** connect the board to a computer over USB and install the firmware again from the [installer](https://install.gameday-scoreboard.com/). When it finishes, the same window asks for your Wi-Fi, no button needed. The install erases the team and settings too, so you set those up again. See [Install the firmware](/diy/install/). If only a button you wired is dead, the board's own **BOOT** button still does everything it did.

## The panel remembers up to five networks

Every network you set up is added to a list of up to five. Set the panel up on a phone hotspot for a tailgate, and it still knows your home network when it gets back. When it starts, it joins whichever saved network it can see, trying the last one that worked first.

**Wi-Fi** on the device page's Device tab lists the saved networks. **Connected** marks the one in use, and **Tried first** marks the one it tries first. **Forget** takes a network off the list, and **Join another network** saves another one without setting the panel up again. See [Wi-Fi](/using/wifi/) for more.

**Reset Wi-Fi** keeps the saved networks. The panel restarts into setup for 15 minutes so you can give it a new network. If you unplug it and plug it back in, or the 15 minutes run out, it goes back to the networks it already knows. While it's in setup, the panel takes a turn saying **Unplug it to use saved Wi-Fi again**. **Factory reset** still erases every setting.
