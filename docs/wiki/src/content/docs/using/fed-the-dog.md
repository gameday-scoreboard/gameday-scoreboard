---
title: "Fed the dog"
description: "Did anybody feed the dog? One press of the WiZmote or one tap on a phone, and the panel says so, with the time. Works for a cat, a fish or a pill box too."
sidebar:
  order: 12.4
---

Fed the dog answers the question every house with a pet asks. Whoever feeds the dog presses a button, and the panel shows which meal it was and when. The next person who wonders looks up, or presses the button and reads **ALREADY FED**.

<div class="not-content" style="display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:12px;margin:1rem 0 1.5rem">
<div><img src="/fed-the-dog/fed.png" alt="The panel with a green bar: Biscuit, fed, dinner at 6:00 PM" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>A press: dinner is done</small></div>
<div><img src="/fed-the-dog/already.png" alt="The panel with a red bar: already fed, dinner at 6:00 PM" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>The second press of the evening</small></div>
<div><img src="/fed-the-dog/not-yet.png" alt="The panel with an amber bar: Biscuit, not yet, breakfast at 7:10 AM and dinner not yet" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>Between games: dinner is still owed</small></div>
</div>

It isn't only for dogs. Name it for the cat, the fish or the plants.

## Set it up

On the [device page's](/using/device-page/#fed-the-dog) Home tab, under **Fed the dog**:

1. Tap **Set it up**.
2. Type a **Name**, up to 10 letters.
3. Pick **Meals a day**, 1 to 3.
4. Tap **Save**.

Each meal then has a **Fed** button. Tapped by mistake? It becomes **Undo**.

## From the WiZmote

Under **Remote** on the Device tab, set one of buttons 1 to 4 to **Fed the dog**. A press marks the meal it's time for and shows it on the panel for 8 seconds, over whatever is up. If the panel is off, or the night schedule has it dark, it lights up for the answer and goes dark again.

A press can only say yes. To take one back, tap **Undo** on the device page.

During a game in [Keep score](/using/keep-score/) buttons 1 to 4 keep score, so tap **Fed** on a phone instead: the meal is marked, and the game keeps the screen.

## Which meal a press is for

| Meals a day | The meals |
| --- | --- |
| 1 | One for the whole day |
| 2 | Breakfast until 2 PM, then dinner |
| 3 | Breakfast until 11 AM, lunch until 4 PM, then dinner |

A press up to an hour before the next meal's time counts as that meal, if the last one was at least 3 hours ago. So dinner at 1:15 PM is dinner, and a second press right after breakfast says **ALREADY FED**.

A new day starts at 4 AM, with nothing given yet, so a late dinner after midnight still counts for the day before. Today's meals come back after a power cut.

## Between games

Once it's set up, the panel shows today's meals for a few seconds every 2 minutes [between games](/using/between-games/): a green bar when the meal it's time for was given, amber while it wasn't. To keep it off the board, turn **Fed the dog** off under **Between games** on the Display tab. The buttons work the same.

**Remove** on its card puts it away altogether.

Home Assistant or a script can mark a meal too, say from a sensor on the food bin: see [`/gameday/pet`](/using/local-api/#fed-the-dog-gamedaypet).
