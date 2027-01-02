---
title: "Panel sizes and layouts"
description: "The panel arrangements the firmware drives, from one 64x64 panel to 192x64, 256x64 and 128x128, what each layout shows, and how to change it."
sidebar:
  order: 11
---

One firmware drives every arrangement of HUB75 LED panels below. The panel size is a setting, not a different install: setup asks it first on a panel you built, and **Panel size** on the device page changes it later. Go by the total size: it doesn't matter how many panels make it.

| Arrangement | Layout | Panel size |
| --- | --- | --- |
| One 128x64 panel | Wide | **128x64** |
| Two 64x64 panels side by side | Wide | **128x64** |
| One 64x64 panel | Single | **64x64** |
| Three 64x64 panels side by side | Three wide | **192x64** |
| Two 128x64 panels side by side | Bigger screen | **256x64** |
| Two 128x64 panels, one above the other | Bigger screen | **128x128** |

Four 64x64 panels count the same as two 128x64, in a row or in two rows of two. How to wire the bigger screens, 192x64 included, is on [Panels](/diy/panels/#bigger-screens-256x64-and-128x128).

The Game Day Scoreboard ships with one 128x64 panel, and its firmware starts on the wide layout. Built your own? See [Panels](/diy/panels/).

## What each layout shows

### Wide: 128x64

The logos sit at the far edges with the abbreviations and big scores between them. Under the scores is the game clock, and under that the situation row: down and distance in football, red in the red zone; the count, a diamond of the runners and the outs in baseball; the latest goal in soccer; a team and what is happening to it in basketball, with the detail on the row below ([Basketball](/using/basketball/#during-the-game)); the finished sets in volleyball. When the panel turns to another game, the one before stays up with its own situation row until the new logos are in, a few seconds at most. The records sit under the logos before and after a game and at its breaks; while the clock runs they step aside so the clock row reads on its own (the device page's **Team records during games** changes that). Football's timeout pips and soccer's red card marks stay under the logos. The ticker runs along the bottom.

During setup, the QR code for the Game Day app sits on the left half with the words beside it.

### Single: 64x64

The two logos sit side by side at the top, with the abbreviations and scores stacked under them. During play the game clock takes the abbreviations' place, and the gold possession line in football goes under the score. Baseball's diamond sits between the two scores with the outs as three dots under it.

A single panel has no room for the records, the timeout pips, the red card marks or the situation row, so down and distance, the count and the soccer goals are in the ticker only, when their switches are on, and so are volleyball's finished sets. See [The ticker](/using/ticker/).

Before a game, a single panel shows both teams' records on the ticker, after the start time (and after the playoff series in baseball, basketball and hockey, when there is one). A 128x64 panel shows them under the logos.

The off-season clock shows the date under the time, and the next game goes in the ticker. During setup, the QR code and the words take turns on the screen.

### Three wide: 192x64

A 192x64 screen is a 128x64 panel's worth with a 64 pixel column beside it. Most pages draw the 128x64 picture on the left two thirds and use the column for more of the same page; a few are laid out for the whole width. There's no **Layout** choice on this size.

- **Scoreboard**: the game as a 128x64 panel shows it, with two of your other favorites' games in the column when the panel follows your favorite teams, each on three lines: the away team, the home team, each with its score once the game starts, then the game clock, the start time or **Final**. When there is no other game to list, the column shows the time, the day and the date. The ticker runs along the bottom of the game.
- **Clock**: the time in digits as tall as the screen, with a column of three short lines to its right: AM or PM, the day, like **Fri**, and the day of the month.
- **Weather**: **Sky** and **Day ahead** fill the whole width. **Big picture** keeps its 128x64 picture and words on the left and puts three of the next hours in the column, each with its time, temperature and chance of rain, so its bottom line skips the next hours turn, as on 256x64. **Posters** keeps the weather now on the left and the posters take turns on the 128x64 beside it.
- **Flights**: **Radar**, **Tilted radar**, **Ride along** and **Night map** keep their picture on the left and your plane's details in the column. **All around you**, **The trip** and **Globe** fill the whole width. **Flight board** puts the next two planes in the column.
- **Golf**: the scene on the left, and the top seven of the leaderboard in the column, with the place, the surname and the total. A golfer you follow who isn't in the top seven takes the last line, in their color. Messages use the whole width.
- **F1**: the race picture on the left, and six rows of the timing tower in the column, or the next six beside the running order. Messages and the next session use the whole width. See [F1](/using/f1/#on-a-192x64-screen).
- **Banner**, **Smart board** and **Effects**: across the whole width.
- **Celebrations**, **the cards that take turns between games** and the scoreboard's messages between games, like **Today's NFL scores**, take the left 128x64, and the column beside them keeps your other favorites' games, or the time and date when there are none.
- **Pictures** sit in the middle of the screen, with black around them.
- **UFC**: the 128x64 picture on the left, and three more bouts from the card in the column. See [UFC](/using/ufc/#on-a-192x64-screen).
- **[Two or four games at once](/using/games-on-screen/)** keep the 128x64 picture on the left, and the column has two more of your favorites' games, or the time, the day and the date.

### Bigger screen: 256x64 and 128x128

A 256x64 or 128x128 screen is two 128x64 panels' worth. Some pages are laid out for the whole screen; the rest show the 128x64 picture a Game Day Scoreboard shows, with the rest of the screen dark.

These use the whole screen:

- **Scoreboard**: **Layout** under **Panel size** picks one of two.
  - **One game, full screen**, the first choice, draws one game across the whole screen. On 256x64 a big logo sits at each end, with the scores and the rest of the board between them. On 128x128 the two logos fill the top half, with the scores and the game clock under them. Where the game clock goes, the board says before the game when it starts, like **7:20 PM** or **Sat 12:30P**, unless the kickoff forecast is there. After the game it says how it ended, like **Final** or **Final/OT**.
  - **Game + other scores** draws the game as a 128x64 panel shows it, with your other favorites' scores in the room left, one game a row: to its right on 256x64, under it on 128x128. When none of them has a game to list, that room shows the time in big digits with the day and date under it.

  With either one, the ticker runs along the bottom.
- **Clock**: every look is laid out for the whole screen. **Ballpark sky**, the one a panel starts on, draws the time over a stadium as wide as the screen. **Digital** shows the time in big digits with one small line under it, the date and AM or PM. With **Show date** off the digits get bigger still. On 256x64, **Nixie tubes** and **Flip cards** show the seconds too. See [The Clock page](/using/brightness-and-clock/#the-clock-page).
- **Flights**: every look is drawn for the whole screen. On 128x128, most of them fill the square with their picture and put your plane's details in the corners.
- **Show a message**: your words take the biggest size that fits the whole screen, in its middle. See [Your own messages](/using/messages/#show-a-message-now).
- **Smart board**: the rows spread over the whole screen in the biggest letters that fit, and a row too long for its letters scrolls. See [Smart board](/using/smart-board/).
- **Celebrations** on 128x128, like a touchdown or the panel's own **GAME DAY!**: the show fills the whole screen, over the game or the card under it, with the words in bigger letters, on two lines when they don't fit one. The big plays, like a dunk or a pick six, draw their 64x64 pictures at twice the size.
- **The scoreboard's messages between games**, like **Today's NFL scores** or **No upcoming game**, with **One game, full screen**: the words fill the whole screen in the biggest letters that fit, without breaking a word across two lines.
- **[Two or four games at once](/using/games-on-screen/)**: two games are the same size, side by side on 256x64 and one over the other on 128x128. Four are one big game and three in rows, or all the same size with the **Color wall** or **Every field** look.
- **The [Champions card](/using/playlists/#the-champions-card)** on 128x128: the champion's logo at 64 pixels, with each playoff game under the other team's logo.
- **Weather**, **Golf**, **F1** and **UFC** have their own bigger-screen layouts: see [Weather](/using/weather/#bigger-screens), [Golf](/using/golf/#on-a-256x64-or-128x128-screen), [F1](/using/f1/#on-a-256x64-or-128x128-screen) and [UFC](/using/ufc/#on-a-256x64-or-128x128-screen).

These keep the 128x64 picture:

- **The cards that take turns between games**, like the countdown to your next game, your [message](/using/messages/#a-message-between-games), [pictures](/using/pictures/), the news and Top 25: in the middle of the screen. On 128x128 with **One game, full screen**, the rest of the screen is black while a card is up, and the game comes back when it's done.
- **Celebrations** on 256x64: in the middle of the screen, over the card or the game under them.

## Changing the panel size

On a panel you built, setup's first screen, **Which panels does it drive?**, offers all five sizes. See [Pick the panel size](/get-started/setup-device-page/#pick-the-panel-size).

After that, the Device tab shows **Panel size** as one row with the size the panel runs at. Only change it if you built your own panel.

1. Open the device page and go to the Device tab.
2. Open **Panel size** and click the picture that matches your panel: **128x64**, **64x64**, **192x64**, **256x64** or **128x128**. Go by the total size: two 64x64 panels side by side count as 128x64, and three count as 192x64.
3. The page says **Restarting as** and the size. The panel restarts with the new layout a second later, and the page reconnects when it's back.

On 256x64 or 128x128, **Panel size** also has **Layout**, **One game, full screen** or **Game + other scores** (see [above](#bigger-screen-256x64-and-128x128)). On 128x128 it has **Serpentine** too, off at first: turn it on if one panel is mounted upside down because the HUB75 cable between them is short, and the bottom panel's picture turns over to match. See [Panels](/diy/panels/#bigger-screens-256x64-and-128x128). Each of these restarts the panel, as a new size does.

If the panel couldn't save a change, the page says so, whether the panel restarted or not, and you can make the change again. A size change that didn't save doesn't show up later either: the panel keeps the size it had through every restart and power cut.

On a panel set to 64x64, the device page notes the things a single 64x64 panel has no room for, like **Games at once** and the team records. On 128x64 it doesn't mention 64x64 at all until you open **Panel size**.

Your team and settings stay as they were. A [factory reset](/using/buttons-and-resets/) brings a Game Day Scoreboard back at 128x64, the size it was made as. A panel you built comes back at the size its firmware starts on, 128x64 for the Waveshare build and 64x64 for the MoonHub75 build, and setup asks its size again. A MoonHub75 board installed with the installer's old 128x64 choice runs the MoonHub75 build after its first update, so a reset after that brings it back at 64x64; see [Panels and power](/diy/panels/#change-the-layout). Picking a size in setup or under **Panel size** doesn't change what a reset comes back to.

## Wrong size?

If the layout doesn't match the panel, the picture looks wrong:

- **The picture shows twice, side by side** (two QR codes during setup, for example): the panel is set to one 64x64 panel but is a 128x64 display. Pick **128x64**.
- **Half the board is blank, or only part of it shows**: the panel is set to 128x64 but is a single 64x64 panel. Pick **64x64**.
- **The picture doesn't fit a 192x64, 256x64 or 128x128 screen**: the panel is set to another size. Pick its size again under **Panel size**, as in [Changing the panel size](#changing-the-panel-size). Pieces of the right picture in the wrong order are wiring: see [Panels](/diy/panels/#bigger-screens-256x64-and-128x128).

More fixes are in [Troubleshooting](/help/troubleshooting/).
