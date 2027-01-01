---
title: "UFC"
description: "UFC fight night live on the panel: follow the main event, the main card, the whole card or fighters by name, with both fighters' faces, the round and the round clock, and a splash for each result."
sidebar:
  order: 13.8
---

**UFC** shows a UFC fight card in place of the scoreboard: the bout that's on, both fighters' faces with their names in their corner's color, the round and the clock counting down, the weight class, and a gold line for a title fight. The Scoreboard puts it up for you while a fighter you follow is on. It needs no account. With the **UFC** chip on in Live games, it shows every bout while it's on, whoever is in it.

## Turning it on

UFC is a sport you follow, not a page under **Choose what to show**. Follow a fighter in **UFC** on the [device page](/using/device-page-teams/#other-games)'s Teams tab (see [What you follow](#what-you-follow)), or turn on **UFC** under **Leagues** in [Live games](/using/modes/#live-games).

### On the Scoreboard

With a fighter you follow (see [What you follow](#what-you-follow)) and the panel in **Favorite teams**, the Scoreboard puts UFC up by itself, with or without a team picked, for that fighter's bout, from the walkouts to a few minutes after the result, and goes back to the board after it. The panel stays on **Scoreboard** the whole time. **Fight cards** alone doesn't put the page up.

If one of your teams is playing at the same time, the game and the bout take turns on the panel, each for **Switch every** (at least 30 seconds). The panel keeps reading the bout during the game's turns, so the bout's turn shows the round and clock as they are. A switch waits for a celebration, a knockdown or a result splash on the screen to finish, up to 15 seconds.

If your team wins during the bout's turn, the win screen takes the whole screen for its 10 seconds, then the bout comes back. A loss or a tie shows the plain final score for 10 seconds instead, also when the bout was only waiting for the game to end. Any other score is on the board at the game's next turn.

When more than one of F1, Golf and UFC is on, a bout comes first, then a race, then a golf round, also when a longer one is already up. The longer one comes back after it if it's still on.

Picking **Scoreboard** again under **Choose what to show** while the bout is up, from Home Assistant say, brings the bout straight back. A numbered button on the [remote](/using/remote/#during-a-race-a-golf-round-or-a-bout) takes it down, and picking **Scoreboard** this way brings it back.

With **Turn on for the game** on, a panel that is off comes on for it: see [Turn on for the game](/using/brightness-and-clock/#turn-on-for-the-game).

A status line at the bottom of **UFC** on the Teams tab says what the page is doing, like **UFC FIGHT NIGHT: ADESANYA VS KOPYLOV: ADESANYA vs KOPYLOV, round 3, 2:17 left, read 6 s ago**. The age at the end, in seconds, counts up until the next read.

## What you follow

**UFC** on the device page's Teams tab has two settings.

**Fight cards** adds bouts to your fighters' own in Favorite teams. When your fighter's bout is over and one of these starts, it takes the place of the result for the rest of the 3 minutes or so UFC stays up:

- **Main event**: the last fight of the night. This is how a panel starts.
- **Main card**: the main event and the bouts on its part of the card.
- **Whole card**: every bout, from the early prelims on.
- **Off**: only the fighters you follow.

The **UFC** chip in Live games doesn't go by it: with the chip on, every bout shows while it's on, from the first prelim to the main event, whatever **Fight cards** is set to.

**Fighters** are the ones you follow by name. Type three letters or more in **Search fighters** and tap a fighter to follow them; tap again, or press **✕** by their name, to stop. Their bout shows wherever it is on the card, whatever **Fight cards** is set to. You can follow up to 8. Two fighters can have the same name, so the search shows their pictures where ESPN has them. ESPN sends 25 fighters at most, so for a common name like `silva` the search says to type more of the name.

A change shows on the panel right away, and both settings stay through restarts and updates.

## Which bout it shows

With the **UFC** chip on in Live games, the panel goes by every bout on the card. In Favorite teams it goes by the bouts you follow. Out of those it picks one by itself:

- **A bout is on**: that bout, with its round and the round clock.
- **A bout just ended**: its [result splash](#when-a-bout-ends) plays, then the result stays up for about 3 minutes, with how it ended, the round and the time, like **KO R4** and **3:48**, and the loser's name dimmed (after a draw or a no contest, neither name is), unless the next one starts sooner. The last bout of the night stays up for about 15 minutes.
- **Between bouts**: the next one you follow, on its own [Up next screen](#between-bouts) through the walkouts and introductions until the first round starts. With the **UFC** chip on in Live games, that's the next bout on the card, from its walkouts on.

Before the first walkouts, and once the last result has been up a while, the Scoreboard is back.

A canceled bout is skipped. A fighter who isn't named yet shows as **TBA**.

## What's on the board

On a two-panel (128x64) board:

- Along the top, both fighters' last names: the red corner on the left in red, the blue corner on the right in blue. A name too long for its spot drops a **JR.** or **III** first.
- In the middle, the round (**R3**) or what's happening, and under it the round clock.
- At the sides, each fighter's face, with their record under it, like **24-6**. A draw count shows only when a fighter has draws, like **15-10-2**.
- Under the clock, a dot for each scheduled round: white for rounds done, gold for the one on.
- At the bottom, **MAIN EVENT**, **CO-MAIN EVENT** or the part of the card (**MAIN CARD**, **PRELIMS**), and the weight class. A title fight's line is gold, like **FLYWEIGHT TITLE**.

On one 64x64 panel the faces are in the top corners, with the round and its dots between them. Under them are the two names, the clock, and the weight class (**TITLE FIGHT** in gold for a title fight). Records show only on the two-panel board. A long name is cut to fit.

### On a 192x64 screen

Three panels in a row show the two-panel board on the left, with three more bouts from the card beside it: the one before the bout on the board and the two after it, in the order they're fought. At either end of the card it's the nearest three. The list stays up through the Up next screen and the result.

- A bout to come has its two names in their corners' colors, red over blue.
- A finished bout has the winner in white with the round it ended in, like **R3**, and the loser in gray.
- A draw or a no contest has both names in gray with **DRAW** or **NC** beside them. The panel knows that only for bouts it had on the board. Any other bout with no winner shows its round.
- A bout that's on while the board shows another has its round in gold.

A long name is shortened to make room for the round. Canceled bouts are left out.

### On a 256x64 or 128x128 screen

On a [bigger screen](/using/panel-sizes/) the board fills the whole screen, with bigger faces and the round clock in numbers twice the size:

- On the 128x128 square, the faces are in the top corners, with the round and its dots between them. Under each face are the fighter's name and record, then the clock across the middle, then **MAIN EVENT** or the part of the card, and the weight class at the bottom. A longer line like **FINAL R4** or a start time takes the place of **MAIN EVENT**.
- On the 256x64 strip, the faces are at the two ends with the records under them. Between them are the two names, the round, its dots and the clock, and along the bottom the place on the card beside the weight class. A title fight's whole weight class, like **MIDDLEWEIGHT TITLE**, takes the bottom line by itself.

Between bouts, the Up next screen fills the screen the same way: the faces of the next two fighters where the board has them, under **UP NEXT** on the square. On the square the names and records are under the faces, then how far through the card the bout is, the last result and the weight class. On the strip the two names are between the faces, the records under them, and the last result along the bottom.

The flags board fills the screen too: a taller row for each fighter, with the bar in their corner's color, a bigger flag, the name in bigger letters and the record under it. On the square the round, its dots, the clock in numbers twice the size, the place on the card and the weight class are under the two rows. On the strip they are to the right of the rows.

When a bout ends, the result splash keeps both faces up: under them on the square and between them on the strip. A gold bar appears under the winner's face once the word has flashed, and a draw or no contest gets no bar. A knockdown hits harder there: a gold burst with a white-hot center flares behind **KNOCK** and **DOWN** on the square, or **KNOCKDOWN** across the strip, and the whole screen shakes for about a second. Then the burst dims and the word turns gold over the round and the clock until the bout comes back.

A message, like **No fight data right now, trying again**, sits in the middle of the screen.

### When there's no picture of a fighter

The pictures come from ESPN. When it has none of one of the two fighters, or one isn't named yet, the board switches to flags for that bout: a row for each fighter with a bar in their corner's color, their country's flag and their name, and the round and clock underneath, with a bigger clock on the two-panel board. On a 256x64 or 128x128 screen the flags also take the faces' place on Up next and the result splash. The panel keeps asking for a missing picture while the bout is up, and goes back to the faces if it arrives.

When a bout first comes up, the faces can take a few seconds to appear.

## Knockdowns and submission attempts

When ESPN logs a knockdown in the bout on the board, the board flashes gold with **KNOCKDOWN**, both names, the round and the clock (on a 256x64 or 128x128 screen it bursts and shakes instead, as above), then goes back to the bout after about 4 seconds. Each knockdown flashes once. A submission attempt is quieter: **SUB ATTEMPT** takes the weight class's line for about 6 seconds.

One that happened before you turned the page on, or while the panel couldn't reach ESPN for more than about a minute, isn't shown late. One that comes during your team's turn on the panel flashes when the bout is back up, with the round and clock it happened at, if that's within two minutes. A submission attempt then isn't shown. A knockdown that ends the fight can go straight to the result.

## When a bout ends

How the bout ended flashes as one big word for two seconds:

| Word | Color | Result |
| --- | --- | --- |
| **KO** | Red | Knockout or technical knockout, a doctor's stoppage included |
| **SUB** | Yellow | Submission |
| **DEC** | White | Unanimous decision |
| **DEC** | Gray | Majority decision |
| **SPLIT** | Gray | Split decision |
| **DRAW** | Gray | Draw |
| **NO CONTEST** | Gray | No contest |
| **DQ** | Red | Disqualification |

Then the winner's name in gold with how, the round and the time, like **TRIANGLE CHOKE R1 3:23**. A draw or a no contest names both fighters. One 64x64 panel also shows the winner's old and new record when there's room, like **17-2>18-2**. After a decision or a draw, the three judges' scorecards follow, the winner's score first, as soon as ESPN has them.

ESPN sometimes corrects a result in the minutes after a bout. If the winner or the kind of result changes while the bout is still up, the splash plays again with the new one. For the last bout of the night, that goes on for 15 minutes. A corrected round or time just changes on the board.

The splash plays for a bout you follow, or any bout with the **UFC** chip on in Live games, that ends while the Scoreboard is up. If the bout ends during a game's turn, the splash waits and plays when UFC is back on the screen, unless the next bout is under way by then.

## Between bouts

A fight night has long gaps, so when a bout you follow is the next to fight, or any bout with the **UFC** chip on in Live games, the panel shows who is coming out:

- **UP NEXT** on top, with where the bout sits on the card: **MAIN EVENT**, **CO-MAIN EVENT**, **MAIN CARD**, **PRELIMS** or **EARLY PRELIMS**. A title fight says **TITLE FIGHT**.
- Both fighters' faces, and their names in their corner's color, with their records.
- How far through the night it is, like **BOUT 5/14**. It changes to **WALKOUTS** when the fighters walk out and **INTROS** when they're introduced.
- On the bottom line, the last result: the winner, how and the round it ended in, like **LAST: GARRY KO R4**, or **LAST: DRAW R3** and **LAST: NC R1** when nobody won. Until the panel has read how the bout ended it leaves that out, like **LAST: GARRY R4**, and a long name is shortened to make room. Before the night's first bout it's the weight class.

On one 64x64 panel the faces take the room: it shows **UP NEXT** (**NEXT: TITLE** for a title fight), the two faces and names, and the **BOUT 5/14** line. When there's no picture of one of the two fighters, this screen shows no faces or flags, and one panel has room for the records, the place on the card (**CO-MAIN** for the co-main event) and the last result.

## What it can't show

The panel reads ESPN's fight data every 20 seconds while a bout is on and counts the clock down in between, so it runs a little behind the broadcast. A few things to know:

- ESPN moves its round clock only about every 40 seconds, sometimes after two minutes or more. The panel keeps counting down through that, then goes to ESPN's new time when it comes, so the clock can jump a few seconds, or more after a long wait. ESPN doesn't say when the referee stops the clock, so the panel counts on through a stop until ESPN's clock moves again.
- ESPN doesn't give the round clock during the break between rounds, so the board shows **END R2** and **0:00** until the next round starts.
- Sometimes ESPN keeps saying the last round is over after the next one starts, while that round's clock runs. The panel goes by the clock: once it sees the round number go up, or the clock run down between two reads, it shows the round live, like **R2** and **1:47**. If the panel comes on in the middle of a round like that, it shows **END R2** until ESPN's clock moves, which can take up to about 40 seconds.
- After a bout ends, the board shows **FIGHT OVER** until ESPN posts the winner. It says **FINAL** until ESPN posts how the bout ended. After a KO or a submission, ESPN first posts the time left on the round clock and puts in the official time 2 to 4 minutes later, along with how it happened (**Punch**, **Rear Naked Choke**). So for those minutes the board shows **KO R1** with no time, and the splash shows the round alone, then the official time, like **0:58**, once ESPN has it.
- ESPN doesn't say which fighter was knocked down, or who went for the submission, so the board doesn't either.
- On a card of more than 16 bouts, the panel keeps the last 16, so the earliest prelims are left off and the main event is always there.

When the panel's reads have stopped working for about a minute past the next one due, it says **No fight data right now, trying again** in place of the bout and keeps trying, so an old round and clock never stay up looking live. After 40 minutes without a read that works, the Scoreboard goes back to your teams, and the bout comes back with the first one that does. On one 64x64 panel a message that needs four lines moves up to fit the whole of it.

The title fight and the place on the card come from a second read for each bout. If ESPN turns that read away, the panel waits a few minutes before asking again, longer each time it's turned away, while the fighters, the round and the clock keep updating. Until then the board and the Up next screen leave out **CO-MAIN EVENT** or the part of the card, and a title fight shows its weight class without the gold. How a bout ended waits the same way: its board says **FINAL**, and the splash plays only if the result comes while the bout is still up.

With a fighter you follow, or with the **UFC** chip on in Live games, the panel also reads the card while the Scoreboard shows something else, so it knows when a bout is on. A panel that is off reads it only with **Turn on for the game** on and a fighter followed: every half hour, and once a minute from an hour before the card. In a night that turns the screen off it doesn't read it.
