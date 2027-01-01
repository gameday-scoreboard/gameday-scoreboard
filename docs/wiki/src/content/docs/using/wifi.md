---
title: "Wi-Fi"
description: "The networks the panel joins, an IoT network, IoT VLAN or IoT subnet, the up to five it remembers, its setup hotspot, what it does when Wi-Fi drops, and its .local address."
sidebar:
  order: 15
---

The panel needs Wi-Fi to read scores from ESPN. Once it's on your network, it needs nothing else running.

## Use 2.4 GHz

The panel only joins 2.4 GHz networks. If your router has separate names for 2.4 GHz and 5 GHz, pick the 2.4 GHz one.

Use your main network, not a guest network. A guest network can let the panel join but keep your phone from reaching it afterwards, so the app and the device page can't find it. A network of its own for smart home devices is different, see below.

## IoT network, IoT VLAN or IoT subnet

Many people keep smart home devices on a network of their own: an IoT network, IoT VLAN or IoT subnet, often with its own Wi-Fi name like "Home-IoT". The panel works there with your phone on your main network, as long as your router lets the two reach each other:

| From | To | Allow | For |
| --- | --- | --- | --- |
| Your main network | The panel | TCP port 80 | The app, the device page and live scores in the app |
| Your main network | The panel | TCP port 6053 | [Home Assistant](/using/home-assistant/) |
| The panel | The internet | TCP port 443 (HTTPS) | Scores, weather and firmware updates |
| The panel | The internet | UDP port 123 (NTP) | The clock |
| The panel | Your router | Port 53 (DNS) | Looking up those addresses |

Your phone and Home Assistant start every connection, so the panel doesn't have to reach your main network on its own, unless you gave it an address there. Allow the panel to reach that address and port too for:

- [Game events](/using/game-events/) sent to a web address on your main network
- your own ADS-B receiver for [Flights](/using/flights/#faster-updates)
- a [message](/using/messages/) list kept on your main network

Also turn on **mDNS** between the two networks, if your router has it. Routers call it Multicast DNS, mDNS reflector, mDNS repeater or Bonjour gateway. With it on, the app lists the panel under **Found on your network**, Home Assistant discovers it, and `gameday-xxxxxx.local` works from your main network.

Without mDNS between the networks:

- Set the panel up from the Game Day app over Bluetooth.
- Give the panel a fixed IP address in your router, so that address doesn't change.
- Add it anywhere else by that IP address: **+** on the app's panel list, the device page in a browser, or the ESPHome integration in Home Assistant.

To move a panel that's already set up onto your IoT network, use [Reset Wi-Fi](/using/buttons-and-resets/#reset-wi-fi) and give it the IoT network from the app. You have 15 minutes, or up to 25 while your phone is still connected to it. After that, or if you unplug it, the panel goes back to its saved networks. If the app's try fails, it goes back once no phone has been connected for a minute. Your settings stay, and the panel keeps your main network saved too. As soon as it's on the IoT network you can forget the main one, or add another, under **Wi-Fi** on the device page's Device tab.

If the app says your phone is on a different network from the panel and the panel is on your IoT network on purpose, the router is blocking the way between them. Check the table above.

## Saved networks

The panel remembers up to five Wi-Fi networks, like your home, a phone hotspot and a friend's house. At start-up it joins whichever saved network it can see, trying the last one that worked first. Set it up on a phone hotspot for a tailgate and it still knows your home network when you get back, also when you gave it that hotspot while your own Wi-Fi was out.

**Wi-Fi** on the device page's Device tab lists the saved networks, in the order the panel tries them, with **Connected** beside the one it's on, or **Tried first** beside the top one.

### Forget a network

**Forget** takes a network off the list. If the panel is on that network, the page asks first and names the one it moves to, like "Forget Home? The panel moves to iPhone now." It joins that one within a few seconds, with no restart. With more than one other network saved, it tries that one first, and joins another if it can't see it.

- If the new network is somewhere else, like a phone hotspot, the device page loses the panel. Open it again from a phone or computer on that network.
- If none of the other saved networks is in range, the panel says **Can't find** and a network's name, and the app can give it a network over Bluetooth (see [When Wi-Fi drops](#when-wi-fi-drops)).

If you forget the only saved network, the panel stays on it, and the device page says so before you confirm. It joins that network again after a restart and puts it back on the list, and adding another network puts it back on the list too, at the top. To take the panel off it, use [Reset Wi-Fi](/using/buttons-and-resets/#reset-wi-fi).

### If you mistype a password

A typo can't lock the panel out. A network you save on the hotspot's page goes on the list only once the panel joins it, and a saved network keeps its old password until the new one works. The panel tries for up to a minute, less if the network turns the password down twice, then goes back to your saved networks. If it restarts before it joins, it tries the new one for a minute again first. If the app and the hotspot's page give it different passwords for the same network, it keeps the one it joined with.

### When the list is full

When the list is full, adding a sixth network drops the one at the bottom. The panel always keeps one network to join, so forgetting the last one doesn't take it off Wi-Fi. If the app then gives it a wrong name or password, the panel goes back to that network. [Reset Wi-Fi](/using/buttons-and-resets/#reset-wi-fi) keeps the saved networks. Only [Factory reset](/using/buttons-and-resets/#factory-reset) clears them.

## Adding a network

There are three ways to add a network:

- **Join another network on the device page**, while the panel is on Wi-Fi. Nothing gets reset. See [Add a network from the device page](#add-a-network-from-the-device-page) below.
- **The Game Day app** finds the panel over Bluetooth and hands it the network and password. While the panel joins, it shows **Joining** and the network's name. See [The Game Day app](/get-started/the-app/).
- **The panel's hotspot.** While it shows **Scan to set up**, the panel starts its own Wi-Fi network named **Game Day** and six letters and numbers, like **Game Day 2f6a70**. The screen shows the name. Join it from any phone or laptop and a setup page opens. Pick your Wi-Fi network, enter the password and save.

The hotspot has no password on a new panel, or after [Reset Wi-Fi](/using/buttons-and-resets/#reset-wi-fi) or a [Factory reset](/using/buttons-and-resets/#factory-reset), so setup needs nothing typed. On a panel that lost its Wi-Fi it asks for one: see [When Wi-Fi drops](#when-wi-fi-drops).

A network the panel joins through the app, the hotspot or a setup over USB goes to the top of the list, and the panel goes on looking for all the others too. If a setup over USB fails, over a mistyped password for example, the panel goes back to your saved networks. The six characters in the hotspot's name are the same as in the panel's address, so two panels in one house are easy to tell apart. See [Set up your panel](/get-started/setup/).

Taking the panel somewhere new? Add that network on the device page before you go, and the panel joins it when it gets there. If you didn't, it says **Can't find** and your network when it can't find any saved network, and the app can reach it over Bluetooth, as below, so you can give it the new network there. To put it into setup straight away, use [Reset Wi-Fi](/using/buttons-and-resets/#reset-wi-fi).

### Add a network from the device page

1. Open **Wi-Fi** on the device page's Device tab and tap **Join another network**.
2. Wait a few seconds while the panel looks for networks. **Networks nearby** lists the ones it can see, strongest first, with how strong each signal is. Tap one to fill in its name, exactly as the network has it, even a space at its start or end. Not in the list? Type the name in **Network name**. Spaces at the start or end of a typed name are left off.
3. Enter the password and tap **Save**. A network marked **Open** has no password, so leave it blank.

The list only shows 2.4 GHz networks, because those are the only ones the panel can join. It leaves out the network the panel is on, and marks the ones it already knows **Saved**. Tap **Look again** to scan again, for example after you turn on a phone hotspot. The panel stays on its Wi-Fi while it looks. If the page says **The panel didn't answer, so this list may be from an earlier look**, the networks below may be the ones it found before: tap **Look again** once more.

The panel saves the network second in the list, right behind the one it's on, and stays on its Wi-Fi. It joins the new network wherever it can't find one it already knows, like a phone hotspot, a cabin or a friend's house. You can add a network that isn't in range now, too, by typing its name. A network that doesn't show its name (a hidden network) never shows in the list, but works as long as the name is typed exactly.

Typing a saved network's name again replaces its password. The network the panel is on now can't be changed this way, because its password already works.

### Switch to it now

After you save, the panel checks which networks it can see. If the new one isn't in range, the page says so and the panel stays where it is: once its old network is gone, it finds the new one and joins by itself. If the new one is in range, the page asks whether to switch to it now. If you say yes:

- The panel leaves its network and shows **Joining** and the new network's name.
- If it joins, the page says the panel is on the new network.
- If it can't join within 30 seconds, the panel goes back to the network it was on and shows **Can't join** and the name for a moment. The page says so once it can reach the panel again. Check the name and password, then add it again.
- Going back, the panel tries the network it was on before any other saved network, so networks saved for other places don't hold it up. If that network has gone too, it tries all of them after 20 seconds.

If your phone isn't on the new network, the page can't reach the panel after the switch. Join your phone to that network, then open the panel's address again.

The Game Day app has **Add network** too, under **Wi-Fi networks** in **Device**.

## When Wi-Fi drops

A short drop, like a mesh system moving the panel to another access point, doesn't show. After 10 seconds without Wi-Fi the panel covers the board, so a stale score isn't left up. If the router is only gone for a few seconds, the panel rejoins a few seconds after it returns. It says **Can't find** and the network's name when the network isn't in range, or **Can't join** and **Password changed?** when the network is there and joining it fails. Each step of the fix after that has its own words, the same in the app: see [When the Wi-Fi is the problem](/help/panel-messages/#when-the-wi-fi-is-the-problem).

- After 30 seconds, the panel turns Bluetooth back on so the Game Day app can reach it. A changed router password is the common case: press the top button once, then open the app and give the panel the new password.
- The panel asks for that press so nobody nearby can move it onto their own network while your Wi-Fi is down. Its screen says **Press the top button** until you do, then **Got it! Now open the Game Day app** with a bar that shrinks. After the press, the app has 3 minutes to connect, and once it's connected there's no time limit. A short press here doesn't turn the screen off. On a DIY panel, press the board's **BOOT** button instead.
- Setting up a new panel, or one after [Reset Wi-Fi](/using/buttons-and-resets/#reset-wi-fi), needs no press.
- After 90 seconds without its network, a panel that was on it earlier restarts once, to recover. It waits if you're using it: the app is connected, a phone is on its hotspot, you pressed the top button in the last 3 minutes, or you're [keeping score](/using/keep-score/) on it, with the clock running or a change in the last 10 minutes. The score comes back after a restart.

### Without the app: use the panel's hotspot

1. Press the top button once. The press lasts 3 minutes; press again if the password leaves the screen.
2. After about 20 seconds the screen shows **No app? Scan to connect your phone** with a QR code. Scan it, and your phone joins the panel's **Game Day** hotspot. You can also join by hand: the screen takes turns showing **Wi-Fi name:** and **Password:**, eight letters and numbers like **K7MQ3XRD**. A 64x64 panel shows only the name and password. Once your phone is connected, the screen says **Phone connected**.
3. On the page that opens (if none does, go to `http://192.168.4.1` in a browser), type the password of the network the panel lost, or tap **Use a different network** to see the others in range. The page says whether the panel can't see that network or can't join it. With more than one network saved, it asks about the one that turned the panel down.
4. Tap **Save** and leave the page open until it says the panel is **Back on** your network. It asks again if it **Couldn't join**. If the page says **Look at your scoreboard**, your phone left the hotspot: the panel's screen says how it went.

The hotspot's password is new each time the panel loses its Wi-Fi or restarts. If your phone remembers the hotspot and can't join, forget that network on the phone, then join again with the password on the screen.

While you use the hotspot, the panel stops trying your saved networks by itself, so the hotspot stays put. It starts again when your phone leaves, or about three minutes after you last used the page, and never sooner than two minutes after the press. While the page says **Your router looks off**, it goes on looking for your network after those two minutes. Each message is explained in [What the panel is telling you](/help/panel-messages/#on-the-hotspot-page).

### When the network comes back


When the network comes back, the panel rejoins and the board comes back by itself.

Sometimes the panel stays joined to the Wi-Fi but nothing gets through, as when a mesh point loses its link to the router. When nothing has answered for half an hour, the panel leaves the network and joins it again, which usually clears it. It does this at most once every 4 hours, and never while it's switching networks, in setup or installing an update. If the network can't give the panel an address when it joins again, it goes on as after any drop above: **Can't find** or **Can't join**, one restart after 90 seconds, and back by itself when the network is.

When the panel starts up and can't find its Wi-Fi, as after a power cut while the router is still starting, it says **Waiting for** the network and **Power cut? Routers take a few minutes to start** for its first 3 minutes, then **Can't find** or **Can't join**. Bluetooth and the hotspot come on meanwhile. Moved house or got a new router? Press the top button during those 3 minutes: the panel stops waiting and says **Got it!**, ready for the app.

When the network comes back, or the panel joins the one you gave it, it says **Back on** and the network's name for about 5 seconds before the board.

On a bar, hotel or dorm Wi-Fi that lets the panel join but then wants you to sign in on a web page, the panel says **Wi-Fi needs sign-in, use home or a hotspot**, with the QR code for the app. The panel can't sign in to those pages, so set it up on a home network or a phone hotspot. The message goes away by itself once scores come through.

The device page's Diagnostics count every Wi-Fi drop and its cause, and draw the last day of signal. See [The device page](/using/device-page-device/#diagnostics).

## The panel's address

Every panel has a name on your network, `gameday-` and six characters, like `gameday-2f6a70`. Its device page is at that name plus `.local`, like `gameday-2f6a70.local`. Hold the top button for about 1.5 seconds and the panel shows a QR code that opens its device page, with the address beside it. It shows the address at start-up too, only with **Show how to connect when the panel starts** on, under **Name and address** on the Device tab; that's off unless you turn it on. **Name and address** shows both too, as **Original address** and **IP address**.

Some phones can't open `.local` addresses. Use the panel's IP address instead, a number like `192.168.1.50`. The panel shows it with the address when you hold the top button. Until you pick a team, the ticker says **Pick a team in the Game Day app, or hold the button for a code to scan**.

### An address of your own

You can give the panel a second address that's easier to remember, like `scoreboard.local`. On the device page's Device tab, open **Name and address**, type a name under **Your own address** and tap **Save**. Use letters, numbers and hyphens, up to 31.

The panel first checks that nothing else on your Wi-Fi uses that name, which takes a few seconds. If something does, nothing is saved, and the page suggests another. If two panels start with the same address, one of them gives it up within a minute and its page says so. The address it came with, `gameday-xxxxxx.local`, keeps working, and the Game Day app and Home Assistant keep using it.

Your address stays through restarts and firmware updates. **Remove** takes it away, and so does [Factory reset](/using/buttons-and-resets/#factory-reset). The panel checks the name again each time it starts or joins your Wi-Fi. If something else has taken it by then, the panel leaves it alone, says so on that page and tries again every few minutes.

With more than one panel, give each its own name.

### A name from your router

This is a backup for a phone or computer where no `.local` address opens. Not every router can do it.

1. In your router's list of devices, find the one named `gameday-` and six characters.
2. Rename it to one word, like `scoreboard`.
3. In a browser, open `http://scoreboard`. Type the `http://` too, or the browser may search for the word instead.

If the page says **This panel doesn't answer to that name**, the name has a dot in it, like `scoreboard.lan`. Use one word, a `.local` address of the panel's or its IP address, in the Game Day app too.

The panel treats your home network as trusted. Anyone on your Wi-Fi can open its device page and change its settings, and it isn't designed to be reached from the internet, so don't forward a port to it.
