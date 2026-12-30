---
title: "The top button and resets"
description: "What a press or a hold of the button on top of the scoreboard does, and what Reset Wi-Fi and Factory reset keep and clear."
sidebar:
  order: 14
---

The scoreboard has one button, on top of its case: the top button. A quick press turns the panel on or off. Holding it shows the panel's address or resets it, so you can get back in without the app or the device page.

On a panel you built, the board's boot button does the same. See [What's different from a Game Day Scoreboard](/diy/whats-different/#the-boot-button).

## Presses and holds

| Press or hold | What happens |
| --- | --- |
| Quick press | Turns the panel on or off. On a panel the [night schedule](/using/brightness-and-clock/#night-schedule) has dark, or while it says **Good night**, turns it on for the rest of the night. |
| Hold about 1.5 seconds | Shows a QR code for the panel's device page with **Scan to open settings or type the address**, then its `.local` address and IP address, for 20 seconds, then goes back to the board. Nothing is reset. |

If the panel says it can't find or join your Wi-Fi, a quick press does something else: it lets the Game Day app connect for 3 minutes, so you can give the panel the new network, and the screen stays on. See [New router or Wi-Fi password](/help/new-wifi/).

The 1.5 second hold is the quickest way to find the panel again: point your phone's camera at the QR code and the device page opens. See [Wi-Fi](/using/wifi/).

Holding longer resets the panel, but nothing resets until you let go. Hold it and watch the screen:

| Hold | The screen says | Let go then and |
| --- | --- | --- |
| About 1.5 seconds | The QR code, the address and IP | nothing is reset; they stay up for 20 seconds |
| 5 to 10 seconds | **Keep holding to reset Wi-Fi**, counting down, with a bar filling | nothing is reset |
| 10 to 20 seconds | **Let go to reset Wi-Fi**, and how long to hold to erase all | the panel resets Wi-Fi |
| 20 to 30 seconds | **Let go to erase all**, and how long to hold to cancel | the panel does a factory reset |
| Past 30 seconds | **Let go to cancel** | nothing is reset |

Holding the top button on a panel that is off turns it on, so you can see the countdown. On a panel the [night schedule](/using/brightness-and-clock/#night-schedule) has dark, the hold lights these screens, and the panel goes dark again about 20 seconds after you let go.

If a press and a hold both do nothing, the button is broken. See [If the top button doesn't work](/help/new-wifi/#if-the-top-button-doesnt-work).

## Restart the panel

To restart it and keep everything, tap **Reboot** under **Restart or reset** on the device page's Device tab, or unplug it and plug it back in.

## Reset Wi-Fi

Reset Wi-Fi is for a new router, a new Wi-Fi password, or moving the panel to another network. Start it by holding the top button past 10 seconds and letting go before 20, or with **Reset Wi-Fi** under **Restart or reset** on the device page's Device tab.

The panel restarts into setup for 15 minutes, showing **Scan to set up** and the QR code for the Game Day app, and starts its own hotspot. Give it the new network from the app or the hotspot; see [Set up your panel](/get-started/setup/).

Your teams and every other setting stay as they were, and so do the saved networks. To go back to one of those, unplug the panel and plug it back in, as the screen says (**Unplug it to use saved Wi-Fi again**), or wait: the panel goes back by itself after the 15 minutes, or a little later if you're still setting it up. During setup it joins no Wi-Fi by itself, not even an open network nearby like a neighbor's guest Wi-Fi, so the app can always find it.

On a panel the [night schedule](/using/brightness-and-clock/#night-schedule) has dark, the setup screen stays lit until the panel joins a network. A panel that **After the final** turned off comes on for setup too, and stays on until **After the final** turns it off after another final.

If the network name or password you type in the app is wrong, the panel stays in setup and the app asks for them again. If you save a network on the panel's hotspot page while the panel is still trying the one from the app, the panel goes on to join the one you saved. Close the app instead and, a minute later, the panel goes back to the networks it already knows.

## Factory reset

Factory reset erases every setting: the saved Wi-Fi networks, your team, your favorites and every setting, including a paired WiZmote and the panel size. The panel restarts into setup the way it came out of the box. A Game Day Scoreboard comes back at the size it was made as, 128x64. A panel you built comes back at the size its firmware starts on, and setup asks its size again (see [Pick the panel size](/get-started/setup-device-page/#pick-the-panel-size)). Do this before you sell or give the panel away.

It erases your pictures too, the whole [picture library](/using/pictures/#the-picture-library) included, and a settings backup doesn't carry them. Keep your own copies of any you want to add again.

Before a factory reset you mean to set up again from, save a backup: **Export settings** on the device page, then **Import settings** once the panel is back on Wi-Fi. See [Back up and restore settings](/using/backup/).

Start it from **Factory reset** under **Restart or reset** on the device page's Device tab. The page asks you to confirm first.

With no app and no device page, hold the top button until the screen says **Let go to erase all**, at 20 seconds, then let go. If you change your mind, keep holding past 30 seconds until it says **Let go to cancel**.

## What each reset keeps

| | Reset Wi-Fi | Factory reset |
| --- | --- | --- |
| Saved Wi-Fi networks | Kept (setup for 15 minutes) | Cleared |
| Team, mode and favorites | Kept | Cleared |
| Settings (ticker, brightness, timezone and the rest) | Kept | Cleared |
| WiZmote pairing | Kept | Cleared |
| Panel size | Kept | 128x64 on a Game Day Scoreboard; on a panel you built, the firmware's starting size, and setup asks again |
| Pictures in the [picture library](/using/pictures/#the-picture-library) | Kept | Cleared |
| Pictures under **Pictures** on the Display tab | Kept | Cleared |
| Firmware version | Kept | Kept |

If the panel won't start at all, a reset can't help. See [Troubleshooting](/help/troubleshooting/).
