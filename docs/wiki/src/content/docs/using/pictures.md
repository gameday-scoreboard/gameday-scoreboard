---
title: "Pictures"
description: "Put your own picture, animated GIF or video clip on the panel between games: a fan photo, pixel art or a team wordmark."
sidebar:
  order: 12.6
---

Between games the panel can show your own pictures: a fan photo, a piece of pixel art, your family's name in your team's colors. An animated GIF plays.

On a Waveshare board with a storage area, the panel keeps a whole library of your pictures on a **Pictures** tab of its own; see [The picture library](#the-picture-library). Every other panel keeps up to 4, under **Pictures** on the Display tab.

## Add a picture

1. Open the [device page](/using/device-page/) and open **Pictures** on the Display tab, under **Between games**.
2. Tap **Add a picture** and pick a file. On a panel with a library, **Pictures** opens the Pictures tab, and the button is **+ Add**.

The app has it too: **Pictures** under **Between games** on the **Display** tab. Then **Add a picture** picks one from your phone's photos. The app treats each file the same way as the device page, below. Once the panel's [picture library](#the-picture-library) has a picture, the iPhone app keeps your pictures on a **Pictures** tab instead.

The panel keeps up to 4 pictures, and they stay through a restart and through updates. Nothing shows until you add one.

What you can add:

- **A photo or any still picture** (PNG, JPG or WebP). The device page shrinks it to fit the panel, keeping all of it, and sends it as a PNG. A PNG that already fits goes as it is, so pixel art stays exact.
- **A GIF**, still or animated, up to 128 by 64 pixels and 64 KB, with up to 300 frames. The device page can't resize a GIF, so make it the right size first; any GIF editor can.

The panel checks every file before it keeps it, and says what's wrong with one it turns down, like a GIF that's too big.

### The right size

| Your panel | Picture size |
| --- | --- |
| One 64x64 panel | 64 by 64 pixels |
| Two panels side by side | 128 by 64 pixels |
| A 192x64, 256x64 or 128x128 screen | 128 by 64 pixels, shown in the middle of the screen ([Panel sizes](/using/panel-sizes/)) |

A picture smaller than the screen is shown in the middle, on black, and the rest of the screen stays black while it's up, so none of the scoreboard shows around it. A 128-wide picture on a single 64x64 panel is shown at half size, so all of it still fits. Transparent parts show black.

## When it shows

Every 3 minutes between games, the next picture takes the screen for 10 seconds. An animated GIF plays at its own speed for about 10 seconds, or once through if it's longer, up to 30 seconds. A picture you just added comes up next.

Your pictures work like your [message between games](/using/messages/#a-message-between-games):

- They never cover a live game, a celebration, or the panel's own trouble messages, like **Can't get online**.
- They wait while a golf round, a race, a bout or two or four games have the screen, while you're [keeping score](/using/keep-score/), and while [After the final](/using/between-games/#a-page-that-takes-over-after-the-final) has Flights, Weather or the Smart board up. The next picture in line, or one you just added, comes up once the board is back.
- An [effect between games](/using/effects/#between-games) steps aside for each picture, then comes back.
- They take turns with your message, the [news](/using/news/) and the [College Top 25](/using/top-25/): only one is on the screen at a time. A message on **Whenever no game is on** keeps the board, so the pictures wait. If you add one then, the device page says so; to give pictures a turn, change **Show it** under **Message between games** to a time, like **Every 2 minutes**.

The Game Day app says so too: "Added, but your message holds the board between games, so the picture won't come up." The Android app says "the message card" in place of "your message" until its next update. Once you change **Show it** to a time, the note changes back to "It's up next".

## Delete a picture

Tap **Delete** next to it under **Pictures**. With no pictures left, the card is off.

To stop the pictures for a while without deleting them, turn off **Show between games** at the top of **Pictures** on the [device page](/using/device-page-display/#your-message-pictures-and-countdown)'s Display tab. If you add one while it's off, the device page says to turn it on.

## Room on the panel

Pictures live in the same memory as the panel's settings. The panel always keeps room for its settings, so on a panel with a lot saved it may take fewer or smaller pictures; the device page says so when one doesn't fit.

Because of that, **Factory Reset** deletes the pictures along with the settings. A [settings backup](/using/backup/) doesn't carry pictures either: keep your files, and add them again on a new or reset panel.

## The picture library

A Waveshare board with the 11.5 MB storage area keeps a picture library (an older board adds the area by itself after an update, see [Flash layout and storage](/diy/boards/#flash-layout-and-storage)), and there the device page has a **Pictures** tab, between **Teams** and **Display**. Once the library has a picture, **Pictures** on the Display tab opens this tab.

If an older board already keeps some of the 4 pictures above, they stay and keep taking turns until you add the first picture to the library. After that only the library's pictures play, so add those files to it again if you want them.

- **Up to 200 pictures**, each up to 1 MB. A GIF can be up to 128 by 64 pixels (64 by 64 on a single 64x64 panel) with up to 1,500 frames, so a long animation fits.
- **Add**: tap **+ Add**, or **Add your first picture** on an empty library, or drop a file on the tab from your computer. A photo or other still picture (PNG, JPG or WebP) is shrunk to fit the panel and sent as a PNG; a GIF goes as it is, so make it the right size first; a video clip becomes a GIF (see [Add a video clip](#add-a-video-clip)). The picture takes its file's name.
- **The space line** under the title says how much of the storage area your pictures use, like **3.2 MB of 11.5 MB used**. When the panel can't read the storage area's size, the line says so instead. A picture you delete gives its room back right away, even one the panel was just putting on the screen.
- **Tap a picture** to rename it, to set [when it plays](#when-each-picture-plays), to put it on the panel right now with **Show now**, or to delete it. **Show now** puts the picture on the whole screen, on black, over whatever the panel shows, for 10 seconds, with a GIF playing whole passes until those are up (a minute at most), then the panel goes back to what it was showing. A picture that was on its way to the screen for its turn when you tapped keeps its place and comes up at the next turn. A picture whose file is damaged doesn't play, and the panel keeps showing what it had up. Over **Effects**, the effect pauses for the picture and carries on after it, and an effect playlist picks up where it stopped. A banner you send, the heat or power warning, a Wi-Fi problem or the night's screen-off still takes the panel off Effects as it always does.
- **Select** picks several pictures at once, and **Delete** removes them together. **Select all** picks every picture in the library. If the panel doesn't answer a delete, the page says to check the list before you try again, since the pictures may be gone already. When it can't read the list either, the tab says the list may be out of date, and it catches up when the panel is back.

The tiles take your panel's shape, so a 128x64 panel shows wide tiles and a 128x128 screen square ones. The device page fetches the pictures only once you open the Pictures tab, and each one as it scrolls into view, so a big library of GIFs doesn't slow the panel's answers on the other tabs.

If the panel couldn't read the library's list when it started, the Pictures tab comes up empty, or shows only pictures added since, but your pictures are still on the panel. Unplug it and plug it back in, and they come back with their names and order, ahead of any you added since. If the list itself is damaged, they can't come back. To free their space, add any picture, then delete every picture on the tab: the panel removes the ones it couldn't list at the next restart.

The iPhone app has a **Pictures** tab too, between **Teams** and **Display**, on a panel with the picture library. It has the same tiles and space line, and:

- **+** adds a picture from your phone's photos. A photo opens a fit screen first: **Fill** crops it to the panel's whole shape (drag and pinch to pick the part), **Fit** shows all of it with black at the sides, **Stretch** fills the screen out of shape. Give it a name and tap **Add**. A GIF goes as it is, so make it the right size first.
- **Select** picks several pictures, **Select all** every one, and **Delete** removes them together.
- **Tap a picture** for **Show now**, **Edit fit** (a photo only), **Rename** and **Delete picture**.

On a panel without the library, the app has no Pictures tab, and pictures stay on **Pictures**, under **Between games** on the **Display** tab.

:::note[Coming in the next app update]
The Android app gets the **Pictures** tab too, with **Add** in place of **+**.
:::

### Add a video clip

The panel can't play a video, so the device page turns a few seconds of one into a GIF before it sends it. On your phone, open the device page, tap **+ Add** and pick a video from your phone; on a computer, pick or drop a video file, such as an MP4, MOV, MKV or WebM. A **Video clip** sheet opens, makes a GIF of the first 3 seconds, and shows it as the panel will:

- **Starts at**: slide to where the GIF begins.
- **Length**: 1 to 6, 8 or 10 seconds, up to the length of the video. It starts at 3, or at the longest choice for a shorter video.
- **Fill the screen**: off, all of the video shows, as big as fits, with black at the sides; a video filmed upright is a narrow strip. On, the middle of the video is cropped to the panel's whole shape.

Under the preview, the sheet says the GIF's size in pixels, its length, frames and file size. Tap **Add to panel** to send it. Each change makes the GIF again, which takes about as long as the part of the video it uses, whether the picture moves or stands still. A change while a GIF is being made stops it and starts the new one, without waiting for the old one to finish. **Add to panel** waits for the new GIF, so what you send is always the part you picked last.

A video taken sideways fits a wide panel better than an upright one. If yours is upright and your panel is wider than it is tall, a line under the preview says so; you can still add it.

The GIF has 10 frames a second and up to 256 colors for the whole clip. Where the picture stands still for a while, as in a screen recording, the GIF holds it for as long as the video does. A GIF can be up to 1 MB; if one comes out bigger, the sheet says so, and a shorter length fixes it. The device page reads the video with your browser, so it takes any video your browser can play. If it can't play one, the sheet says so: try another browser, or save the video as an MP4.

On iPhone, the app's **Pictures** tab adds a video clip too. Tap **+** and pick a video from your photos, and a **Video clip** screen opens with the same **Starts at**, **Length** and **Fill the screen**, plus a name. The phone makes the GIF the same way the device page does, so a clip comes out the same from either. Tap **Add to panel** to send it. A Live Photo goes as a photo.

:::note[Coming in the next app update]
On iPhone, if the video is upright and your panel is wide, a line under the preview says a video taken sideways fits better; you can still add it.
:::

:::note[Coming in the next app update]
On Android, the app's **Pictures** tab adds a video clip too. Tap **Add** and pick a video from your phone, and a **Video clip** screen opens with the same **Starts at**, **Length** and **Fill the screen**, plus a name. The phone makes the GIF the same way the device page does. If the video is upright and your panel is wide, a line under the preview says a video taken sideways fits better; you can still add it. Tap **Add to panel** to send it.
:::

### When the library's pictures show

Every 3 minutes between games, the next picture in the library takes the screen, in the order you added them, round and round, skipping any whose rules don't have it playing now (see [When each picture plays](#when-each-picture-plays)). Each stays up for 10 seconds, and an animated GIF plays whole passes until those are up, a minute at most. They follow the same rules as the [picture card](#when-it-shows): never over a live game, a celebration or a trouble message, and one card at a time with your message, the news and the College Top 25.

**Show between games** at the top of the Pictures tab turns the library's turns off and on, without deleting anything.

#### When each picture plays

Each picture has its own rules, set on its sheet under **When it plays**: tap the picture on the Pictures tab. The line under each tile says its rules, and **When they play** under the tiles lists every rule with its pictures, read only; each row's **Open** brings up the picture to change it. A picture can have more than one rule on. If the panel doesn't answer a change, the page says **Try again**, and it reads what the panel has before it sends the next one.

- **Between games**: the picture takes its turn with the others, every 3 minutes between games. A new picture starts with this on.
- **After your team wins**: when one of your [favorites](/using/favorites/) wins a game the board is showing, in **Live games** too, the picture comes up once, over the whole screen, a few seconds after the final and its win screen, and stays for its usual time: 10 seconds, or a GIF's whole passes. With several pictures on this rule, each win gets the next one. It follows a final the board showed as it happened, so a game that ended while the screen was off or another page was picked gets no picture, and neither does a win when a live game or another page keeps the screen busy for the next 10 minutes. With [Celebrations](/using/device-page-display/#celebrations) off, it comes up about 10 seconds after the final.
- **Game day morning**: from 6 AM until noon by the panel's clock, on a day one of your [favorites](/using/favorites/) plays, the picture joins the turns of the pictures on **Between games**, until the game starts. A game with no start time yet counts on its own day, all morning. It counts with the panel on [Favorite teams](/using/modes/#favorite-teams), not in **Live games**. A game that starts before 6 AM or the next day doesn't make a game day morning.
- **A time of day**: pick a time under the switch. Each day at that minute by the panel's clock, the picture comes up once, over the whole screen, and stays for its usual time. Two pictures on the same minute come up one after the other. Turning it on starts it a minute or two from now, so you see it play; then set the time you want. When that minute finds the board busy, the picture waits for it, up to 5 minutes: a live game, a final or its win screen, the screen off, or another page up, whether you picked it or [your own rotation](/using/rotation/) or **After the final** put it there. The same goes while another picture is up over the whole screen: one from **Show now**, a win's picture, or a picture in your rotation. If the board isn't back within those 5 minutes, the picture waits for the next day. If the panel is short of memory at that moment and can't load the picture, it tries again every few seconds for about a minute before the picture waits for the next day. On the night the clocks go back, a time in the hour that repeats plays twice, and when they go forward, a time in the hour that is skipped doesn't play that day.
- **On a date**: pick a month and a day. All that day, from midnight to midnight by the panel's clock, the picture has every turn between games, ahead of the pictures that take turns between games, which wait for the next day. Two pictures on the same date take turns with each other. It comes back every year; a picture on Feb 29 plays only in a leap year. Turning it on starts on today's date.
- **Pin as the idle screen**: the picture stays up for as long as it is between games, in place of the board's cards and the other pictures' turns, which wait while it is pinned. A game takes the screen back, and the picture returns after it. [After the final](/using/between-games/#a-page-that-takes-over-after-the-final) still turns the panel off, or brings up Flights, the Weather or the Smart board, and the picture waits for those; the clock and effects from there don't show while a picture is pinned. Pin several and they take turns, each for its usual time. A picture on **After your team wins** or **A time of day**, and **Show now**, come up over it and it comes back after. A message on **Whenever no game is on** keeps the board instead, and so does [your own rotation](/using/rotation/) while it plays with a picture in it or without the Scoreboard. Turn the switch off to get the cards and the turns back. If the panel can't load a pinned picture, it tries again every 10 seconds for a minute, then lets the cards and the other pictures have their turns and tries the pinned one every 5 minutes.

With every rule off, the tile says **Not playing**, and the picture comes up only when you tap **Show now** or in [your own rotation](/using/rotation/). Turning **On a date** back on brings back the date it had, and **A time of day** its time, except 12:00 AM: the panel keeps that as no time, so it starts a minute from now again and you set midnight once more.

:::note[Coming in the next app update]
On iPhone, the tile of a picture in [your list](/using/rotation/) says **In your list** while the list plays, and **When they play** has a row for them.
:::

To have a picture take turns with whole screens, like the Weather and the Clock, for as long as you say, or stay up all the time, put it in [your own rotation](/using/rotation/). It shows there whatever its rules are.

Every rule needs **Show between games** on. The rules that take turns play in the picture card's turns, so a message on **Whenever no game is on** holds them back as it does every picture; a picture on **After your team wins** or **A time of day** comes up over the message. A panel on firmware from before **When it plays** shows no switches, and every picture in its library takes turns between games.

The iPhone app sets the same rules. On the **Pictures** tab, tap a picture and find **When it plays**. The line under each tile says its rules, in place of PNG or GIF. **When they play** is on the **Display** tab after **Between games**, read only: tap a row to open its picture, and if several pictures share the rule, pick one from the list. **Edit fit** keeps the picture's rules.

:::note[Coming in the next app update]
On iPhone, **When it plays** has **Between games**, **Game day morning** and **On a date** for now. **After your team wins**, **A time of day** and **Pin as the idle screen** get their switches there too.
:::

:::note[Coming in the next app update]
The Android app sets the same rules, and its list on the **Display** tab is **What plays when**.
:::

While the library has pictures, any you added under **Pictures** on the Display tab before sit out. They stay saved, and come back once the library is empty. Until then the panel takes no new ones there, from the device page or the phone app.

### Factory reset and backups

A [factory reset](/using/buttons-and-resets/#factory-reset) erases the whole library: every picture, its name and its order. The panel comes back with an empty Pictures tab, ready for new ones, and the next owner can't see or open yours. Like **Delete**, it doesn't overwrite the old picture data, which stays on the board's flash chip until new pictures take its place, so someone who reads the chip itself could still recover some. A restart, an update and **Reset Wi-Fi** leave the library alone.

A [settings backup](/using/backup/) doesn't carry the library's pictures. Keep your own files, and add them again after a factory reset or on a new panel.

To clear the library and keep your settings, delete the pictures on the Pictures tab: tap **Select**, then **Select all**, then **Delete**.
