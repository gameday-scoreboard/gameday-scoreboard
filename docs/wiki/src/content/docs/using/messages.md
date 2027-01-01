---
title: "Your own messages"
description: "Put your own words on the panel: a banner over the board for a few seconds, or a message that takes turns with the scoreboard between games."
sidebar:
  order: 12
---

The panel can show your words as well as scores, in two ways:

- **Show a message** puts your words over whatever is on the panel for a few seconds, like a banner, then the board comes back. "Happy birthday, Sam!" or "Pizza's here!"
- **Message between games** stays set. Between games it takes turns with the scoreboard, and it steps aside the moment a game you follow goes live. Tonight's specials, a list of names, a welcome.

Nothing shows until you set a message.

The panel draws letters, numbers, punctuation and accented letters like é and ñ. Emoji are left out. Text takes the biggest size that fits the screen, and a page too long for it rolls up slowly. A banner with a long word goes to smaller letters to keep the word on one line: on a single 64x64 panel, a word of 9 letters or more, counting a comma or an exclamation point after it. One too long for the smallest letters, over 12 on a 64x64 panel and over 25 on a 128x64, wraps onto the next line. A time, a price or a score, like 7:30, $5.50 or 110-98, stays on one line in a banner and on a message card.

## Show a message now

On the device page's Home tab, tap **Show a message** under **Do something now**. Type your words, set **Seconds on screen** (10 unless you change it, up to 600), and press **Show**. **Take down** clears it early. A message too long for the screen rolls up, and stays until its last line has been shown, even when that takes longer than the seconds you set. A banner holds 200 characters, where an accented letter counts as two and a curly quote as three, and emoji are left out. The box counts down the last 50, and **Show** asks you to shorten one that is too long.

A banner covers everything, the clock page included, but it doesn't turn the panel on: if the panel is off, nobody sees it. It is never saved, so a restart clears it.

From Home Assistant, set the panel's **Message** text entity, which shows the banner for 10 seconds (longer when a long text needs it), or call the **show_message** action with the text and the seconds. See [Home Assistant](/using/home-assistant/#messages).

Anything else on your network can show one too, with a web request to the panel:

```
curl -X POST -d "" "http://gameday-2f6a70.local/gameday/action?do=say&text=Pizza%27s%20here&secs=15"
```

Use your panel's own name or address. Leaving `text` empty takes the banner down.

## A message between games

On the device page's Display tab, open **Message between games**, type your message and press **Save**. The Game Day app calls it **Message between games** too on iPhone, and the message card on Android. Each line is its own entry, so a list of specials can go one per line. The card holds 200 characters, counted the same way as a banner, and **Save** asks you to shorten a longer one so its end is never cut off. Emoji, and anything that isn't text, like a stray byte from a file saved in an old encoding, are left out.

:::note[Coming in the next app update]
The Android app calls it **Message between games** too.
:::

**Show it** sets how often the card takes the board between games:

| Show it | What happens |
| --- | --- |
| **Every 2 minutes** (and the other times) | The card takes the board for about 10 seconds, then the scoreboard comes back until the next turn. Starts at every 2 minutes. |
| **Whenever no game is on** | The card holds the board between games, moving to the next page every 10 seconds. Your pictures, the news, the weather and the other cards don't come up while it does, and neither does the page or effect **After the final** is set to. Good for a panel on a wall of names. |

Each turn shows up to four entries. With more than that, the next turn picks up where the last one stopped, and after the last entry it starts again at the top.

The card never covers a live game or a score celebration.

It also waits while a [golf round](/using/golf/#the-golf-page), a [race](/using/f1/), a [bout](/using/ufc/) or [two or four games](/using/games-on-screen/) have the screen, while you're [keeping score](/using/keep-score/), and, with a time picked under **Show it**, while **After the final** has Flights, Weather or the Smart board up. Your list keeps its place: the next turn picks up where the last one stopped.

On **Whenever no game is on**, your message wins over the page picked under [**After the final**](/using/brightness-and-clock/#after-the-final), and the device page says so there. When the message is a list from a web address and the panel hasn't been able to load it, that page shows in place of an empty board. A list that loaded before stays up when a later read fails. The panel tries the list again every 5 minutes, and your message takes over once it loads.

The card makes way for the panel's own trouble line. When three reads from ESPN in a row fail, when the Wi-Fi wants a sign-in, or when the panel has no internet, the board says so in place of your message, on **Whenever no game is on** too. Your message comes back by itself once the trouble clears: right away on **Whenever no game is on**, at its next turn otherwise. See [Panel messages](/help/panel-messages/) for what each line means.

**Clear** empties the text and the address, and the card stops.

**Show between games** at the top of **Message between games** turns the card's turns off and on without clearing it, so your text or list is there when you turn it back on. While it's on, the **What takes turns** list on the [device page](/using/device-page-display/#what-takes-turns) names it under **Also taking turns**.

### A list from a web address

For a long list, like every member of a club, put a plain text file somewhere the panel can read it and give the card its address under **Or a list from a web address**. The file has one entry per line: names, specials, anything. Blank lines are skipped, and a line longer than 64 characters is cut.

The address starts with `http://` or `https://`, and has no spaces, accented letters or curly quotes (the device page says so when it does; copying it from the browser's address bar gives a form the panel takes). A file on a computer at home works over `http://`, and so does a file on the web, like a "raw" link to a GitHub Gist or a shared text file. An `https://` address needs a certificate from a public authority, as web hosts have; a home server with its own certificate can't be read, and the device page says "The panel couldn't reach that address".

Use the link to the file itself, not a page that shows it. Share links often open a web page with the file inside: on GitHub, press **Raw** and copy that address. An address that opens nothing but your lines of text in a browser is the right one. When the address opens a web page instead, none of that page goes on the panel, and the device page says "That address opens a web page, not a text file."

The panel never holds the whole list. It reads 100 entries at a time and fetches the next 100 when it gets to them, so the list can be as long as you like, up to about 128 KB of text (several thousand names). It reads the file again from the top every so often, so a name you add shows up the same day.

The address can be up to 160 characters, and it saves together with a message that fills its box. When there is an address, the card shows the list, not the text box. Under the address, the device page says how the last read went: how many entries the list has, or that the address couldn't be reached or opened a web page and the panel will try again in a few minutes. Until a read works, the card keeps showing the entries it has, so a guest Wi-Fi's sign-in page or a website's error page doesn't replace your list.

The panel reads the file from your network like any other device, with no password. Don't point it at anything private.

When the list address opens a web page, like a share link in place of the file's own link, the iPhone app says so under the address, as the device page does: "That address opens a web page, not a text file."

:::note[Coming in the next app update]
The Android app says so under the address too. Until then it says the panel couldn't reach that address, and the fix is the same: use the link to the file itself.
:::
