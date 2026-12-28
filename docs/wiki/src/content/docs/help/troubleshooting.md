---
title: "Troubleshooting"
description: "Fixes for the common Game Day Scoreboard problems, each starting from what you see on the panel, the app or the device page."
sidebar:
  order: 2
---

Find what you're seeing, then try the fix. Each entry ends with why it happens, in case the fix doesn't take.

## It's hot, smoking or smells of burning

1. Unplug it at the wall now.
2. Leave it unplugged. Don't plug it back in to test it, and don't send us a photo of it plugged in.
3. If anything is still smoking or burning once it's unplugged, move away from it and call 911.
4. [Email support](mailto:support@gameday-scoreboard.com) with your order number, and say whether it was the power supply, the plug or the scoreboard itself.

This goes for the power supply and the plug as much as the scoreboard. A small thermometer on the screen with **Running warm** is a different thing: see [The panel shows a thermometer or a plug in the corner](#the-panel-shows-a-thermometer-or-a-plug-in-the-corner).

## The app can't find my panel

Check that your phone is on the same Wi-Fi network as the panel. If the panel is on an IoT network or IoT VLAN on purpose, see [IoT network, IoT VLAN or IoT subnet](/using/wifi/#iot-network-iot-vlan-or-iot-subnet) for what your router has to allow. Then add the panel by address: tap **+** on the app's panel list (**Settings > Panels** on iPhone, **App > Panels** on Android) and enter the panel's name, like `gameday-2f6a70.local`, or its IP address. If you don't have either, hold the button on top of the scoreboard for about 1.5 seconds and the panel shows both for 20 seconds.

The Android app checks that a panel answers at the address before saving it, and says so if none does. See [If the app doesn't list your panel](/get-started/the-app/#if-the-app-doesnt-list-your-panel).

:::note[Coming in the next app update]
The iPhone app checks the address before saving it too.
:::

:::note[Coming in the next app update]
On iPhone, if the panel list says **Local Network is off for Game Day**, tap **Open Settings** and turn on **Local Network**. Without it the app can't reach any panel on your Wi-Fi, even by its address.
:::

A panel that isn't set up yet shows **Scan to set up**. The app finds that one over Bluetooth, so keep Bluetooth on and the phone near the panel.

**Why:** the app finds a new panel over Bluetooth and a panel that's already set up over your Wi-Fi. A guest network, or a phone on mobile data, can keep the phone and the panel apart. Some phones won't open `.local` names, and the IP address works there.

## The panel won't join my Wi-Fi

- Pick the 2.4 GHz network. If your router has separate names for 2.4 GHz and 5 GHz, the panel can only use the 2.4 GHz one.
- Check the password.
- Use your main network, not a guest network.

While it joins, the panel shows **Joining** and the name of the network it was given, so a wrong pick shows up there.

If the panel can't join, it says **Can't join**, the network's name and **Check the name and password in the app** for 30 seconds, and the app asks for them again. For a network typed on the panel's hotspot page or sent over USB it says **Check the name and password**. Type them again there. A panel that has never been set up keeps a network from its hotspot page only once it has joined it, so if you unplug it before that, it starts again at **Scan to set up**.

**Why:** the panel's Wi-Fi only works on 2.4 GHz. A guest network can let the panel join but keep your phone from reaching it afterwards.

If the panel says **Wi-Fi needs sign-in, use home or a hotspot**, the network wants a sign-in on a web page, like many bar, hotel and dorm networks. The panel can't sign in to those pages. Set it up on a home network or a phone hotspot instead.

## The setup page doesn't open on the panel's hotspot

Stay on the panel's **Game Day** network, open a browser and go to `http://192.168.4.1`. See [Without the app: use the panel's hotspot](/get-started/setup/#without-the-app-use-the-panels-hotspot).

**Why:** most phones open the setup page by themselves when they join, but laptops often don't, and a VPN can stop it. The panel's hotspot is always at 192.168.4.1, and while you're on it that address opens the setup page. The panel's device page opens once the panel is on your Wi-Fi.

## The panel says Can't find or Can't join your Wi-Fi

If your router restarted or the internet dropped, wait. The panel rejoins by itself when the network comes back, says **Back on** your network and the score returns.

If you changed your router or your Wi-Fi password, press the top button once, then open the Game Day app and give the panel the new network or password, the same way as the first time. Without the app, join the panel's **Game Day** hotspot: about 20 seconds after the press the panel shows how. See [New router or Wi-Fi password](/get-started/setup/#new-router-or-wi-fi-password).

:::note[Coming in the next app update]
On iPhone and Android, the app's Home tab says the same, with **Fix**, which walks you through it. See [A panel that lost its Wi-Fi](/get-started/the-app/#a-panel-that-lost-its-wi-fi).
:::

**Why:** the panel says so when it has been off its network for more than about 10 seconds. It turns Bluetooth back on so the app can reach it, and restarts itself once, 90 seconds into the outage. Pressing the top button holds that restart off for 3 minutes, so you have time to connect, and it stays off while your phone is connected.

Right after a power cut, the panel says **Waiting for** your network and **Power cut? Routers take a few minutes to start** instead, while your router starts. Wait. The panel joins by itself once the router is back, and only says **Can't find** or **Can't join** if it still can't after 3 minutes.

## The panel says Waiting on ESPN

Wait. ESPN isn't answering, and the scores come back by themselves once it does. The panel waits a little longer after each failed try, so tap **Refresh** on the device page's Home tab to try right away.

If it lasts for hours, your Wi-Fi may be blocking ESPN. Some office, school and guest networks do, and so do some ad blockers and parental controls. Open espn.com on a phone on the same Wi-Fi. If it doesn't load there either, allow `espn.com` and `espncdn.com` in the blocker, or put the panel on another network, like a phone hotspot.

**Why:** the scores come from ESPN. After two reads from ESPN in a row fail, the panel checks whether anything else on the internet answers. The device page says **Your internet is fine** once something has.

On a very slow connection, the panel stops a read that takes too long and tries again after the usual wait for a failed try, so one slow read never runs into the next. Most reads stop after about a minute and a half. A check of many leagues, or a search for your team's next game, can take several minutes. A list of your team's coming games that was stopped is tried up to three times, with a fresh look at the score before each new try, and then again when the panel next looks up your team, every six hours.

When ESPN answers but no longer has your team's next game under the number it had, as can happen when a game is rescheduled, the panel looks up your team again right away instead of waiting and trying the same game for hours. In **Favorite teams**, during a game, it asks for the game once more first. In **Live games** it looks for another live game instead.

## The panel says Getting ready for a long time

Try another network, like your home Wi-Fi or a phone hotspot. If the panel doesn't see an iPhone's hotspot, turn on **Maximize Compatibility** in **Settings > Personal Hotspot** (iPhone 12 or newer). On an Android phone, set the hotspot to 2.4 GHz, the only band the panel sees.

**Why:** the panel needs the time before it can read any scores, and it gets the time from the internet. Some guest, office and school networks block that.

On a network that blocks time servers, the panel sets its clock from ESPN a few seconds after joining and shows today's games instead of **Getting ready**. It checks the clock against ESPN again once a day, and a few minutes after a restart, so the clock stays right for as long as the panel runs there.

**Getting ready** shows only for the first 30 seconds after the panel joins Wi-Fi. If it still has no clock by then, it says why: **Wi-Fi needs a sign-in** on a network that wants you to sign in on a web page, otherwise **Can't get online**, or **Waiting on ESPN** when the internet works. See the next section.

## The panel says Can't get online

There's no internet on your Wi-Fi. If your other devices can't get online either, restart the router. The panel keeps trying by itself and waits a little longer after each failed try. Once the internet is back, tap **Refresh scores** on the device page to try right away.

If other devices are fine, the network may be keeping the panel off the internet, with a pause, a schedule or a block in the router's app or parental controls. Allow the panel there, or try another network, like a phone hotspot.

**Why:** the panel is on your Wi-Fi, but ESPN didn't answer and neither did two addresses run by other companies, Cloudflare (1.1.1.1) and Quad9 (9.9.9.9). It says the same when names can't be looked up, which stops every device on the network. It tries those two only after reads have failed. On a firewall that lets the panel reach only certain addresses, allow one of the two on port 443, or an ESPN outage shows as **Can't get online**.

When nothing at all gets through for half an hour, as with a mesh point that lost its link to the router, the panel leaves the Wi-Fi and joins it again by itself. See [When Wi-Fi drops](/using/wifi/#when-wi-fi-drops).

On a panel that hasn't been updated in years, or on a work or school network, look at the device page too. If it says **Couldn't verify where the time comes from**, the internet may be fine. See [The device page says it couldn't verify a server](#the-device-page-says-it-couldnt-verify-a-server).

## Half the board is blank, or the picture shows twice

Open the device page, go to the Device tab and open **Panel size**. Tap the size that matches your panel:

| Your panel | Pick |
| --- | --- |
| The 128x64 panel from the Game Day Scoreboard, or two 64x64 panels side by side | **128x64** |
| A single 64x64 panel | **64x64** |
| Three 64x64 panels side by side (a 192x64 screen you built) | **192x64** |
| Two 128x64 panels side by side (a 256x64 screen you built) | **256x64** |
| Two 128x64 panels, one above the other (a 128x128 screen you built) | **128x128** |

The panel restarts with the new layout.

**Why:** the panel's **Panel size** doesn't match the panel, so it draws the board for a different size. A 128x64 panel set to **64x64**, for one, draws the picture twice side by side. See [Panel sizes](/using/panel-sizes/).

## Lines on the panel, or the wrong colors

1. Unplug the panel's power for 10 seconds and plug it back in. **Reboot** on the device page or in the app doesn't cut the power, so it won't clear this.
2. If the lines or colors come back, what to do depends on where the panel came from:

- **A Game Day Scoreboard you bought:** it's covered by the 1-year warranty. Take a photo of the screen and start a claim with the [return and warranty form](https://support.gameday-scoreboard.com/claim). Don't open the case: the warranty doesn't cover a scoreboard that's been opened.
- **A panel you built:** unplug the power and reseat the connection between the controller and the panel's input: the ribbon cable, or the controller itself where it plugs onto the panel. Push it in firmly and straight, then plug the power back in.

**Why:** this is almost always the connection between the controller and the panel, not the firmware. A HUB75 panel gets its top half and its bottom half over separate data lines. When a problem starts or stops exactly at the middle row, it follows that split. Colors tell you which line: text that should be white but shows purple is missing its green, since purple is red and blue without the green.

## The panel keeps losing Wi-Fi

Look at **Signal** under **Diagnostics** on the device page's Device tab. It's in dBm, and the closer the number is to zero, the stronger the signal. If it's weak, move the panel closer to the router, or the router closer to the panel.

**Diagnostics** counts the panel's Wi-Fi drops and shows the cause of the last one, with a graph of the signal over the last day. Below -75 dBm the page says **Weak signal**.

## I need to reset Wi-Fi

Use **Reset Wi-Fi** under **Restart or reset** on the device page's Device tab, or the top button if you can't reach the page:

1. Hold the top button. At about 1.5 seconds the panel shows its address.
2. At 5 seconds it says **Keep holding to reset Wi-Fi** and counts down.
3. At 10 seconds it says **Let go to reset Wi-Fi**. Let go now, before 20 seconds, and it says **Wi-Fi reset, Restarting**.

Keep holding past 20 seconds and letting go does a factory reset instead, so let go as soon as it says **Let go to reset Wi-Fi**.

**Why:** a Wi-Fi reset restarts the panel into setup for 15 minutes, keeping its saved networks, so you can put it on a new network from the Game Day app or its hotspot. Your team, favorites and other settings stay as they were. See [Buttons and resets](/using/buttons-and-resets/).

Nothing resets while you hold the top button. Letting go does what the screen says:

| Hold for | The panel says | Let go and |
| --- | --- | --- |
| 1.5 seconds | Its address | Nothing resets |
| 5 seconds | **Keep holding to reset Wi-Fi in** and a countdown | Nothing resets |
| 10 seconds | **Let go to reset Wi-Fi** | Wi-Fi resets |
| 20 seconds | **Let go to erase all** | Factory reset |
| 30 seconds | **Let go to cancel** | Nothing resets |

After a Wi-Fi reset the panel keeps its saved networks and stays in setup for 15 minutes. Unplug it and plug it back in, or wait out the 15 minutes, and it rejoins the Wi-Fi it already knows. Holding the top button on a panel that's switched off turns it on, so you can see the countdown.

## Start over from scratch

Use **Factory reset** under **Restart or reset** on the device page's Device tab. It erases every setting (Wi-Fi, team, favorites and the rest) and your [pictures](/using/pictures/#factory-reset-and-backups), so keep your own copies of those. The panel restarts into setup the way it came out of the box. Do this before you sell or give the panel away.

After a reset from the device page, leave the page open. Once the app puts the panel back on your Wi-Fi, the page reloads by itself, and after a factory reset setup opens on it.

A [USB install](/get-started/install-firmware/) erases everything too.

No app and no device page? Hold the top button. At 20 seconds the panel says **Let go to erase all**. Let go then for a factory reset. Changed your mind? Keep holding to 30 seconds, until it says **Let go to cancel**, and let go.

## The screen is dark

Press the top button once. A quick press turns the screen on and off, so a dark panel may only be turned off.

Still dark? Check it's on the power supply that came with it, not a phone charger or a USB port. Dark only at night? That's the night schedule: see [The panel goes dark or dim at night](#the-panel-goes-dark-or-dim-at-night). If none of that helps, see the next section.

## The panel won't start

If it stays dark or keeps restarting, check that it's on the power supply that came with it, that the plug is pushed all the way in at both ends, and that the outlet works. A lamp or a phone charger is an easy test. If that doesn't help:

- **A Game Day Scoreboard you bought:** it's covered by the 1-year warranty. Start a claim with the [return and warranty form](https://support.gameday-scoreboard.com/claim). Don't open the case: the warranty doesn't cover a scoreboard that's been opened.
- **A panel you built:** reinstall the firmware over USB from a desktop browser such as Chrome or Edge. See [Install or reinstall the firmware](/get-started/install-firmware/). That erases its settings, so set it up again afterwards.

**Why:** on a panel you built, a USB install replaces everything on the controller, so it brings back a panel that can't start the firmware it has.

## The panel goes dark or dim at night

Check **Night schedule** on the device page's Display tab. While it's on, the Home tab says **Night mode until** and the time it ends. Pick **Stay on** to turn the schedule off, change its hours, or pick **Dim** to keep the panel lit at its night brightness.

To light the panel for the rest of one night, press the top button, **Turn on for tonight** on the device page, or **ON** on the remote.

**Why:** the night schedule dims the panel, or turns its screen off, between the times you set. Before the screen goes off, the panel says **Good night** for 8 seconds, with the time it comes back on. A live game for your team or a favorite, or a race, a golf round or a bout you follow, brings a dimmed panel back to normal brightness until it ends. On **Go dark**, the panel stays dark during a game too: press the top button to turn it on for the rest of the night. See [Night schedule](/using/brightness-and-clock/#night-schedule).

## The panel shows a thermometer or a plug in the corner

A small icon pulsing slowly in the top right corner says something happened to the panel's heat or power. Every two minutes the bottom line says which, for 15 seconds. The panel stays at your brightness, and there is nothing to clear.

**A thermometer, and Running warm:** the controller's chip reads 75 C or more. Keep the panel out of direct sun and give it some air behind it. The icon goes once the chip reads under 70 C.

**A plug, and Power dipped:** the panel restarted because its power dipped. It lit up at half brightness for 3 seconds, then went to your brightness. Use the power supply that came with it, not a phone charger or a USB port. The icon goes once the panel has run 10 minutes without another dip.

**Why:** the controller's chip runs warmer than the air around the panel, so 75 C on the chip is about 50 C around the panel, from direct sun or no air behind it. A power supply too weak for the panel makes it restart as it lights up, and starting at half brightness gets it past that moment. The device page shows the same words by its picture of the panel, and **Diagnostics** has **Chip temperature** and **Power dips**, how many it has had. See [Heat and power protection](/using/brightness-and-clock/#heat-and-power-protection).

## The device page says an update didn't take

Nothing needs doing. The panel is running the version it had before, and it works as it did.

If you want to try the update again, press **Install** on the device page. A later release installs as normal.

**Why:** when a new version crashes as it starts, the panel goes back to the firmware it had. It remembers that version and doesn't install it on its own again, so it doesn't restart into the same bad update every night. See [Updates](/using/updates/).

The device page says **The update to** the new version **didn't take and the panel went back to** the version it's running, with **Install tries it again** under it.

## The device page says it couldn't verify a server

The panel carries a list of the companies that vouch for websites' certificates, and uses it to check that a server is who it says it is. The list comes with the firmware, so a panel that hasn't been updated in years can have one that's out of date. Then the device page says **Couldn't verify where the scores, logos and forecast come from**, naming only the ones it couldn't verify.

- **Scores, logos and the forecast** still show. The panel can't be sure they're real: someone on your network, or between you and the internet, could send it wrong ones. The panel sends no password or key with them. The forecast request does carry your town's place on the map, and looking up a town you type sends what you typed.
- **Updates** are never installed from a server the panel can't verify. The page says **Couldn't verify the update server, so nothing was installed.**
- **Flights and a [message list](/using/messages/)** at an `https://` address stop working when the panel can't verify the server, because they can carry a key or something private.
- **[Pirate Weather or Tomorrow.io](/using/weather/#use-pirate-weather-or-tomorrowio-with-your-own-key)** isn't read from a server the panel can't verify, because your key goes with each read. The usual sources fill in.
- **The time** is never set from a server the panel can't verify, because someone on the network could send it a false date. This only matters on a network that blocks time servers, where the panel would take the time from ESPN instead. It then has no clock, so it can't show scores, logos or the forecast. The panel says **Waiting on ESPN**, and the device page says **Couldn't verify where the time comes from**.

What to do:

1. Check the panel's network. A work, school or hotel network that inspects traffic causes the same notice. Try a phone hotspot or your home Wi-Fi. If the notice is about the time, you can also let the panel reach UDP port 123 (NTP) in your router's firewall.
2. Tap **Check for updates** on the **Device** tab. If an update is out, install it: it brings the newer list.
3. If the page says it couldn't verify the update server, the panel can't update itself. On a panel you built, [install the firmware over USB](/get-started/install-firmware/), which erases its settings. For a Game Day Scoreboard you bought, don't open the case: use **Report a problem** under **Help** on the **Device** tab, or [contact support](https://support.gameday-scoreboard.com/).

The notice about scores, logos and the forecast goes away within a day of the last time the panel couldn't verify a server. The one about the time goes away as soon as the panel's clock is set, or when the panel can't reach ESPN at all, as when your internet is out.

The one about updates stays up while the panel's own checks can't reach the update server. It goes away when one of them connects to the server, and comes back if the panel still can't verify it. Tapping **Check for updates** or switching **Follow beta** also clears it before the new check, even if that check then can't reach the server. So a missing notice doesn't mean the server is verified: look for the answer the check gives. A restart clears all three until the panel next runs into the problem.
