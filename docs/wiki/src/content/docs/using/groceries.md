---
title: "Grocery list"
description: "A shared grocery list on the panel. Anybody at home types what's missing on their phone, and the panel shows what's still to buy between games."
sidebar:
  order: 12.35
---

The grocery list is the notepad on the fridge, where everybody can read it. Anybody on your Wi-Fi types what's missing on their phone, and the panel shows what's still to buy between games.

<div class="not-content" style="display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:12px;margin:1rem 0 1.5rem">
<div><img src="/groceries/list.png" alt="The panel with a blue bar, Groceries, 7 left, and Milk, Eggs, Bananas and Dog food, with 3 more" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>Four at a time</small></div>
<div><img src="/groceries/crossed-off.png" alt="The panel with two things left, and Milk and Eggs crossed off" width="512" height="256" style="width:100%;height:auto;border-radius:6px"><small>Crossed off ones go last</small></div>
</div>

It isn't only for groceries. Under **Name**, call it Costco, Chores or Packing.

## Add to it

On the [device page's](/using/device-page/#grocery-list) Home tab, under **Grocery list**, type an item and tap **Add**. Put commas between several: `milk, eggs, dog food`. The list holds 40 items of up to 20 letters.

Something already on the list isn't added twice. If it was crossed off, typing it again brings it back.

Tick an item when it's bought. It moves to the end, crossed off, until **Clear crossed off** takes those away.

## Take it to the store

The device page only opens on your own Wi-Fi, so the list needs a ride. **Text it** opens a text message with everything that's left, one item a line. Send it to yourself, or to whoever is at the store.

## On the panel

While there's something to buy, the list takes a turn of 10 seconds every 3 minutes [between games](/using/between-games/). A 64x64 panel shows five items at a time, 128x64 four, 192x64 and 256x64 eight in two columns, and 128x128 six. A longer list turns its page every 5 seconds, and the next turn goes on where the last one stopped. A name too long for its row gets smaller letters, and is cut where those don't fit either.

To see it right away, tap **Show on the panel**, or set a [WiZmote](/using/remote/) button to **Grocery list** under **Remote** on the Device tab. Press it again for the next page. A panel that's off lights up for it and goes dark again.

A game in [Keep score](/using/keep-score/) and a running [timer](/using/timers/) keep the screen. To keep the list off the board, turn **Grocery list** off under **Between games** on the Display tab.

The list stays on the panel, through power cuts too, and nowhere else.

## From Home Assistant

If your list already lives in Home Assistant, it can send it to the panel with `do=set`: see [`/gameday/groceries`](/using/local-api/#grocery-list-gamedaygroceries). Something crossed off on the panel's page isn't sent back.
