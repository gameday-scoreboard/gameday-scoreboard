---
title: "Effects"
description: "Fill the panel with a moving pattern in place of the scoreboard, from the device page or Home Assistant, and what the panel still does while one runs."
sidebar:
  order: 13
---

**Effects** fills the whole panel with a moving pattern, one of 52 from the [WLED](https://kno.wled.ge) project, in place of the scoreboard: a slow plasma for the shelf, falling snow in December, fireworks at a party. It is one of the pages under **Choose what to show**. The device page, the app, Home Assistant and the remote all keep working while a pattern runs.

Nothing plays an effect unless you pick it, or set **After the final** to **Show effects** (see [Between games](#between-games)).

## Turning it on

On the [device page](/using/device-page/)'s Home tab:

1. Add **Effects** to the list under **Choose what to show**, and tap its picture to keep it up.
2. Tap **Effects settings** under the list and pick an **Effect** and a **Palette**. The same page is **Effects** on the Display tab. On a panel with a team, the palette starts on **\* Colors Only**, your team's colors (see [Your team's colors](#your-teams-colors)). **Default** is the palette the effect was designed with.
3. Set **Speed** and **Intensity**, 0 to 255. What intensity does depends on the effect: how many drops in **Rain**, how many circles drift around in **Blobs**, how big the blobs in **Metaballs**, how many fireworks go up.

The panel keeps the effect, speed and intensity through a restart, an update or a power cut. It saves them once they have stayed the same for 2 seconds, so a slider you drag is saved where you let go. **Reboot** and an update keep a change made just before them too; a power cut in those 2 seconds brings back the one before. The palette starts over on your team's colors. After a crash or a freeze the effect is **Matrix**, in case yours caused it; yours is back after the next normal restart, or when you pick it.

**Drift** keeps its full pattern of dots even after weeks on the panel.

Press play to go on with the rest of the list, or tap the picture of the **Scoreboard** (add it if it isn't in the list) to get the board back. **Brightness**, **Panel on** and the [night schedule](/using/brightness-and-clock/#night-schedule) work on an effect the same as on the board.

In [Home Assistant](/using/home-assistant/), **Select Page** has the same **Effects** option, **Page Next** and **Page Previous** step through it, and **Effect**, **Effect Palette**, **Effect Speed** and **Effect Intensity** set the pattern, so an automation can put a pattern up for a party and the Scoreboard back at bedtime. In the [Game Day app](/get-started/the-app/), the same controls show once you pick the **Effects** page.

## Your team's colors

On a panel with a team (or favorites), effects play in your team's colors. The panel gives the effect two colors: your team's, and during a live game your opponent's (between games, white, or gold for a team whose color is close to white). A team color too dark to see on the panel, like navy or black, is brightened, the same as on the board.

The palette starts on **\* Colors Only**, which uses only those two colors, so a pattern like **Plasma Ball** or **Metaballs** glows in your team's colors and nothing in between. The other palettes that start with **\*** use them too: **\* Color 1** is your team's color alone, **\* Colors 1&2** and **\* Color Gradient** blend between them. Patterns with a background, like **Fireworks**, **Rain** and **Snow Fall**, keep it black, so on those **\* Colors 1&2** blends your team's color with black.

Pick any other palette and the effect keeps it until the panel restarts. Every restart starts on your team's colors again. With no team or favorite picked, effects play in their own colors, as they were designed. In Live games, a game on the board that isn't your team's doesn't change them.

## Between games

The panel can play an effect by itself whenever no game of yours is on, and go back to the scoreboard for the next one. It's off on a new panel. To turn it on:

1. Keep **Effects** up and pick the effect, palette, speed and intensity you want (see [Turning it on](#turning-it-on)). Then add the **Scoreboard** if it isn't in the list, and take everything else out.
2. On the device page's Display tab, open **After the final** and pick **Show effects**.

From then on, once your game's final has been up a while (30 minutes, 10 for baseball), the panel switches to **Effects** and plays that effect. It does the same whenever no game of your team or your favorites is on and the next one isn't close, so a panel with no game coming up for months plays it instead of the off-season clock and "No upcoming game". It goes back to the scoreboard by itself:

- at the **Turns on** time before your next game starts (it's under **Before a game** on the Display tab, 15 minutes to start), or when a game of yours goes live, and stays there through the game and its final.
- while [F1](/using/f1/), [Golf](/using/golf/#the-golf-page) or [UFC](/using/ufc/) comes up by itself for a race, a round or a bout. The effect comes back after it.
- when you pick a team, a mode or your favorites, press a [remote](/using/remote/) button that follows something or picks a page, or pick another page under **Choose what to show**. The panel stays on what you picked, and the effect comes back after your next game's final.

While it's between games, the effect steps aside for a few seconds, then comes back, for the cards you turned on under **What takes turns** that keep their turns: your own [countdown](/using/countdowns/), the [weather](/using/weather/), your [message](/using/messages/) and your [pictures](/using/pictures/), one every 3 minutes. News, the [College Top 25](/using/top-25/) and the other cards wait. A message on **Whenever no game is on** keeps the board, so the effect doesn't come up. The countdown to your next game waits until the scoreboard is back.

Anything on the [list below](#what-the-panel-does-while-an-effect-runs) still takes the screen. After a banner, the night schedule's screen-off, **Panel on** off, the heat or power mark, or a Wi-Fi or internet problem, the effect comes back once it's over. Starting the effect by itself never turns night mode off or lights a panel that's off.

It only takes over while the panel is on **Scoreboard**: with any other page picked under **Choose what to show**, like the Clock, the Smart board or Effects, the panel stays on that page. In Live games, a game on the board that isn't your team's keeps the board.

### Holiday effects

With **After the final** on **Show effects**, the effect between games changes for three holidays:

- **July 4**: fireworks in red, white and blue (**PS Fireworks**).
- **Halloween**, October 31: ghosts swirling in orange and purple (**PS Ghost Rider**).
- **Christmas**, December 24 to 26: falling snow (**Snow Fall**).

The holiday's effect plays all day, from midnight to midnight on the panel's own clock. The next day, or once your next game is near, your own effect, palette, speed and intensity come back as you had them. If you pick an effect, palette, speed or intensity during a holiday, the panel keeps yours, in your team's colors unless you picked a palette, until your next game is near, also after a message has had the screen. After that game the holiday's effect comes back. In Live games it also comes back after a game that isn't your team's has had the board. A pick on one holiday doesn't hold off the next one.

**Holiday effects** is on by default. It shows under **After the final** on the device page's Display tab when **Show effects** is picked; turn it off to keep your own effect on holidays too. Holiday effects never play unless **After the final** is on **Show effects**, and an effect you put up yourself under **Choose what to show** is never changed for a holiday.

## Effect playlists

An effect playlist is a list of effects the panel steps through on its own, each for as long as you choose, like a playlist in WLED: a few calm patterns for an evening, or fireworks, bursts and rain for a party. You can keep up to 4 effect playlists of up to 8 effects each. They are separate from the [team playlists](/using/playlists/) on the Teams tab, which is why everything about them says **Effect playlist** in full.

To make one, open **Effects** on the device page's Display tab and find **Effect playlists**:

1. Tap **New effect playlist** and give it a name of up to 16 characters. Any name works except one another effect playlist has and **None**, which is the choice that stops a playlist. Emoji are left out of the name.
2. Tap **Add an effect**. The new effect starts as whatever the panel is showing now, so you can try an effect, palette, speed and intensity above it first and then add it. Change any of them in the row after: the effect and palette from their lists, the speed and intensity with their sliders. A list opened as the page loads can start with only the effect it has now, and the rest join it a moment later.
3. Pick how long it stays up from **For**, from 1 second to 1 hour. A new effect stays up for 15 seconds.
4. Use the arrows to put the effects in order, and the **✕** to take one out.
5. Turn on **Shuffle** to play them in a random order instead. Shuffle shows every effect once before any of them comes round again, and never the same one twice in a row.

Tap **Play** to start it. The panel switches to **Effects** if it isn't there already, and the playlist says **Playing now**. The **Effect playlist** picker above **Effect**, **Palette**, **Speed** and **Intensity** (below them in the app) shows which one is playing and starts or stops one too (**None** stops it).

The playlist stops, and the panel stays on the effect it was showing, when:

- you pick an effect, palette, speed or intensity yourself, on the device page, in the app or in Home Assistant. The panel keeps what you picked. Pick the playlist again to start it over.
- the panel leaves **Effects**, whether you pick another page or the panel takes the screen back for one of the reasons below.
- you delete the playlist or take out all its effects.

Editing the one that's playing doesn't start it over. It carries on from the effect that's up: change that effect and the change shows at once, take it out and the next one comes up, and changing, adding or moving the others leaves it playing. Renaming the playlist or moving it in the list doesn't interrupt it either.

If someone takes an effect out of the list on another phone or computer while you have the page open, moving or removing it changes nothing, and the page says so, like **That effect isn't in Party anymore**.

A playlist that was playing when the panel restarted, or lost power, carries on when it's back. The effect playlists themselves are kept, and a [settings backup](/using/backup/) saves them.

A [WiZmote remote](/using/remote/#a-button-that-plays-an-effect-playlist) button can start one too: set it to **Effect playlist:** and the playlist's name under **Choose what to show**.

In [Home Assistant](/using/home-assistant/), the **Effect playlist** select lists **None** and your effect playlists by name. Picking one plays it, so an automation can start the party playlist at 7 PM. Home Assistant reads the names when it connects, so one you add or rename shows up there after the next reconnect.

## What the panel does while an effect runs

The effect has the whole screen, so the things the panel draws on the board wait until you leave the Effects page: a score and its celebration, the countdown, the line score, another favorite's score banner and your [message between games](/using/messages/). Home Assistant gets nothing about games either: no score, no [game event](/using/game-events/), and each game entity keeps its last state until the Scoreboard is back. An automation that waits for a score doesn't run while an effect is up. The device page names the effect in place of the game, like **Playing the Matrix effect**.

A picture you send with [**Show now**](/using/pictures/) shows over an effect without leaving it, and so does a [rare plane that takes the panel](/using/flights/#rare-planes-on-any-page). The effect pauses for the picture's time and carries on after it, the panel stays on **Effects**, and an effect playlist picks up where it stopped. Putting Effects up while a picture is on the screen, by picking it, playing a playlist or **After the final**, starts the effect once the picture is done.

When the panel has something to tell you, or you ask it for the screen, it switches back to **Scoreboard** itself. The device page and Home Assistant show the change, and the panel's log says why. That happens for:

- A lost Wi-Fi (**Can't find** or **Can't join** your network), a Wi-Fi that wants a sign-in, and a clock that still isn't set 30 seconds after the panel joins Wi-Fi, as when the power comes back before the internet does (see [Panel messages](/help/panel-messages/)). If the internet drops later, the effect stays up.
- The heat or power mark in the corner: **Running warm** or **Power dipped**.
- A message you send with **Show a message** from the device page, the app or Home Assistant. It shows over the board, not over the effect.
- Holding the button on top of the scoreboard for the panel's address, and **Show on panel** under **FCC information**.
- A firmware install, so the panel sits on the board, not a pattern, until it restarts. Effects you picked comes back after that restart.
- The night schedule's screen-off, and turning **Panel on** off. Picking Effects while the panel is dim or dark for the night turns night mode off for the rest of the night, the same as **Panel on** or a team pick.

Picking Effects while the heat or power mark is up, or while the panel says its Wi-Fi wants a sign-in, leaves the panel on **Scoreboard**, and the panel's log says why.

With Effects picked in the app or Home Assistant, the panel stops reading scores, apart from a check once a minute of a live game it was showing, and Home Assistant gets nothing about games. Back on the Scoreboard, the same game is up with the score current. Kept up from the list on the device page, Effects leaves the scores running behind it. After an hour or more with no game on, a panel that stopped reading says **Loading scores** (**Loading** on a 64x64 panel) for a second or two first. Effects that **After the final** puts up between games keep watching for your next game, so the scoreboard comes back in time.

Effects you picked comes back after a restart or a power cut, with its playlist if one was playing, once the panel is on Wi-Fi. Until then the panel shows its [Wi-Fi messages](/help/panel-messages/), or the setup QR code after a Wi-Fi reset. A restart from a crash or a freeze starts on the Scoreboard instead, in case the effect caused it. An effect that **After the final** put up comes back on its own at the next check between games.

## The effects

The 52 patterns in the list. Some, like **Scrolling Text** (it says GAME DAY) and **Halloween Eyes**, suit a particular night; most look best with a palette that fits the room (see [The palettes](#the-palettes)).

- Black Hole
- Blobs
- Colored Bursts
- Crazy Bees
- Distortion Waves
- DNA
- DNA Spiral
- Drift
- Drift Rose
- Firenoise
- Fireworks
- Fireworks 1D
- Frizzles
- Game Of Life
- Ghost Rider
- Halloween Eyes
- Hiphotic
- Julia
- Lissajous
- Matrix
- Metaballs
- Noise2D
- Octopus
- Palette
- Plasma Ball
- Polar Lights
- PS Attractor
- PS Ballpit
- PS Box
- PS Fire
- PS Fireworks
- PS Fuzzy Noise
- PS Galaxy
- PS Ghost Rider
- PS Impact
- PS Volcano
- PS Vortex
- PS Waterfall
- Pulser
- Rain
- Ripple
- Ripple Rainbow
- Rotozoomer
- Scrolling Text
- Sindots
- Snow Fall
- Soap
- Spaceships
- Squared Swirl
- Sun Radiation
- Tartan
- Waving Cell

The patterns that react to sound are left out.

Most patterns run at the panel's full frame rate, about 43 frames a second, on a 64x64 panel. The busiest ones, **Distortion Waves**, **Soap** and **Tartan**, run slower, and on a 128x64 display more of them do. A slower pattern just moves more slowly, which suits some rooms.

## The palettes

The 72 palettes in the **Palette** list, in its order. **Default** is the palette each effect was designed with. **\* Random Cycle** moves through random colors, and the four after it use your team's colors (see [Your team's colors](#your-teams-colors)).

**Default**, **\* Random Cycle**, **\* Color 1**, **\* Colors 1&2**, **\* Color Gradient**, **\* Colors Only**, Party, Cloud, Lava, Ocean, Forest, Rainbow, Rainbow Bands, Sunset, Rivendell, Breeze, Red & Blue, Yellowout, Analogous, Splash, Pastel, Sunset 2, Beach, Vintage, Departure, Landscape, Beech, Sherbet, Hult, Hult 64, Drywet, Jul, Grintage, Rewhi, Tertiary, Fire, Icefire, Cyane, Light Pink, Autumn, Magenta, Magred, Yelmag, Yelblu, Orange & Teal, Tiamat, April Night, Orangery, C9, Sakura, Aurora, Atlantica, C9 2, C9 New, Temperature, Aurora 2, Retro Clown, Candy, Toxy Reaf, Fairy Reaf, Semi Blue, Pink Candy, Red Reaf, Aqua Flash, Yelblu Hot, Lite Light, Red Flash, Blink Red, Red Shift, Red Tide, Candy2, Traffic Light.
