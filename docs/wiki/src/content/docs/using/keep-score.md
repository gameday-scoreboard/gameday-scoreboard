---
title: "Keep score"
description: "Turn the panel into the scoreboard for your own game: cornhole, ping-pong, pickleball, a backyard football game. Keep score from a phone or the WiZmote remote."
sidebar:
  order: 12.2
---

Keep score turns the panel into the scoreboard for a game of your own: cornhole in the yard, ping-pong in the garage, a kids' basketball game in the driveway. Two sides, each with a name and a color, numbers you can read from across the yard, and confetti for the winner. Your teams' scores come back when you're done.

<div class="not-content" style="display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:12px;margin:1rem 0 1.5rem">
<div><img src="/keep-score/cornhole.png" alt="The panel showing Dad 13, Uncle Ray 9 and round 4 of a cornhole game" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>Cornhole, with this round's points in the corners</small></div>
<div><img src="/keep-score/ping-pong.png" alt="The panel showing Sam 10, Alex 8 in a game of ping-pong to 11" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>Ping-pong, with a dot for the serve</small></div>
<div><img src="/keep-score/win.png" alt="The panel showing Sam wins, 11 to 8, over confetti" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>The win</small></div>
</div>

You can run it two ways, and both at once: from the [device page](/using/device-page/#keep-score) on any phone, or with a [WiZmote](/using/remote/). Two phones and the remote all change the same score, and two people tapping **End round** at the same moment end one round. It isn't in the Game Day app.

## Start a game

On the device page's Home tab, under **Keep score**:

1. Tap **Set up a game**, then the game. It fills in that game's own rules.
2. Change **Play to**, **Win by 2** or **Clock, in minutes** if you play it another way. 0 is no end, or no clock.
3. Type a name for each side, up to 10 letters, and tap its color. The panel remembers them for next time.
4. Tap **Start the game**.

If the panel is off, or the night schedule has it dark, starting a game lights it, and the night schedule waits until you're done. Started with the remote, the panel stays on for the rest of the night, as after any press of it.

| Game | Play to | How it scores |
| --- | --- | --- |
| **Just keep score** | No end | A point at a time, or 2, 3 and 6 from the phone. For anything. |
| **Cornhole** | 21 | In rounds, and only the difference counts. See [below](#cornhole-and-horseshoes). |
| **Ping-pong** | 11, win by 2 | A dot shows who serves. It changes every 2 points, and every point from 10-10. |
| **Pickleball** | 11, win by 2 | Only the serving side scores, so add a point when it wins the rally. The panel doesn't track the serve. |
| **Horseshoes** | 21 | In rounds, like cornhole. |
| **Volleyball** | 25, win by 2 | A point on every serve. |
| **Basketball to 21** | 21 | 1, 2 or 3 at a time from the phone. |
| **Timed game** | The clock, 10 minutes | Most points when the clock runs out wins. A tie plays on, and the next point wins. |

## Cornhole and horseshoes

Put in each side's points as the bags land: 1 for a bag on the board, 3 for one in the hole. They show in the corners of the screen, not in the score yet. Then end the round, and only the difference counts: 5 points against 3 is 2 for the side with 5. The first to 21 when a round ends wins, and going past 21 is fine.

Horseshoes works the same way, with 1 for the closest shoe and 3 for a ringer.

Ended a round too soon? **Take round 3 back** on the phone puts its points in the corners again, until somebody scores in the next one. After a win, **3** or **4** on the remote does the same.

## From a phone

While a game is on, **Keep score** moves to the top of Home, with a big button for each kind of point on each side, and **−1** to take one back. **End round** says what the round will add before you tap it. **Start the clock** adds a clock to any game. **Switch sides** swaps left and right with everything they have, for when you change ends.

After a win the panel plays its confetti, or whatever **Celebrations** is set to, then keeps the final score up. A small gold square marks each game a side has won. **Next game** clears the points and keeps the games, and the other side serves first. If the last point was wrong, **−1** takes it back and the game goes on. In cornhole and horseshoes the whole last round comes back.

**End Keep score** goes back to what the panel was showing.

## From the WiZmote

The remote's buttons already do other things, so Keep score gets one of the four numbered buttons, the one you pick: on the device page's Device tab, under **Remote**, set a button to **Keep score**. Press it to start a new game, of the kind you last played, with the same names.

For the first few seconds the screen shows what each button does. Until the game ends:

| Button | What it does |
| --- | --- |
| **1** and **2** | A point for the left side, a point for the right side. |
| **3** and **4** | Take a point back from the left, from the right. Before the first point in ping-pong, they pick which side serves first. |
| **NIGHT** | Ends the round in cornhole and horseshoes. In any other game, starts and stops the clock. |
| **OFF** | Asks **END THE GAME?** Press **OFF** again within 5 seconds to end it. Any other button keeps playing. |
| **ON**, brighter, dimmer | The same as always. |

After a win, **1** or **2** starts the next game, and **3** or **4** takes the last point or round back. When the game is over, every button goes back to what you set it to.

## Good to know

- A game stays on until you end it. If nobody touches it for 3 hours, or for 10 minutes after a win, the panel goes back to what it was showing.
- If the Wi-Fi drops, the game and its clock stay on the screen, and phones can score again once the panel is back on it.
- The score survives a power cut, once it has stood for about 4 seconds. The clock comes back stopped, less than a minute from where it was.
- Your teams' games don't take the panel over while you keep score, and the panel doesn't install an update.
- It works on every [panel size](/using/panel-sizes/), and with no internet: the phone only has to be on the same Wi-Fi as the panel.
- Scripts can keep score too. See [Local API](/using/local-api/#keep-score-gamedaykeep).
