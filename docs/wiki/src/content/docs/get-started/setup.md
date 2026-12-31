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

A panel that isn't on Wi-Fi yet then shows **Scan to set up** and a QR code. On the 128x64 panel the QR code sits on the left half and the words **Scan to / set up / or open the / Game Day app** sit beside it. On a single 64x64 panel there is no room for both, so the words and the QR code take turns: about 5 seconds of words, then 8 seconds of QR code. If you built a bigger screen, see [how setup looks on it](/diy/panels/#bigger-screens-256x64-and-128x128).

The QR code opens `https://app.gameday-scoreboard.com/setup`. On an iPhone, point the Camera at it: it opens the Game Day app if you have it, or the setup page in your browser if you don't.

## Set it up in the Game Day app

Open the [Game Day app](/get-started/the-app/). It finds the new panel over Bluetooth and lists it as a new panel nearby.

1. Tap the panel to set it up.
2. Pick your Wi-Fi network from the list. The list comes from the panel itself, strongest network first, so it shows what the panel can actually reach.
3. Enter the password.

Don't see your network? In the app the list refreshes by itself every 30 seconds, or tap the round arrow above it. Each look takes about 10 seconds, and up to about 20 right after **Reset Wi-Fi**. Networks already on the list keep their place, and the one you picked stays picked. If the list stays empty, type your network's name.

Setting it up on your phone's hotspot? The panel only sees 2.4 GHz Wi-Fi, and a hotspot you just turned on can take a minute to show.

- **iPhone**: open **Settings > Personal Hotspot** and leave that screen open while you pick from the list, since the hotspot only shows up while it's open. On an iPhone 12 or newer, also turn on **Maximize Compatibility** there.
- **Android**: the hotspot settings have a choice of band, named differently from phone to phone. Pick 2.4 GHz.

While the panel joins, it shows **Joining** and the name of the network the app sent it. If that's the wrong network, you can see it right there. Once the panel is on your Wi-Fi, the app opens it so you can add your teams. On iPhone a short walkthrough takes you through your teams, what the panel shows, the ticker and the timezone. To go through it later, open **Settings > Device > Setup** and tap **Walk through the settings again**.

On Android, setup opens over the app after a first setup, once the panel answers. It offers two ways through, the same as the device page (a panel on older firmware gets a shorter walkthrough instead):

- **Quick start**: **Where is this scoreboard?**, **Where's home?**, **What's this panel for?** and **You're all set**.
- **Make it yours**: **Where is this scoreboard?**, **What you watch**, **Where's home?**, **Brightness**, **Between games**, **Big moments** and **You're all set**.

**Where is this scoreboard?** names the panel. Tap **Living room**, **Office**, **Game room**, **Garage** or **Bar**, and that's its name right away. For another name, type it under **Or type a name** and tap **Next**. The name shows at the top of **Home** and in your panel list instead of the panel's own name with its six letters and numbers, the same on every phone and on the device page. It's the panel's **Nickname**: up to 32 characters, fewer with accents. Running setup again shows the name the panel already has, and **Skip** keeps it. **Want to make it yours?** on **You're all set** doesn't ask for the name again.

Each choice goes to the panel as you make it, and **Skip** moves on and leaves that setting as it is. While setup is open the panel shows each choice on its own screen, and moving the **Brightness** slider changes the panel while your finger moves (see [What the panel shows during setup](/get-started/setup-device-page/#what-the-panel-shows-during-setup)). **You're all set** plays the panel's **ALL SET** with your teams' logos, then your next game. It says in a sentence what the panel does now and lists your teams' next games under **Your week**.

**Where's home?** starts with **Use my location**, and **Type a city instead** under it. Android asks for your approximate location only when you tap it, and the app fills in your town from it and puts the panel's clock on your phone's timezone. Then it asks **Add all 5?** with the number of home teams it found, while the panel shows their logos; **Add all** adds them and **No thanks** leaves them out. If you say no to the location, or the phone can't tell where it is, the city box opens: type your city or town and tap **Find**. The line under the box says what the panel found, like **Found Coppell, Texas.**, or **Couldn't find** and the town when there's no such place. If the panel can't reach Open-Meteo, the weather service that looks the town up, it says **Couldn't reach Open-Meteo** instead and tries again by itself. The panel gets only the town's name, and the app doesn't keep your location after setup.

:::note[Coming in the next app update]
On Android, **What you watch** lists the leagues by sport, and each sport names its leagues that are on, or says **Off**. Tap a sport to open it, then a league to turn it on or off in **Live games**. You can go straight to a league without answering first. When **Live games** follows only some of the leagues, **You're all set** names them, like "Showing live NFL and NBA games." Past eight it says how many instead, like "Showing live games from 12 of 13 leagues."
:::

Setup doesn't come up after **Set up Wi-Fi again**. To go through it later, open the **Device** tab and tap **Run setup again**.

On Android, until a team or a mode is picked, **Home** shows **Make it yours** at the top, however the panel was set up: on its hotspot, from another phone, or with setup skipped. Tap **Start setup** to go through setup. It goes away once a team or a mode is picked, in the app, on the device page or in Home Assistant.

:::note[Coming in the next app update]
On iPhone, once the panel runs firmware with setup on its device page, the walkthrough offers the device page's two ways through, with the same screens and words:

- **Quick start**: **Where is this scoreboard?**, **Where's home?**, **What's this panel for?** and **You're all set**.
- **Make it yours**: **Where is this scoreboard?**, **What you watch**, **Where's home?**, **Brightness**, **Between games**, **Big moments** and **You're all set**.

**Where is this scoreboard?** names the panel. Tap **Living room**, **Office**, **Game room**, **Garage** or **Bar**, and that's its name right away. For another name, type it under **Or type a name** and tap **Next**. The name shows at the top of **Home** and in your panel list instead of the panel's own name with its six letters and numbers, the same on every phone and on the device page. It's the panel's **Nickname**: up to 32 characters, fewer with accents. Running setup again shows the name the panel already has, and **Skip** keeps it. **Want to make it yours?** on **You're all set** doesn't ask for the name again.

Each choice goes to the panel as you make it, and **Skip** moves on and leaves that setting as it is. Past the first screen, **Back** at the bottom goes to the screen before, and **Close setup** leaves setup, like **Skip setup**, and gives the panel its own screen back. **You're all set** plays the panel's payoff: **ALL SET** with your teams' logos, then your next game. It says in a sentence what the panel does now and lists your teams' next games under **Your week**.

**What you watch** lists the leagues by sport, and each sport names its leagues that are on, or says **Off**. Tap a sport to open it, then a league to turn it on or off in **Live games**. You can go straight to a league without answering first.

**Where's home?** starts with **Use my location**, and **Type a city instead** under it. The iPhone asks to use your location only when you tap it, and the app fills in your town from it and sets the panel's timezone. Then it asks **Add all 5?** with the number of home teams it found; **Add all** adds them and **No thanks** leaves them out. If you say no to the location, or the phone can't tell where it is, the city box opens: type your city or town and tap **Find**, or **Next**, which goes on to the next screen once it's found. If there's no such place, the app says **Couldn't find** and the town, and tapping **Next** again goes on without one. The app doesn't send your location to the panel: it gets only the town, as a ZIP code in the US, and the timezone. To go through it later, open the **Device** tab and tap **Run setup again**.
:::

:::note[Coming in the next app update]
On iPhone, until a team or a mode is picked, **Home** shows **Make it yours** at the top, however the panel was set up: on its hotspot, from another phone, or with setup skipped. Tap **Start setup** to go through setup. It goes away once a team or a mode is picked, in the app, on the device page or in Home Assistant.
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

While it shows **Scan to set up**, the panel also starts its own Wi-Fi network, named **Game Day** plus six letters and numbers, like `Game Day 2f6a70`. Once the hotspot is up, the panel takes a turn showing **Join Wi-Fi / Game Day**, those six characters and **to set up** (on a 192x64, 256x64 or 128x128 screen, the network's name over **Join its Wi-Fi to set up**), so you know which network is yours. Two panels in one house each get their own name.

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

## Teams, name and town

Setup can also ask the panel's name, your town and what shows between games. See [Set up on the device page](/get-started/setup-device-page/).

## New router or Wi-Fi password

Press the top button on the panel once, then open the Game Day app and give the panel the new network or password. Every step, and how to do it without the app: [New router or Wi-Fi password](/help/new-wifi/).
