---
title: "Your panels in the app"
description: "Your list of panels in the Game Day app: names, order, adding one by address, fixing one that lost its Wi-Fi, and what the QR code on a panel opens."
sidebar:
  order: 4.1
---

The panel list is **App > Panels** on Android and **Settings > Panels** on iPhone, and it's what **Home** shows until you have a panel. It shows each panel's nickname, with a dot for online and **Offline** next to a panel the app can't reach.

- When the app can't reach any of your panels at once, the rows say **Reconnecting** and the app tries again every few seconds. A phone that was asleep can take a moment to find your panels on the network, even though they're fine. If none answers for three minutes, the rows say **Offline** and the list suggests turning Wi-Fi off and on, in Control Center on iPhone or Quick Settings on Android.
- The dots start fresh each time you open the app, so you never see one left over from earlier.
- A panel you give a new name in its own config stays in your list under the new name, with its nickname.

:::note[Coming in the next app update]
On iPhone, when Local Network is off for Game Day, the top of the panel list says **Local Network is off for Game Day, so this phone can't reach your panels, even by their address.**, with **Open Settings** to turn it on. The list doesn't suggest turning Wi-Fi off and on then, since that doesn't help.
:::

On Android, a panel you've saved keeps its row when it goes back into setup mode. While it still has saved Wi-Fi (after [Reset Wi-Fi](/using/buttons-and-resets/#reset-wi-fi), or when its network is down), its row and **Home** say **Can't reach its Wi-Fi. Tap to set up Wi-Fi again.** With no saved Wi-Fi (after a [factory reset](/using/buttons-and-resets/#factory-reset)), they say **This panel was reset. Tap to set it up again.** Tap either to set it up over Bluetooth. Afterwards it's the same entry in your list, with its nickname and its place. The app never lists it as a new panel and never removes it for you: to remove a panel, swipe its row to the left.

:::note[Coming in the next app update]
On iPhone, a panel you've saved keeps its row too, with its nickname and its place. After a factory reset it says **This panel was reset. Tap to set it up again.**

On iPhone and Android, a saved panel that lost its Wi-Fi says **Can't reach Wi-Fi** in red, with a **Fix** button (see [A panel that lost its Wi-Fi](#a-panel-that-lost-its-wi-fi)). On Android, one this phone never saved is listed under **Nearby** with the same line.
:::

- **Nickname**: give each panel a name like "Living room", in **Device > Name** on Android or **Settings > Device > Nickname** on iPhone. The nickname is saved on the panel, so every phone and the device page see the same name.
- **Order**: with two or more panels, put the list in your own order (**Edit** on iPhone, the handle on each row on Android). The order is kept on each phone.

On Android, setup asks for the name first, as **Where is this scoreboard?** (see [Set up your panel](/get-started/setup/)). To change it from the list, touch and hold a panel's row and tap **Rename**, or swipe the row to the right.

:::note[Coming in the next app update]
On iPhone, setup asks for the name first too. To change it from the list, touch and hold a panel's row, or swipe it to the right, and tap **Rename**.
:::

## Link scoreboards from Home

:::note[Coming in the next app update]
With two or more panels in the app, Home on iPhone and Android has a **Link scoreboards** card under the game. **Turn on** has all of them [split the live games and celebrate together](/using/team-up/), so you don't have to set each one. While it's on, the card shows the game each panel has up, and a tap on one goes to that panel. **Not now** makes it one small **Link scoreboards** row that stays on Home. It shows once your panels run firmware with Link scoreboards.
:::

## A panel that lost its Wi-Fi

:::note[Coming in the next app update]
On iPhone and Android, when the panel you're looking at loses its Wi-Fi and is close enough for Bluetooth, the Board swaps its controls for one card: **Den can't find its Wi-Fi** when its network is out of range, **Den can't join its Wi-Fi** when the network is there but won't take it, with the time it lost it and **Fix**.

**Fix** is one screen that follows what the panel is doing:

1. It connects to the panel over Bluetooth and shows a picture of the button to press: **Press the top button on your scoreboard** (the **BOOT button** on a DIY build). It moves on the moment the panel takes the press.
2. If the password stopped working, it asks for the **Password for** your network, with **Use a different network** under it. If the network isn't in range, it lists the networks the panel can see, under **Home isn't in range. Got new Wi-Fi? Pick it here.** On iPhone, if the panel hasn't worked out what's wrong yet, or can see your network again, the list says **Pick your Wi-Fi**. If the router was only off, you don't need to do anything: the panel rejoins by itself.
3. It says **Joining** the network, then **Den is back on Home** with **Done**. If the password was wrong it says **Didn't join Home** and **Check the password.**, and you can type it again. On iPhone, if the Bluetooth link drops while the panel is joining, like when you switch to another app, **Fix** looks for the panel on your Wi-Fi before it says anything went wrong.

**Fix** follows the step the panel is on, so it moves on when the panel does, and says it in the same words. A panel on older firmware opens Bluetooth setup from **Fix** instead, as before.

In the panel list, a saved panel that lost its Wi-Fi stays in its place with a red **Can't reach Wi-Fi** line and a **Fix** button. On iPhone, the strip at the top of the Board also says **Can't reach Wi-Fi. Tap to fix it.**, which opens the same **Fix**.

On iPhone and Android, when the panel gets back on its Wi-Fi by itself, like after the router comes back on, the Board says **Den is back on your Wi-Fi**. On iPhone, in the few seconds before the panel answers again, it says **Checking on Den** and **It may be back on its Wi-Fi.**

On the demo panel, the menu under its name plays each case: **Lost Wi-Fi: Router off**, **Password changed**, **New router**, **Wrong password typed** and **No press**, with buttons that stand in for the panel's top button and the router. On iPhone the cases are under **Lose the demo's Wi-Fi** in that menu, and the demo presses its own top button a few seconds after **Fix** asks. While a case plays, **Turn the demo's router back on** shows the panel coming back by itself, and on iPhone **Scan the demo's QR code** opens **Fix** the way the panel's QR code does.
:::

When the panel shows its thermometer or plug in the corner, **Home** shows the same words under the game, **Running warm** or **Power dipped**, with what to do. There's nothing to press: it goes when the panel's icon does. See [Icons in the corner](/help/panel-messages/#icons-in-the-corner).

:::note[Coming in the next app update]
On iPhone and Android, when the panel couldn't verify the server its scores, logos or forecast come from, a notice on **Home** says which, as on the device page. They still show. The same notice is in **Device > Updates**, and both also say when the panel couldn't verify the update server, so nothing was installed. **What to do** opens the steps, and the notice goes when the panel's own does. See [The device page says it couldn't verify a server](/help/troubleshooting/#the-device-page-says-it-couldnt-verify-a-server).
:::

:::note[Coming in the next app update]
On iPhone and Android, that notice also says when the panel has no time because it couldn't verify the server it would take it from. The panel needs the time before it can show scores, so until its clock is set, **Home** says **Waiting on ESPN** in place of a game.
:::

While the night schedule has the panel dimmed or dark, **Home** says so under the game, like **Night mode until 7:00 AM**, with what brings the panel back. See [Night schedule](/using/brightness-and-clock/#night-schedule).

Under **Night mode until**, **Turn on for tonight** puts the panel back at its normal brightness for the rest of the night. Turning **Panel on** back on during the night does the same. **Home** then says **Night mode off until** the next start time, like **Night mode off until 11:00 PM**, and **Back to night mode** goes back to the schedule. During a live game of yours on a dimmed night, or a race, a golf round or a bout you follow, there's no button, since the panel is already at its normal brightness. The next night the schedule runs as usual.

On Android, once the panel runs firmware where the night schedule switches **Panel on** off, a line under **Panel on** says why while the screen is off for the night, like **Screen off for the night, until 7:00 AM**. **Turn on for tonight** is there, in place of the one under **Night mode until**. A panel you turned off yourself in the night hours shows no line. The demo panel does this too.

:::note[Coming in the next app update]
On iPhone, the line under **Panel on** says why the screen is off for the night too, with **Turn on for tonight**.
:::

## If the app doesn't list your panel

Add it by address. On the panel list, tap **+** and enter the panel's name, like `gameday-2f6a70.local`, or its IP address, like `192.168.1.50`. To see both, hold the button on top of the scoreboard for about 1.5 seconds.

On Android, **Add** checks that a Game Day panel answers at the address before it saves it. The button reads **Checking...** while it does, for up to about 10 seconds. A panel that answers is added. If none does, nothing is saved, what you typed stays in the box, and the app says why.

If it says **No panel answered at that address**, nothing answered there. Compare the numbers with the ones on the panel's screen, since one wrong digit is enough. If the panel is off, or on a network this phone can't reach right now, tap **Add anyway** to save it as typed.

If it says **Something answered at that address, but it isn't a Game Day Scoreboard panel**, another device has that address, like another smart home device. Check the address on the panel's screen. If you're sure it's your panel, **Add anyway** saves it.

:::note[Coming in the next app update]
On iPhone, **Add** checks the address before it saves it too.
:::

The phone has to be on the same Wi-Fi network as the panel, or on a network your router lets reach it, like a main network reaching an [IoT network or VLAN](/using/wifi/#iot-network-iot-vlan-or-iot-subnet). A guest network can keep the two apart. More in [Troubleshooting](/help/troubleshooting/).

## The QR code on the panel

The QR code the panel shows during setup and on a Wi-Fi that wants a sign-in opens `https://app.gameday-scoreboard.com/setup`. After the top button is pressed on a panel that lost its Wi-Fi (**Got it!**), the link also names the panel, by the six characters at the end of its name, like `https://app.gameday-scoreboard.com/w2f6a70`. On an iPhone, point the Camera at it. It opens the Game Day app if you have it installed, and the setup page in your browser if you don't.

The code on **Got it!** is the exception. On a phone without the app, it opens a page for getting that panel back on Wi-Fi instead of the setup page. It has three steps: press the top button, connect your phone to the panel, and pick your Wi-Fi. The app store buttons are under the steps.

:::note[Coming in the next app update]
On iPhone, the QR code on **Got it!** opens the app on that panel and goes straight to **Fix** once your phone hears the panel over Bluetooth, even on a phone that never saved it. See [A panel that lost its Wi-Fi](#a-panel-that-lost-its-wi-fi).
:::

Once the panel is on your Wi-Fi, its QR code opens the panel's own device page instead: right after setup on the hotspot page, and whenever you hold the top button for about 1.5 seconds. Your phone has to be on the same Wi-Fi.

## Try it on my panel

The panel can play a short preview of something from the Beta Lab, then go back to what it was showing. It plays over any page for 30 seconds, looping, and a new preview replaces the one playing. Your settings don't change.

It isn't played while the panel's screen is dark (turned off, or dark for the night): the app says so instead. A preview made for the other panel size, a 64x64 panel or a 128x64 one, is turned away with a short reason too.

On Android, tap **Try it on my panel** on a Beta Lab item to send it to your panel. It shows once the panel runs firmware with previews.

:::note[Coming in the next app update]
On iPhone, **Try it on my panel** on a Beta Lab item sends it to your panel too.
:::
