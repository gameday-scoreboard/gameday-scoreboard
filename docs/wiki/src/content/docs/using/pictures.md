---
title: "Pictures"
description: "Put your own picture or animated GIF on the panel between games: a fan photo, pixel art or a team wordmark."
sidebar:
  order: 12.6
---

Between games the panel can show your own pictures: a fan photo, a piece of pixel art, your family's name in your team's colors. An animated GIF plays.

## Add a picture

1. Open the [device page](/using/device-page/) and find **Pictures** on the Customize tab.
2. Tap **Add a picture** and pick a file.

The app has it too, on iPhone and Android: **Settings > Customize > Pictures** (on iPhone, **Customize** on the Board gets you there too), then **Add a picture** picks one from your phone's photos. The app treats each file the same way as the device page, below.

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
| A 256x64 or 128x128 screen | 128 by 64 pixels, shown in the middle of the screen ([Bigger screen](/using/panel-sizes/#bigger-screen-256x64-and-128x128)) |

A picture smaller than the screen is shown in the middle, on black. A 128-wide picture on a single 64x64 panel is shown at half size, so all of it still fits. Transparent parts show black.

## When it shows

Every 3 minutes between games, the next picture takes the screen for 10 seconds. An animated GIF plays at its own speed for about 10 seconds, or once through if it's longer, up to 30 seconds. A picture you just added comes up next.

The picture card works like the [message card](/using/messages/#a-message-card):

- It never covers a live game, a celebration, or the panel's own trouble messages, like **No internet**.
- It takes turns with the message card, the [news](/using/news/) and the [College Top 25](/using/top-25/): only one is on the screen at a time. A message card on **Whenever no game is on** keeps the board, so the pictures wait. If you add one then, the device page says so; to give pictures a turn, change **Show it** under **Message card** to a time, like **Every 2 minutes**.

The iPhone app says so too: "Added, but the message card holds the board between games, so the picture won't come up." Once you change **Show it** to a time, the note changes back to "It's up next".

:::note[Coming in the next app update]
The Android app says so too when a message card holds the board.
:::

## Delete a picture

Tap **Delete** next to it under **Pictures**. With no pictures left, the card is off.

To stop the pictures for a while without deleting them, turn off **Show between games** at the top of the **Pictures** card on the [device page](/using/device-page/#customize)'s Customize tab.

## Room on the panel

Pictures live in the same memory as the panel's settings. The panel always keeps room for its settings, so on a panel with a lot saved it may take fewer or smaller pictures; the device page says so when one doesn't fit.

Because of that, **Factory Reset** deletes the pictures along with the settings. A [settings backup](/using/backup/) doesn't carry pictures either: keep your files, and add them again on a new or reset panel.

## The picture library

A Game Day Scoreboard on the Waveshare board with the media flash layout has a picture library instead of the 4 pictures above: about 11.5 MB of its own, room for well over a hundred 128 by 64 GIFs. It starts empty and holds only what you add.

On the [device page](/using/device-page/), **Pictures** shows **Yours** with how many you have, how much room they take ("3.1 MB of 11.5 MB used") and a tile for each, playing in the shape of your screen. With none yet, it says **Add your first GIF**.

### Add one

Tap **Add** and pick a GIF, PNG, JPG or WebP of any size. A fit screen shows it at your screen's real size:

- **Fit** keeps all of it, with black around it. **Fill** covers the screen; drag the picture to choose the part that shows. **Stretch** fills the screen and changes its shape.
- **Speed** plays a GIF slower or faster.
- The meter shows how big the file will be. A file can be up to 1 MB, and a GIF up to 1,500 frames.

**Send to panel** keeps it, and it comes up on the panel right away.

### When each one plays

Tap a picture to choose when it plays. More than one can be on:

- **Between games**: it takes turns every 3 minutes, like the picture card. New pictures start with this on.
- **After your team wins**: it comes up about 20 seconds after one of your teams wins, once the win screen has had its turn.
- **Game day morning**: it joins the turns before noon on a day one of your teams plays, until the game starts.
- **A time of day**: it comes up at that time once a day, unless a game is live.
- **On a date**: on that day each year, like a birthday, it plays first in every turn.
- **Pin as the idle screen**: it stays on the screen between games, until a game comes on.

A picture stays up for 10 seconds, or plays once through if it's a longer GIF, up to a minute. **Show now** puts it up at once.

Pictures play on the scoreboard. With another page picked under **Showing** (the clock, weather or a UFC card, say), the turns and the pinned picture wait until the scoreboard is back.

### Delete, keep and back up

Tap **Select**, pick the ones to go, and tap **Delete**.

Each picture has **Keep through a factory reset**, on for a new one. **Factory Reset** deletes only the pictures with it off. A [settings backup](/using/backup/) saved from the device page carries the library's pictures too, and loading the backup adds back the ones the panel doesn't have.

Moving a panel to the media flash layout, or back, starts the library empty.
