---
title: "Back up and restore settings"
description: "Save your panel's settings to a file and load them back after a factory reset, or onto a second panel."
sidebar:
  order: 18
---

Your teams, favorites, ticker switches and the rest take a while to set up. Save them to a file once, and after a factory reset, a replacement panel or a second panel for another room, load the file and the panel picks up where it was.

## Save a backup

1. Open the [device page](/using/device-page/).
2. On the Device tab, open **Copy of your settings** and tap **Export settings**.

Your browser saves a small file named after the panel and the day, like `gameday-2f6a70-settings-2026-10-21.json`. Keep it somewhere you'll find it, like your phone's Files app or a cloud drive.

## Restore a backup

1. Open the device page of the panel you want to set up.
2. On the Device tab, open **Copy of your settings**, tap **Import settings** and pick the file.
3. The page asks before it changes anything. Tap **OK**.

The page says **Restored** when the panel has the settings. A file from another panel works the same way; the page tells you which panel it came from before you say yes.

If the backup has a different panel size (one 64x64 panel against a 128x64 one, or a 256x64 screen against a 128x128 one), the panel restarts with the new size and the page reconnects when it's back.

A backup from another panel leaves this panel's nickname, its own address and its panel size as they are, so a second panel doesn't take the first one's name and a 64x64 panel's backup doesn't turn a 128x64 panel into half a board. The page says which it kept, like **This panel kept its own nickname**, and asks first. A backup this panel saved itself, restored after a factory reset, still brings them back, and a different size still restarts it. The panel checks its own address on your Wi-Fi before it takes it back, and the page says so if something else uses it by then. If the backup was saved with no address, the panel's goes away, and the page says so if the panel couldn't remove it.

## What's in the file

- The panel's **Nickname**.
- What the panel shows: **Favorite teams** or **Live games**.
- Your favorites in their order, and what the WiZmote's buttons 1 to 4 are set to: a team, a playlist, a league's live games or a page
- **Only today's games**, **Jump to the action**, **Score banner** and **Favorites take over**
- The Live games leagues, **Switch every** and **Pick the best game**.
- **Game comes up before the start**, **Stays after the final** and what the panel does with **Two teams at once**
- The [Sync with my TV](/using/modes/#sync-with-my-tv) delay
- **How many games** and **Look** under **Games at once**
- Every ticker switch, **Play the scores you missed** and **Opponent scores too**
- **Team records** and **Game leaders**
- The **Field and win chance** switches, like **Field strip** and **Win chance**
- **Celebrations** (Off, Subtle or Full), and **Big plays**
- The timezone, and whether it follows your browser
- The night schedule: its times, whether the panel dims or goes dark, and the night brightness
- **Turn on for the game**, its **Turns on** time, **After the final**, **Holiday effects** and **Games take over**
- The Clock's **Look**, **Show date** and **Weather**
- Your message between games: its text, list address and timing
- **Panel size**, **Brightness** and the ticker's **Speed**. The size includes the rows, so a 128x128 screen comes back as two rows. On a [bigger screen](/using/panel-sizes/#bigger-screen-256x64-and-128x128) the file also keeps the Scoreboard's bigger-screen layout and how the two rows are cabled; another panel's backup leaves the cabling as it is, like the size.
- **Show how to connect when the panel starts**, **Install updates automatically** and **Follow beta**

The file also has your playlists, with their teams and their order, and the one Favorite teams is playing (or the [sport row](/using/playlists/#a-row-for-each-sport) it's playing). A backup saved during a playlist's **Plays on** hours has what you picked yourself, not the playlist the hours put on. Restored while a playlist's **Plays on** hours are on, the panel plays that playlist again if the backup has it, as a new panel would, and goes back to what you picked when the hours end. If the backup doesn't have that playlist, or has it without those hours, as with one from another panel, what the backup was playing goes on. See [Playlists](/using/playlists/). It keeps the [countdowns](/using/countdowns/) too: **Countdown to the next game**, and your own countdown's name and day. It also keeps the [news card](/using/news/)'s **News headlines** switch, the [weather card](/using/weather/)'s town, switch, **Degrees**, **Bottom line**, **Look** and **Weather from**, the tours you picked on the [Golf leaderboard](/using/golf/) card, **Fight cards** and the **Fighters** you follow on the [UFC](/using/ufc/) page, and every switch under **What takes turns**. Golfers you follow come back by name. The [F1](/using/f1/) card's scenes, **Look**, **Moments** and driver, the [Golf page](/using/golf/#the-golf-page) card's scenes, **Look** and **Moments**, the [Flights](/using/flights/) card's settings except your adsb.lol key, [Link scoreboards](/using/team-up/) except its **Link word**, and the [Game events](/using/game-events/) heads-up and webhook address are in it too. A restored town is looked up again only if the panel doesn't have it already, and a backup from older firmware leaves the cards it doesn't name as they are.

Your [effect playlists](/using/effects/#effect-playlists) are in it too, each with its effects, their times and its Shuffle switch. Which one is playing isn't: a restore leaves the panel on the page it's showing. An effect the panel you restore onto doesn't have drops out of its playlist.

[Your rotation](/using/rotation/) is in it, with its order and times, but not whether it was playing. Your pictures aren't in a backup, so on another panel their rows are passed over: take them out and add that panel's own.

## What isn't

- **Wi-Fi networks.** Passwords never leave the panel. A new or reset panel joins Wi-Fi through the Game Day app or its own setup hotspot first, then you restore. See [Wi-Fi](/using/wifi/).
- **The WiZmote pairing.** Pair the remote again. See [WiZmote remote](/using/remote/).
- **Your pictures**, in the [picture library](/using/pictures/#the-picture-library) or under **Pictures** on the Display tab. A factory reset erases them from the panel, so keep your own files and add them again after a reset or on a new panel. See [Factory reset and backups](/using/pictures/#factory-reset-and-backups).
- **Your adsb.lol key** for Flights. Paste it in again. See [Faster updates](/using/flights/#faster-updates).
- **Your Pirate Weather or Tomorrow.io key** for the weather. Restoring leaves a key the panel already has as it was; on a panel with none, paste it in again. See [Use Pirate Weather or Tomorrow.io with your own key](/using/weather/#use-pirate-weather-or-tomorrowio-with-your-own-key).

## When it won't restore

The panel checks the whole file before it changes anything. If a setting in it has the wrong kind of value, like text where a number goes, or a team or time the panel can't read, nothing changes and the page says which one, like **Not restored: mode should be a whole number. Nothing was changed.** That happens to a file that was edited by hand or damaged; restore an untouched copy instead.

**That file isn't a settings backup** means the file isn't one the panel saved.

**That backup is too big for the panel to take** means the file is bigger than the panel takes, about 20 KB. A backup the panel saved always fits, even with every favorite, playlist and effect playlist slot full, so this usually means the file was edited or wasn't saved by a panel.

**The panel didn't answer, so the backup may have been restored** means the panel may have the settings, but its answer got lost, usually on weak Wi-Fi. The page reads the panel again, so look at a few settings. If they aren't the ones from your file, restore it again. Doing it twice does no harm.

**The panel kept its own address** means the backup had no address of its own, like `den.local`, and the panel couldn't take away the one it has. The rest is restored. To remove it, go to **Device**, then **Name and address**.

**This backup is from newer firmware** means the file came from a panel on a release that saves backups differently. [Update the panel](/using/updates/), then restore it.

## When something is left out

A backup from a panel on a later release usually restores fine. If it has something this panel's firmware doesn't have yet, like a team, a league, a timezone, a scene on the F1 or Golf page, a **Fight cards** choice for UFC, a row of your rotation or a setting, or a number past what this panel takes, the page lists what it left out, like **This panel's firmware doesn't have: favs=epl:9999** or **mode=6**, and restores everything else. A favorite it leaves out leaves its slot empty, so the teams after it keep their remote buttons. A team listed in two favorite slots comes back once, in the first, with the second slot empty.

An old backup can leave out the ticker's **Speed**, listed as **scroll**, **Pick the best game**, or the team from the old My team mode. Set the first two again on the device page, and add the team as a favorite on the Teams tab. For that team only, make it your only favorite.

A message list address this panel's firmware can't read, like one from a later release that takes another kind of address, is left out and listed the same way instead of stopping the whole restore.

## For scripts and Home Assistant

The backup is a plain web address on the panel, so a script can save and restore it too:

```
curl -o backup.json http://gameday-2f6a70.local/gameday/settings
curl -X POST -H "Content-Type: application/json" --data-binary @backup.json http://gameday-2f6a70.local/gameday/settings
```

The restore answers `{"ok":true,"restart":false,"skipped":[]}`, or an `error` with the reason and nothing changed. Send it as `application/json`, as above.

The answer also has `kept`, like `"kept":["nick"]`: the settings this panel kept as its own because the file came from another panel: `nick`, `addr`, `panels` and `serpentine`.
