# Changelog

Each release has a section here. The release workflow copies the section for
the tagged version into the GitHub release and into the firmware manifest, so
the device page shows it when an update is available. A tag without a
matching section fails the build.

Format: `## vX.Y.Z` heading, one plain summary line, then the changes
grouped under `### ⚠️ Heads up` (anything an owner has to do or notice),
`### ✨ New` and `### 🐛 Fixes`, leaving out a group with nothing in it. One
short line per change, written for the person who owns the panel, not for
the code, starting with an emoji that fits it. Name a setting or screen by
its label on the device page or in the docs, never by a Home Assistant or
code name. A change no owner would see (factory test screens, internals)
gets no line. The detail goes on the docs page that describes it, not here.

A change merged since the last release has its line in a file of its own in
`changelog/` (`changelog/README.md` has the format), so pull requests don't
clash here. Don't add lines under `## Unreleased`; any that are there still
count. The release prep (scripts/promote.py) moves them all under the new
version's heading. A released section stays as it shipped: a change to
something it describes is a new line in `changelog/`.

The site renders this file to install.gameday-scoreboard.com/changelog, newest first,
with a one-line summary for each release: the plain line under the heading
(older releases without one use the first sentence of the first bullet);
that line is also the update summary on the device page, so keep it under
240 characters. Panels link to their release's section there. Neither
the site nor the docs' What's new page shows unreleased changes.

A release that fixes something broken for owners (scores gone after an ESPN
change, a panel that won't start) starts its summary line with
`Important:`. Panels read that word from the update summary: their ticker
says "Important update ready" instead of "Update ready", and the app is told
through `update_important` in the panel's state.

## v2027.1.0

The device page is new, with a live picture of your panel. Add your own pictures and GIFs, put your screens in a list, keep score of your own games, see up to four live games and link your scoreboards. Some things changed: read Heads up.

### ⚠️ Heads up

- 🏡 In Home Assistant? Update it to 2026.9 or newer before this update. An older one removes the panel's entities and adds them again, and helpers built on them delete themselves
- 🔒 A panel that lost its Wi-Fi now asks you to press its top button before the Game Day app can give it a new network, so nobody nearby can take it over during an outage. Setting up a new panel needs no press
- 🔑 On a panel that lost its Wi-Fi, the **Game Day** hotspot now asks for a password, a new one each time, shown on the panel's screen after a press of the top button. The hotspot stays open on a new panel and after **Reset Wi-Fi**
- 🏈 With **Flights** or **Weather** picked under **Choose what to show**, your own team's game now takes the panel near its start and hands it back after the final. Turn off **Games take over**, under **Before and after a game** on the Teams tab, to keep the page up
- 🏁 **F1**, **Golf** and **UFC** are no longer pages under **Choose what to show**: they're sports you follow, set up on the Teams tab, and the Scoreboard puts them up while they're on. A panel left on one comes back on the Scoreboard, and a Home Assistant automation that sets **Select Page** to one of them needs changing
- 📜 **Score ticker** is gone from **Choose what to show**. A panel left on it comes back on the Scoreboard. **Other games' scores** in the **Line at the bottom** still runs the day's other games under the board
- 🔌 A Waveshare panel without a **Pictures** tab adds the picture storage by itself about a minute after this update, once its screen is on, and restarts once or twice. Keep it plugged in while the screen says so. Your settings stay
- 💾 A Waveshare board installed over USB gets a new flash layout with an 11.5 MB storage area for pictures and other files. One that updates over Wi-Fi gets the same area by itself, about a minute after the update
- ✈️ **Flights** shows the plane highest in your sky, the easiest to spot, and one about to pass overhead goes first, so **Facing** is gone. **Out the window** says where to look, like **Look up 52° NE**
- 🗂️ The device page's **Customize** tab is gone. Its settings are on **Teams**, **Display** and **Device** now, the banner is **Show a message** on **Home**, and **Find a setting** knows the old names too
- 🌙 **Night schedule** on **Go dark** says **Good night** and when the panel comes back on, then really turns its light off, so **Panel on** and Home Assistant show it. It now stays off all night, where a live game of your team kept the panel on or turned it on: press the top button or **Turn on for tonight** to see a late game. Turning that light on from Home Assistant at night now keeps the panel on until the next night, so check any automation that does
- 🛡️ Websites open in your browser can't reach the panel anymore. If you open it at a name from your router with a dot in it, like `scoreboard.lan`, use its IP address or its `gameday-xxxxxx.local` name instead. One-word names like `scoreboard` still work

### ✨ New

- 📱 The device page is new: **Home** opens on a live picture of your panel, and tapping a team, the clock or the bottom line opens its settings. Everything else is in short lists on **Teams**, **Display** and **Device**, with **Find a setting** to search them
- 🏓 **Keep score** on the Home tab turns the panel into the scoreboard for your own game: cornhole, ping-pong, pickleball, horseshoes, volleyball, basketball or anything with two sides. Tap a side when it scores, or in cornhole tap where each bag landed, from any phone or a WiZmote button set to **Keep score**
- 🔏 A panel that hasn't been updated in years keeps showing scores, logos and the forecast when it can no longer verify where they come from, and the device page says so. It never installs an update or sets its clock from a server it can't verify
- 🏠 More than one panel? The device page lists them all: tap the button beside the panel's name to see each one's live screen, open its page, copy its address or turn it on and off, or all of them at once
- 🏈 **Games at once** on the Display tab puts **Two games** or **Four games** on the panel together while more than one is on: your favorites first, then the closest ones. Pick a **Look**: **Hot seat**, one big game that changes with the action, **Color wall** or **Every field**. On 128x64, 256x64 and 128x128. A favorite's win takes the whole screen for 10 seconds, then the games come back
- 🤝 Two or more panels on the same Wi-Fi can work together with **Link scoreboards**: the device page offers it once it finds the second one, and turns it on at all of them. They split the live games so no two show the same one, and a touchdown, home run, goal or win of a favorite runs from one to the next while a rival's panel goes gray
- ⛳ **Golf** page's leaderboard on a 64x64 or 128x64 panel puts the leader on a strip of course with a pin flag, with second and third racing to the pin under it, and a new leader rolls up into the strip
- 📺 Scores showing up before your TV? **Sync with my TV** holds the game on the board back by up to 90 seconds to match. Tap **My TV just showed it** on the device page's **Teams** tab, or press it in Home Assistant, right after any play on your TV and the panel finds the delay by itself. If it went by the wrong play, **Wrong play?** lists the last ones to pick from
- 🔎 **Add a team** starts with a list of sports: tap one for its leagues, then a league for its teams. Once you have teams, you get their leagues as tabs, and **More leagues** has the rest by sport. **Live games**, setup and a playlist's **Sports** go by sport too, and **On now** starts with the leagues you follow
- 🌈 In **Effects**, **Colored Bursts** and **Rotozoomer** fill a 128x64 display, **Plasma Ball** is redrawn and runs faster there, and **Metaballs**, **Polar Lights**, **Sun Radiation** and **Crazy Bees** are drawn to fit the display's size. The circles in **Blobs** are rounder
- 🛜 A panel that lost its Wi-Fi says whether it **Can't find** or **Can't join** your network and walks you through the fix on its screen one step at a time, in the same words as the app. About 20 seconds after a press of the top button, a 128x64 panel shows a QR code that joins your phone to its hotspot in one scan, where the hotspot used to take a minute and a half to come up
- ⏪ Turn the panel on in the middle of a football game and it can play the scores you missed, one by one, before it goes back to the live board. Turn on **Play the scores you missed** under **What did I miss?** on the Display tab: it's off to start
- 🛜 On a panel that lost its Wi-Fi, the **Game Day** hotspot's page asks only for that network's password and says why it's off. It stays open until the panel is **Back on** your network, or asks again if it **Couldn't join**
- 🌤️ In the US, the Weather card's and Weather page's highs, lows and skies for each day, and the forecast for kickoff when ESPN has none, now come from the National Weather Service. Open-Meteo fills in if it doesn't answer, and still has every other country
- 🔑 **Weather from**, under **Weather** on the Display tab, can be **Pirate Weather** or **Tomorrow.io**, with a key from a free account of your own. If it stops answering, the usual weather fills in and the page says why
- 📈 At halftime and the final, football and basketball games take turns with a chart of the whole game's win chance, so a comeback is one picture. **Win chance** turns it off
- 📐 **Panel size** on the device page offers **256x64** and **128x128** for a panel you built, with **Layout** (**One game, full screen** or **Game + other scores**), and **Serpentine** on 128x128 for a bottom panel mounted upside down
- 🏁 **F1**, **Golf** and **UFC** come up on the Scoreboard by themselves while they're on: in **Favorite teams** for the driver, golfer or fighter you follow, and in **Live games** with their new chips beside the leagues. When more than one is on, a bout goes first, then a race, then a golf round. They take turns with a live game, each turn showing the race or the bout as it is now, and **Turn on for the game** turns the panel on for the ones you follow, with no team needed. If your team's game ends during their turn, the win, or the final score after a loss, takes the screen for 10 seconds. On a dimmed night, the ones you follow keep the panel at its normal brightness until they're over (for golf, on the PGA Tour only)
- 🛩️ **Flights**: a military plane, or a notable one like an A380 or a B-52, takes the page first with a **RARE PLANE** banner for 20 seconds. **Rare planes** and **Which planes** are under **Flights** on the Display tab. Set **Rare planes** to **Take the panel** and one near home shows for those 20 seconds over any screen, never during your teams' games, and not in **Live games** while you have a favorite team
- 📍 A panel with no town finds it by itself and asks **Is this your town?** when you pick **Weather** or **Flights** under **Choose what to show**
- 🏠 **Home** on the device page: while the panel shows Weather, Flights or any screen other than the Scoreboard, the choice of **Favorite teams** or **Live games** folds into one line with **Back to scores**
- 🔁 **Showing** on the Home tab is now **Choose what to show**, one list of your screens and pictures: set the order and how long each stays up, and the panel goes round them. Tap one's picture to keep it up until you press play. Your team's game still takes over, and the list goes on after the final
- 🛰️ **Flights**: with no plane nearby, the panel looks out to 50 miles and shows the nearest one, or the weather or the clock (**When the sky is empty**)
- 🛰️ **Flights** shows the Space Station while it passes over your home, with where to look and whether you can see it (**Show the Space Station passing over**, on to start)
- 🏁 **F1**: **Look** on the F1 card picks what a 256x64 or 128x128 screen shows during a race or sprint: the big track and the timing tower taking turns, or either one all race
- ⛳ **Golf** page's leaderboard on a 64x64 or 128x64 panel races the top three in three tall lanes, with each name beside its lane and the score in big type
- ⛳ **Golf leaderboard** between games puts the leader on a strip of course with a pin flag on their hole, and shows each change since its last turn as it happens, with the golfers you follow taking turns in the third row
- ⛳ **Golf** page on a 256x64 or 128x128 screen: the leaderboard, **How they got here**, **Movers today**, **Your golfer**, the **Course map**, the **Hole cam** and the short films fill the whole screen, in bigger letters, with the scorecard's and the course map's 18 holes in one row on the strip
- 🥊 **UFC** board on a 256x64 or 128x128 screen: bigger faces and a round clock twice the size fill the whole screen, with the names, records, round, place on the card and weight class around them. Up next, the flags board and the result splash fill it too, and a knockdown bursts gold behind the word and shakes the screen
- 📐 **Panel size** on the device page and setup's **Which panels does it drive?** offer **192x64**, for three 64x64 panels in a row: the game with two more scores or the time and date beside it, and Weather, Flights, Golf, F1 and **UFC** use the third panel for more of their page
- ✈️ **Flights**: a fifth **Look**, **The trip**, draws the plane's route as a line with the plane moving along it, and where it is in its flight, like **Climbing out of DFW** or **Landing at DAL in 6 min**. **Take turns** includes it when the plane's route is known
- 🖼️ **Pictures** tab on a Waveshare board with a storage area: a library of up to 200 of your GIFs and pictures, up to 1 MB each, that take turns between games. Add a video clip and the device page makes it a GIF for the panel. Tap one to rename it or **Show now**, and **Select** deletes several at once, or all of them. A factory reset erases them, so keep your own copies
- 🗓️ Each picture on the **Pictures** tab has **When it plays**: **Between games**, **Game day morning** before a favorite's game, or **On a date** to have every turn that day each year, like a birthday GIF. The tile says when it plays, and **When they play** under the tiles lists them all
- 🌤️ **Weather** page, sky look: the temperature, what it feels like and the words start on one edge, a few pixels in from the side, and the next hours turn shows one hour in bigger letters, a later one each time round (2, 4, then 6 hours out)
- 🕰️ The **Clock** fills every screen size, and starts as the time in the sky over a ballpark, with the sun, the moon and the date. **Clock settings**, under **Choose what to show**, has a **Look** to pick: **Ballpark sky** (the one it starts on), **Digital**, **Nixie tubes**, **Wall clock**, **Night dial**, **Flip cards** or **Old scoreboard**. Turn off Digital's **Show date** and the numbers fill the screen
- 📡 When scores or the weather stop, the panel, its page and the ticker say why: **Can't get online** when your internet is out, **Waiting on ESPN** or **Waiting on the forecast** when those aren't answering
- 🧪 With **Follow beta** on, the device page says what's new in each beta and what to try, once per update
- 🏆 When your team wins the College Football Playoff title game or the Super Bowl, a **Champions** card shows between games for two days, with the final score and every playoff win on the way. A panel playing **Bowl season** or **NFL playoffs** shows it too
- 🖼️ Waveshare panels updated over Wi-Fi get the **Pictures** tab, with room for a whole library of pictures and GIFs instead of 4
- 🔖 Open the device page at an address you pick, like `scoreboard.local`: type a name under **Your own address**, under **Name and address** on the Device tab. The address the panel came with still works, and the Game Day app keeps using it
- 🪧 **Posters**, a new **Look** for the Weather page: the UV index, wind gusts, when storms start, today's rain, snow, the moon and more take turns, each as big as fits over a moving picture. Pick it under **Weather** on the Display tab
- ⛳ On a 128x128 or 256x64 screen, the **Golf** page's leaderboard looks like the one on a golf broadcast: a table with the round, each golfer's place, flag, holes played and total, and a tall gold row for whoever leads alone
- 🎬 Pick an upright video for the **Pictures** tab on a wide panel, and the **Video clip** sheet says a video taken sideways fits better. You can still add it

### 🐛 Fixes

- 🏀 Small colleges on a bigger school's schedule, like Justice at Grand Canyon, now show their logo. Many left an empty space, or froze the panel for most of a second, because ESPN sent the picture at full size
- 🌙 Last night's late games are in the final scores the next morning, after a night with the screen off. A postponed game leaves **Later today**, and a tournament no longer mixes in other games from your teams' leagues
- 📶 When your Wi-Fi is out for up to about a minute, as when a router restarts quickly, the panel rejoins without restarting itself. A longer outage still gets one restart, 90 seconds in, but never while your phone is connected to fix its Wi-Fi, or in the 3 minutes after you press the top button
- 📱 A panel no longer restarts itself now and then as its Wi-Fi comes back while the Game Day app is connected over Bluetooth
- 🖼️ Uploading a PNG while the panel loads a team logo or another PNG no longer leaves specks of the wrong color in it
- 🕐 In Indianapolis, Louisville and some smaller US places, opening the device page now sets the panel to your timezone. It used to say your zone wasn't in the list and leave the panel on US Central, an hour off for most
- 🍁 British Columbia, Alberta and Manitoba stopped changing their clocks this year, which left a panel there an hour slow all winter. Each has its own **Timezone** now, and a panel that follows your browser picks it up when you open the device page
- ⛈️ When it's storming or raining, the weather says so: the temperature and sky now come from the weather station nearest your town instead of a forecast
- 🔌 With **Favorites take over** on, a panel back from a power cut during your favorite's game is locked on it again right away, and with **Stay with the higher team** it moves to a higher favorite's game when that starts. Until its next look for a game, up to 30 minutes, it used to miss that start and celebrate the other team's scores as big as yours
- 🏆 With **Favorites take over** on, Live games shows your team's final and its win before it moves on, where a game that ended between two looks at ESPN was left just before its final
- 📆 When ESPN drops a game, as with one put back under a new number, the panel looks up your team again right away. It used to stay on that game until you tapped **Refresh**, and could miss your other favorites' games
- 📡 In **Favorite teams** with no game near, a failed look at your team's next game is tried again within 15 minutes. It could wait six hours, and leave **no update for** on the ticker though ESPN was answering again
- 📶 If the setup page doesn't open by itself on the panel's **Game Day** hotspot, type `192.168.4.1` in the browser: it opens the Wi-Fi setup page on every panel. On one that was set up before, it used to open the device page
- 🐌 On Wi-Fi that takes more than 30 seconds to let the panel in, a brand new panel now finishes setup from the app a few seconds after it says **Can't join**. It used to stay in setup, however often you tried
- 🔎 Typing a team without its period, accent or apostrophe on the device page finds it, like `st louis`, `hawaii` or `san jose state`. It used to say **No team matches**
- 💡 **Reset Wi-Fi** and **Factory reset** from the app, the device page or Home Assistant always bring the setup screen up lit. With **After the final** on **Turn off**, the panel could come back dark, or go dark partway through setup
- 🔤 On a single 64x64 panel, a banner like **NCAA volleyball is over** keeps each word on one line, in smaller letters when it has to. It used to break a long word in two
- 📜 With **Score banner** and **Jump to the action** both off, the ticker keeps up with the other games while two of your favorites play at once. Their scores used to go old and drop off
- 📥 After your teams' games, two or more finals taking turns no longer have the panel download each game's stats again on every turn, several hundred times an hour. Each is read once
- 🕢 A time, a price or a score in a banner, a message card or a news headline stays on one line. **Trivia night 7:30** used to show **7:** on one line and **30** on the next
- 🤼 When two of your favorites play each other, the teams keep their places on the board for the whole game, and each score and the final are celebrated once. They used to swap sides every **Switch every** and celebrate again
- 🏒 **Hockey**: a long record like 12-10-2 no longer touches **End of 2nd** between periods, a men's college team's record stays a record on its final and coming-up cards, where it could turn into NHL points, and goals that arrive together each get their own line and score in the final's goal list
- 🏆 Back in **Favorite teams** after a while in **Live games** or on a playlist, the panel no longer celebrates a favorite's win from hours or days ago, or sends it to Home Assistant as a new event
- 📶 On a new panel's **Game Day** hotspot, **Save** now ends on the page with the big **Open my scoreboard** button, as it already did on a panel that was set up before
- 🐢 On a very slow connection, a read from ESPN or for a card that can't finish in time stops and is tried again, where it could run on into the next read and restart the panel, mix two reads on the board, or stop every read for minutes
- ⭐ On the device page, a tap on your favorites, playlists or Live games leagues changes only that one thing. It could undo what someone had just changed on another phone or, on slow Wi-Fi, replace the whole list with the new one
- 📋 On the device page, moving a playlist, playing an effect playlist, and moving or removing one of its effects always goes for the one you tapped. With a box on that card still open, or after a change on another phone, it could move, start or remove a different one
- 📋 When ESPN sends an error in place of the day's games, the panel tries again within minutes. It used to take it as a day with no games, and in **Live games** could wait three hours to look again
- 🏷️ A panel nickname typed with two spaces in a row no longer freezes the device page. It is saved with one
- 💬 On the device page, a long message, shown now or between games, no longer loses its end when it has accents or curly quotes while the page says it saved. The box counts what is left and says when the text is too long for the panel
- ⌨️ Text typed on the device page and not saved yet, like a message or the webhook address, stays in its box when another phone saves something else there. It used to be replaced
- 📶 While ESPN isn't answering, Favorite teams keeps the weather, the kickoff forecast, the ticker's other scores, Flights and F1 and UFC updating, Live games' recent finals no longer hold up the check for a game that kicked off, and a town lookup cut off on a bad connection no longer says **Town not found**
- ↩️ On the device page, **Night brightness** (in setup too), the night **Starts at** and **Ends at** times, the date countdown's **Day**, a playlist's **Plays on** hours and **Only today's games**, an effect playlist's settings and a remote button go back to what the panel has when a change doesn't get through, and a team, golfer or fighter is called added or followed, a team put on a remote button is called on it, and this browser's time zone is called set, only once the panel has it. A time zone that doesn't get through is sent again a few seconds later
- 📐 A **Panel size** change the panel couldn't save leaves it at the size it had, after a restart or a power cut too, where it could restart half dark or at its first size
- 🕰️ Put back on the Scoreboard after more than three weeks on a page like the **Clock**, the panel reads your games right away. One that had restarted on that page could go up to 25 days without reading any
- 🖼️ On a 256x64 or 128x128 screen your picture takes the whole screen, on black, where it showed as a band in the middle with the scoreboard still around it
- 🎉 On a 128x128 screen a celebration fills the whole screen, with confetti top to bottom and bigger words, where it played in the top half and the card's bottom rows showed under the confetti
- 📡 A panel still joined to Wi-Fi that carries nothing, like a mesh point that lost its link to the router, leaves the network and joins it again by itself after half an hour, where it could stay on **Can't reach ESPN** until it was unplugged
- 🖼️ Adding a picture while the panel loses power or Wi-Fi now ends with a message instead of **Sending...** for good, and a file name with an emoji in it always goes through
- 🔐 The panel now knows the newest certificates behind ESPN's scores and logos, the forecast and its own updates. Without them, updates could one day stop, and no update can fix that
- 🏁 **F1**: a lapped car no longer shows one lap too many just after the leader starts a new lap, so a **+2L** never sits above a **+1L**
- 🥊 **UFC**: a round ESPN still calls over while it's being fought shows live with its clock running, where the board showed **END R2** for the whole round
- ⏰ In **Favorite teams**, a game with no start time yet, like game two of a doubleheader, takes the panel within 15 minutes of its start, and a game moved to an earlier time is seen within the hour. Either could be missed for up to six hours
- 🥊 **UFC**: the round clock keeps counting down while ESPN repeats the same time, where it jumped back up and counted the same seconds again, about 7 times a round
- 🥊 **UFC**: after a KO or a submission the board leaves the time out until ESPN posts the official one, a few minutes later, where it showed the time left on the round clock as the time the bout ended (**KO R1 4:04** for a 0:58 knockout)
- ⏱️ On the device page, **After the final** shows a time set from the app or a backup that its list doesn't offer, like **4 min**, where the box was blank
- ⏳ On the device page, a tap the panel takes and never answers, as when it loses power, says **Device did not respond** after 8 seconds and goes back, where the switch could stay as tapped and later changes were held for good. A banner, the FCC information and a test event say they happened only once the panel answers
- 👆 On the device page, a tap on **Favorite teams** from **Live games** reaches the panel when it's showing your team's next games, and so do the switches and dropdowns after it, where the panel stayed on Live games and later changes were shown but never sent until a reload
- 📋 Renaming the playlist you picked during another playlist's **Plays on** hours keeps it on, where the scheduled playlist came back within a minute
- 🌧️ With **Stay with the higher team**, a favorite's game whose start is delayed no longer holds the panel on its countdown while another favorite's game is on. It gets the panel back when it starts
- 📋 A playlist's **Plays on** hours still start, and still end on what played before, when the power goes out right as they switch, where the panel could skip that night's hours or stay on the playlist every night after
- 🌙 **Night schedule** in **Favorite teams**: on a dimmed night, picking the clock or another page during a favorite's late game keeps the panel bright until the final, where it dimmed at once
- 📋 On the device page, a playlist change made right after moving or removing a favorite keeps the playlist's teams, where it could save the team that moved into another's place
- 🏈 The **Schedule** card shows a team's bowl, College Football Playoff or playoff game once its regular season is over, where it showed nothing until ESPN moved the team's whole schedule to the postseason
- 🕑 **Weather** page the evening before the clocks change: the next hours, **Rain after**, the day ahead's hours and the next sunrise follow the clock past 2 AM, where they were an hour off until the next read, and the night they spring forward shows no **2AM --** column for the hour the clock skips
- ⏲️ On the device page, **Weather**'s "tries again in" after a failed read counts down while the page is open, where it stayed at the minutes it first showed until something else on the panel changed
- ↩️ A touchdown, run or goal taken back on review no longer stays in the scoring plays on the halftime and final ticker, and a field goal right after it is no longer left out
- 🌅 **Weather** page on a single 64x64 panel: a sunrise from 10 AM on, as in Alaska in winter, reads **Rise 10:15** and fits the line, where **Sunrise 10:15** was a letter too long for it
- ⏱️ Between overtimes the clock row reads **End 2OT**, **End 3OT** and so on, where ESPN's "End of 2nd OT" ran past both edges of a 128-wide board and lost a letter on a 64x64 panel
- 📶 A network name typed wrong on the panel's hotspot page, while your router is down or in setup after **Reset Wi-Fi**, is no longer saved when the panel restarts before joining it. It's tried for a minute, then left off **Wi-Fi networks**, where it was tried first at every start and pushed the bottom network off a full list
- ✈️ **Flights**, **Out the window** on a 192x64 screen: a long airline name, like **Air Wisconsin**, is left out where it would run into the route, where the two were drawn over each other
- 📍 **Flights**: a new town says **Looking for planes** and reads the sky there right away, where the page could say **No planes within 10 mi** for up to a minute before it had looked
- 📡 **ADS-B receiver** takes the address of a map that ends in its page file, like `http://192.168.1.50/dump1090/gmap.html`, where the panel quietly read adsb.lol instead
- 📶 **Wi-Fi networks**: switching to a saved network that doesn't answer goes back to the network the panel was on within the minute the page promises, where with other saved networks out of range the panel restarted instead
- 🏈 In a college football game's third overtime, the final's ticker calls a two-point play a **2-pt play**. It used to call it a safety
- 📶 A wrong name or password from the app, after you've forgotten every network under **Wi-Fi networks**, sends the panel back to the network it was on, where it kept trying only the app's network until it restarted
- 🔁 A panel you put on another network while its Wi-Fi was out, like your phone's hotspot, goes back to a saved network in range within seconds once that one is gone. It used to look only for the last one until it restarted itself
- 🔌 A panel set up over USB from the installer page goes on looking for all of its saved networks, and a wrong password there sends it back to them. It used to look only for the new network until it restarted, or for none at all after a wrong password
- 📶 A panel that joins a network from its **Game Day** hotspot page stays on it when the app had just sent it another one that didn't work. It used to drop off again up to 30 seconds after the app's try
- 🧭 Setup on the device page: a choice under **What's this panel for?** or **Between games** that the panel never got is sent again after you tap **Next**, where a quick **Next** left the panel on its old setup while setup said **You're all set**; **Escape** in the team chooser closes only the chooser, where it closed setup too; and a size under **Which panels does it drive?** that the panel couldn't save says so and lets you try again, where setup said **Restarting** for five minutes with **Next** and **Skip** greyed out
- ⛳ Setup no longer offers a golf playlist when you follow a golfer: golf has no games to play in one, so it came out empty
- 🖼️ A picture the panel can't find room in memory for waits for its next turn, where the panel could restart
- 🕐 On a network that blocks time servers, the panel checks its clock against ESPN once a day, where the time it took from ESPN at the start drifted for as long as the panel ran
- 🌙 **Install updates automatically** waits for the network and a fresh answer from the release feed at night, asking again every 10 minutes until 5 AM, where a router that restarted at the panel's minute spent the night's one try on a download that couldn't start. A brownout or power glitch just after an update no longer marks a good release as one that didn't take
- 🔄 A firmware update on a slow connection no longer fails with a restart when the download pauses for more than 5 seconds, where the panel kept its old firmware and tried again the next night
- ✂️ On the ticker, a very long last play that is cut short in the middle of an accented name, like Giménez, no longer ends in a stray **?**
- 🏠 Events to Home Assistant and your webhook: a field goal that comes in the same update as a touchdown taken off on review, and a new touchdown after an overturned one, each send their score event, where neither sent anything
- 🪝 With **Also post them to a web address**, a listener that never finishes its answer no longer stops every later event until a restart. A small script that doesn't say how long its answer is now counts as delivered, not as no answer
- 🏠 **Send a test event** says when Home Assistant isn't connected, and the page says when the panel couldn't save your web address or post an event, where all three looked fine
- 📶 **Favorite teams** on a spotty connection: a favorite's game stays on the board when a read fails or comes back cut short during it, where the panel could swap it for the team's next game and not show this one again until it was over
- ⛳ The **Golf leaderboard** card between games says **T1** for a tied leader on a single 64x64 panel too, and a panel short on memory keeps the scoreboard up, where the card could come up as an empty black box
- 📶 On the device page after a restart, the **Firmware** line shows the version the panel runs before its first update check. **Wi-Fi networks** shows **Connected** beside the network the panel moved to after a **Forget**, and reads the list again after a restart. A network picked from **Networks nearby** whose name starts or ends with a space saves with it, where the name lost the space and the panel never found that network
- 💬 On the device page, the notes under **Win chance**, **Show how to connect when the panel starts**, **College Top 25** and **FCC information**, and **Not checked yet** on the **Firmware** line, match what the panel does
- 🖼️ Your messages, pictures, news and other cards between games wait while **After the final** has **Flights**, **Weather** or the **Smart board** up, and carry on where they stopped, where they took turns nobody saw and a picture you just added could be used up
- 🏆 With a tournament row playing, like **Bowl season**, the card for the next game names the bowl or the round, like **Rose Bowl**, where it said only **Next:** with the teams and the time
- 📰 **Other games' scores** on the ticker: a league whose day can't be read leaves the ticker after a few minutes, where its last scores stayed up as live for hours, and its reads slow down while they keep failing
- ⛳ **Golf** films play only for what just happened: when the screen was off or on another page for more than 15 minutes of a round, eagles and lead changes from then no longer play as new. One that lands while your team's game has the screen plays when Golf is back up, where it was lost
- 🏈 **Season recap** names a college team's bowl behind a long sponsor, like **won Gasparilla Bowl**, where it said **won Union Home Mortgage**
- 💾 Restoring a settings backup brings every favorite back, where a team that was a favorite in the backup but only on a remote button on the panel went missing, or stayed on the button only. During a playlist's **Plays on** hours it keeps playing what you restored, where another panel's backup played for under a minute
- 🌍 **Later today**, **Today's** and **Yesterday's** over games and final scores go by your own time zone, and games after your midnight come under **Tomorrow**, where they went by the time in New York
- 🔌 On a new panel, a wrong password on the **Game Day** hotspot page and an unplug bring back **Scan to set up**, where the panel waited for your router and then said **Lost Wi-Fi**. After **Save** the page says **Joining**, and a network typed there is kept when the app's own try fails
- 🏈 A blocked field goal run back for a touchdown says **blocked FG return** in the ticker's list of scores, not a field goal
- ⛳ **Golf** page: when the first golfer you follow missed the cut, **Your golfer** and the **Course map** show the next one you follow who is still playing
- ⛳ **Golf**: when five or more golfers share the lead and one drops back, the **New leader** film no longer plays for a golfer who was already tied for it
- 🩺 The recent log in **Report a problem** has the reason when the panel couldn't join your Wi-Fi, so support can tell a wrong password from a router that's off
- 📣 **Update ready** on the ticker waits for the panel to be on and showing the scoreboard. A panel that turns on only for its games, or shows an effect or Flights between them, could go months without ever saying it
- 💬 In Home Assistant, a long **Message** with accents now shows, a mistyped **WizMote MAC Address** keeps your remote paired, and a playlist you named **All favorites** can be picked
- 🏷️ Naming a playlist, an effect playlist, the panel or a countdown with only emoji on the device page no longer deletes the playlist or wipes the old name. The page says the panel can't show emoji and keeps the name you had
- 📃 A **Message card** list address that opens a web page, like a share link or a Wi-Fi sign-in page, no longer puts the page's code on the panel. The list you had stays up, and the device page says to use the link to the file itself
- 📱 Your phone stays on the panel's **Game Day** hotspot while you fix the Wi-Fi password. The panel's own tries to get back online could knock it off
- 📝 On the device page, a Smart board row that's too long says so and keeps what you typed, where it used to close as if it had saved. The team chooser says when your phone or computer couldn't reach ESPN, where it used to say **No games today**
- 🔁 A live game that ESPN calls final, suspended or postponed by mistake or for a while comes back to the panel within minutes of going on again, where the panel could stay off it for 3 to 6 hours
- 🖼️ On the device page, adding a picture while **Show between games** is off under **Pictures** says to turn it on, where it said the picture was up next
- ⚽ Live games shows an early match in Europe when it kicks off, not up to half an hour later
- 🌺 Hawai'i home games that start after midnight Eastern come up in Live games, and on a panel you turn on during one
- ⚽ In **Live games** with no favorites, the final score of a soccer match won on penalties says who won, like **PSG win 4-3 on penalties**. It used to say only **FT-Pens**
- 🏆 With two of your teams on at once and **Take turns** picked, a win is celebrated even when it comes while the other game is up. The final takes the board as soon as it's in, and keeps its turn like a game still on until its **Stays after the final** time is up. It used to pass with no celebration about one time in three
- ⏱️ With **Stay with the higher team** picked and **Score banner** off, a favorite still playing gets the board once the higher team's final has had its **Stays after the final** time. Finals from hours before used to go first, for that long each
- 🔐 **Report a problem** always leaves your message list's and webhook's whole address out. Part of it, a sharing key too, could stay in when the address had a quote mark or your Wi-Fi network's name in it
- 🔤 A team whose logo can't be loaded shows its letters in the logo's place, not a black square
- 🏀 On a single 64x64 panel, a three by a team with a four letter name, like **SEMO THREE!**, fits on the screen. Its bottom used to be cut off
- 🔢 The **College Top 25** card shows a whole record for a basketball team with ten losses or more. 23-11 used to read 23-1
- 📣 **Score banner** sits along the bottom, under the scores, when one game fills a 128x128 or 256x64 screen. It used to cover the logos
- 📡 After **Reset Wi-Fi** and a new setup, a Wi-Fi drop of a few seconds is over in seconds again. Until its next restart, the panel used to put its **Game Day** hotspot up at once and take half a minute longer to get back on
- 😴 A panel you turned off stays off when it restarts for an update or after losing its Wi-Fi, with or without a **Night schedule**. A power cut still brings it back on
- 🔳 The start-up and Wi-Fi setup screens fill 128x128, 192x64 and 256x64 screens, where they sat in the top left corner. The QR code on a 128x128 is half again as big
- ⛳ Follow an LPGA golfer and the **Golf** page now comes up for the whole round while they're still in the tournament, where it never did. The same goes for the DP World Tour when ESPN says a round is being played
- 🛜 A panel that lost its Wi-Fi no longer stays on **Joining** for good after a wrong password on its **Game Day** hotspot page with every saved network forgotten, and that page asks about the same network the panel names
- 💬 A long message sent with **Show a message** stays up until its last line has been shown
- ⛈️ A heavy thunderstorm says **Storms** with its picture on the **Weather** page and card, where the words were missing
- 🗂️ Delete a playlist with a whole sport in it while the panel is going round old finals, and your team's live game comes up right away. The finals used to stay
- ✈️ On **Flights**, a rare plane gets its **RARE PLANE** banner however long the page has been up. It stopped after about 25 days without a restart or another page
- 📶 After **Reset Wi-Fi**, a network you save on the hotspot page while the panel is still trying one from the app is no longer dropped
- 🎮 A playlist you add on the device page never takes over the remote button or the hours of one that went away at the same time
- 📊 Two or more of your teams' finals taking turns now show their **Game leaders** card and win chance chart too, not only the board and the line score
- ❄️ On a freezing day the **Weather** page says snow is on the way, like **Snow after 5 PM**, where it could say rain
- 🌙 A dimmed night no longer stays bright for a race, a golf round or a bout when the panel can't get its scores
- 🔑 When the app and the panel's hotspot page give it different passwords for the same Wi-Fi, the panel keeps the one that worked. The app's typo could hold up the next start by a minute
- 🏈 With **Last play** on, the device page's Home says the last play once when the live picture isn't up, where it said it twice
- 🥊 With the **UFC** chip on in Live games, the panel shows the bout that's on, from the first prelim on, where it counted down to the main event all evening
- 🏈 **Jump to the action** with **Sync with my TV** on stays on the game long enough to show and celebrate a score that was still waiting
- ⚽ A soccer scorer with a long name keeps the whole name on the latest goal row: the added minutes make room first, then the minute
- 🌀 The **Drift** effect keeps all its dots on a panel that stays on. They used to shrink to a line over a few hours, until a restart
- 🏈 Two or four games at once on a 192x64 screen fill the third panel, with your favorites' next games or the time and date, where it stayed dark
- 📜 The scoring plays on the halftime and final ticker stay, with their names, when ESPN sends an old score for a while
- 🏐 With two or four games on the panel, the first point of a new volleyball set blinks gold like every other point
- 🗓️ On the **Pictures** tab, a tap no longer undoes a change you just made when the panel's answer got lost
- 🏒 A college hockey team ESPN spells out, like Stonehill, shows its short name on the **Later today** and final cards and in the ticker, where the long one ran into the score
- ⛳ On a 64x64 or 128x64 panel, a new leader on the **Golf** page's leaderboard is shown once. Scores that came in while it was up showed at once, went back to the old ones and then played the change
- 🏆 When a golfer you follow is in a playoff, the **Golf** page comes up for it, where the panel stayed on the board until the winner was in
- 🎮 A numbered button on the **remote** pressed during a race, a golf round or a UFC bout goes to what it's set to and stays there, where the race kept the screen
- 🖼️ With **After the final** on **Show effects**, the effect steps aside for your **pictures** too, one every 3 minutes
- 💬 A **message between games** on **Whenever no game is on** shows in place of Flights, Weather or the Smart board after the final, where the page covered it all day
- 🔘 In **Live games**, a favorite's button on the WiZmote puts its card up right away when the panel already has it, instead of up to 10 seconds of **Loading scores**. The countdown and weather cards take their turns after it, and the day changes at midnight
- 📍 A town the panel couldn't start looking up, short on memory at that moment, is tried again by itself. **Weather** and **Flights** waited for it until you typed the town again or restarted the panel

## v2026.12.1

Switch every goes down to 5 seconds, UFC and the NWSL join the panel, Score ticker runs every game of the day across the screen, F1 draws each race's own circuit, and the device page can send support a problem report.

### ✨ New

- 🥊 **UFC** under **Showing**: the bout on, both fighters' faces with their names in their corner's color, the round and the clock, the weight class and title fights, with a flash for each knockdown, a splash for each result (KO, submission, decision, draw or no contest), between bouts who is up next and the last result, a countdown in the days before and the tale of the tape on fight day. Follow the main event, the main card or the whole card, and fighters by name, on the **UFC** card under Customize
- ⚽ The NWSL on the soccer board: follow any of its 16 clubs from the new **NWSL** tab, with the same match ticker, Up next fixtures and season recap as MLS
- 🏁 **F1**: the track map draws the real circuit of each Grand Prix, run the way the cars run, with its start/finish line where the race starts, and a car right on top of the one ahead steps just off the line so the two show as two dots. On a 256x64 or 128x128 screen a full-screen track with a line about your driver takes turns with a timing tower: the top ten, their gaps and the closest battle
- 📜 **Score ticker** under **Showing**: every game of the day in the leagues you follow, scrolling across the whole panel in team colors, your favorites first
- 📰 **Other games' scores** on the Ticker card: after the game's own line, the ticker runs the day's other games in the leagues you follow, three at a time, in team colors (off to start)
- ⏱️ **Switch every** goes below a minute, to 45, 30, 15, 10 or 5 seconds, for a quicker turn through the live games or your favorites on **Alternate**
- ✈️ **Flights** has three looks: a radar scope with every plane where it is, the plane crossing the sky out your window, and an airport flight board in the airline's colors. **Look** on the Flights card picks one, or lets them take turns
- 🌤️ The **Weather** page is the sky outside, sun, clouds, rain, snow or a storm moving across the whole screen, with the temperature, what it feels like, and a line that takes turns: the chance of rain and the wind, the high and low, the next hours, the humidity and the sunset. **Bottom line** under Weather keeps it on the one you pick, and **Weather look** swaps the sky for one big picture of the weather or the next 12 hours as a line colored by how warm it gets, or lets the three take turns
- 🆘 **Report a problem** under **Help** on the device page's **Device** tab sends what happened and the panel's details to Game Day support, and shows you everything it sends before you press **Send**
- 💬 The start-up and Wi-Fi screens are reworded to say what to do next, like **Scan to set up**, **Lost Wi-Fi** with your network's name, and **Let go to reset Wi-Fi** when you hold the button
- ⛳ **Golf** page films: the cut line plays once ESPN makes the cut after the second round
- ⛳ **Golf** page: your golfer's scorecard colors each hole, red for a birdie, blue for a bogey, gold for an eagle and purple for worse, and names the par of the hole they're on
- 🖼️ Setup on a panel you built starts with **Which panels does it drive?**: pick **128x64**, **64x64**, **256x64** or **128x128** and the panel restarts at that size, and a factory reset asks again. The installer no longer asks a MoonHub75 board for its panels
- 🩺 The problem report shows the panel's **Log detail** setting (**Log Level** in Home Assistant), so a report with no warnings tells you whether the panel was quiet or set to keep errors only

### 🐛 Fixes

- 🏈 The countdown, the clock's **Next** line, the **Next** card with no favorites, the **Schedule** card, the ticker's other games and **You're all set** say "vs", not "at", for a bowl game or another game at a neutral site
- 🏀 When the panel turns to another game, the row under the clock no longer shows the next game's line under the one still up
- ⚽ Soccer's red card marks stay when you come back to the **Scoreboard** from another page, and the row under the clock keeps its place, where both were off until the panel read the score again
- 🏠 **Smart board** blueprint for Home Assistant: a row with nothing to show no longer stops the rows below it, and a long row with accents or a degree sign is cut to fit. Import the blueprint again to get this
- 💾 A message card, webhook or nickname the panel never got no longer says it's saved, and the message or address you typed stays to send again
- 📝 A long message and a long list address on the **Message card** save together, where the page said the device did not respond
- 💬 A long **Banner** full of emoji or in another alphabet goes up on the panel, where the device page said **Device did not respond (HTTP 414)**
- 🧭 Run setup again on the device page and pick a different setup, and what **Game days only** or **Clock and scores** set before is undone, where the panel could still go dark between games
- 🧭 Setup on the device page: a choice the panel never got no longer stays marked as if it had, and **Next** sends what the panel is for again
- ✍️ A weather town or ADS-B receiver address you typed on the device page no longer disappears when you change another setting before pressing its button
- 💬 Messages on the device page, like **Device did not respond**, show in front of setup and the team chooser, where on a phone they were hidden behind it
- ↩️ A dropdown, number box or slider on the device page goes back to what the panel has when a change doesn't get through, so picking it again sends it
- 🔄 **Check for updates** says when it couldn't reach the update server, where it could say **You're up to date**, and an update that fails right away says so and offers **Install** again
- 📐 A **Panel size** change that doesn't get through no longer says the panel is restarting, and you can pick the size again
- 🔄 **Live games**: **Update ready** no longer comes onto the ticker, and an automatic update no longer installs, in the moment the panel moves from one live game to the next
- 📶 The device page says **Reset Wi-Fi** keeps the saved networks, where it said the panel forgets its network
- 📶 A network typed on the panel's hotspot page or sent over USB shows **Joining** and its name, and **Can't join** when the name or password is wrong, instead of **Power cut?** or **Lost Wi-Fi**
- 📝 **Playlists** and **Effect playlists** on the device page keep a new name, hours or choice when you tap a team, Move, Remove or Delete right after it
- 🌙 A panel you turned off stays off when a playlist's **Plays on** hours start or end, or a tournament row in **Playing** ends, instead of lighting up at 2 AM
- 📅 **Playlists**: rename a playlist during its **Plays on** hours and the panel still goes back to what it was playing when they end, where it stayed on that playlist
- 🏆 **Playlists**: when a playlist's **Plays on** hours end, the panel goes back to the tournament it was playing, like Bowl season, where it went to All favorites
- 📌 **Playlists**: Live games, or a remote button's league or button-only team, picked during a playlist's **Plays on** hours stays up when they end, where the panel went back to what it was playing before
- 💾 **Backups**: a backup saved during a playlist's **Plays on** hours brings back what you had picked yourself, where the panel stayed on that playlist after a restore. Restored while the hours are on, the playlist comes back on and the panel goes back to your pick when they end
- 🕰️ **After the game** set to **Turn off**: pick the clock or another page during your game and the panel stays on until the final has been up a while, where it went dark 30 minutes after you picked, 10 for baseball
- 🌧️ **Game-day wake**: with **After the game** on **Turn off**, the panel goes off again when the game it turned on for is postponed, after that sport's usual wait, where it stayed on until you turned it off. Picking a team or playlist, or turning the panel off and on, keeps it on
- 🌙 **Night schedule** in Live games comes back after your game ends when you picked the clock or another page during it, where the panel stayed bright all night
- 🎆 **Effects** keeps the effect, speed and intensity you picked through a restart or an update, where it went back to **Matrix**, and comes back once the panel is on Wi-Fi, so the setup QR code after **Reset Wi-Fi** and the Wi-Fi messages with the router off are no longer covered
- 🌙 A quick press of the button lights a panel the **Night schedule** has dark, where it stayed dark and was still off in the morning, and holding the button lights it until about 20 seconds after you let go, so you can see what letting go resets, or until the panel is back on Wi-Fi after a **Reset Wi-Fi**, where the setup screen and its QR code stayed dark
- 🎛️ **Remote**: a WiZmote button set to **My volleyball teams** keeps that choice, where it went back to its old one
- 🎛️ **Remote**: a WiZmote button set to **Nothing** or an empty slot leaves a dark panel dark, where it lit it and ended night mode
- 🌦️ **Favorite teams** keeps the weather, the next game's forecast, **Other games' scores** and **Flights** up to date when a remote button is set to a team that isn't one of your favorites, where they stopped updating
- ⏰ **Game-day wake** turns the panel on for every favorite's games, where a panel that was off could look up only the first one's, and in Live games for your first favorite after you turn it off on another team's game
- 🏎️ **F1**: every car's gap is read every 10 seconds, where a car outside the top few could show a gap half a minute old, and when ESPN turns the panel's reads away it waits a few minutes before asking again. A gap in small text like **+4.588** has a pixel between its characters so the **+** no longer runs into the number, and on the track map the leader has a gold outline and the driver you follow a white one, as on the gap ribbon, so two teammates side by side in the same colour can be told apart
- ⛳ **Golf** films on a 64 wide panel: the eagle film names the golfer on its top line, and a 12 letter name like **THORBJORNSEN** fits whole in the playoff film
- ⛳ **Search golfers** finds golfers with a common name like Kim or Smith, where players from other sports filled the list, and says to type more of the name when more match than it can show
- ⚽ **Big plays** in soccer: a late winner right after VAR took off a late goal gets its **LATE GOAL!**, where the board only changed the score
- 📡 **Live games** with nothing on and a first favorite whose season is over: the ticker no longer says **no update** while ESPN is answering
- 🔄 After a restart the panel checks for updates once its first scores and logos are in, where the check could land in the middle of reading them and leave start-up short of memory
- 💾 **Restore a backup**: an **F1** or **Golf** scene this panel's firmware doesn't have yet is left out and listed, and everything else comes back, where it stopped the whole restore
- ⭐ **Favorite teams** with no favorites yet: add your first team while the final scores are turning and its game comes up right away, where the final scores stayed until you changed the mode
- 🌦️ **Weather** under **Showing**: when the panel can't read your games right after a restart, it tries again in a minute instead of hours later, so your live score is on the page
- 🧭 Setup: home teams the app's **Use my location** offered and you went past without adding no longer come back, dim, the next time the panel shows **Where's home?**
- 🕒 **Weather** and **Flights** on the device page no longer say for a moment that the last read was 71583 minutes ago, when a read came in just as the page asked
- 🪝 **Game events**: after you change the webhook address, the card no longer shows how the old address answered
- 🏐 **Season recap** no longer says a volleyball team won the NCAA tournament when it was knocked out or is still playing, and women's college basketball and men's college hockey teams get their round, like **lost NCAA Sweet 16**
- 🏠 **Game events**: Home Assistant and the webhook get the final, or the next score, when it comes right after a score is taken back on review
- ⚽ **Big plays** in soccer: two teammates with the same last name who score one each no longer get a **BRACE!**
- ⛅ With five or more outdoor favorites, the next game's forecast comes up with its card, and is read every three hours instead of on every turn
- 📶 **Wi-Fi networks**: after **Reset Wi-Fi** and a new setup, **Forget**, **Add network** and switching to a saved network work straight away, not only once the panel restarts
- 🎄 **Holiday effects**: an effect you pick on the holiday stays until your next game is near, where the holiday's came back after the next message card
- 🌧️ **Weather** page: rain, snow and storms start at the hour the forecast has them, where **Rain after 4 PM**, **Rain now** and the chance of rain ran an hour late
- ✈️ **Flights**: an **ADS-B receiver** address copied from the browser, like **http://192.168.1.50/tar1090/**, works
- 📶 Setup from the app on slow Wi-Fi: a panel that finishes joining just after **Can't join** keeps that network, where it forgot it at the next restart
- 📶 **Wi-Fi networks**: forget the only network, then add another, and the one the panel is on stays on the list ahead of it, where the next restart dropped it for good
- 📶 A wrong password saved on the panel's hotspot page while your router is down is tried for a minute, then the panel goes back to your saved networks and rejoins once the router is back, where it stayed off Wi-Fi for about 15 minutes
- 📶 **Save** on the panel's hotspot page with no network picked says **Not saved** and changes nothing, where it said **Saved** and a new panel could join a neighbor's open Wi-Fi
- 🔁 A panel that can't get back on its Wi-Fi restarts itself once, a minute into the outage, where it also restarted every 15 minutes, even while you were setting it up from the app
- 🎆 **Celebrations**: a goal, touchdown or win plays once, where it played again when ESPN dropped the score for a moment and brought it back

## v2026.12.0

F1 comes to the panel with a live track map, the gaps and your driver all weekend, men's college hockey joins the hockey board, Playing gets tournament rows while each one is on, and golf gets leaderboards between games and its own page.

### ⚠️ Heads up

- 🐢 **Ticker speed** runs from 1 to 20 in even steps, so the slow end is slower and the fast end can still be read. Every panel goes to 10 at this update, the old slowest

### ✨ New

- 🏎️ **F1** under **Showing**: a track map with every car, the gap ribbon, the battle cam and your driver, with lights out, overtakes and the podium, picked on the **F1** card under Customize
- 🏒 Men's college hockey on the hockey board: follow any Division I team from the new **NCAAH** tab, with ties, college records and tournament overtimes shown the college way
- 🏈 **Bowl season**, **NFL playoffs** and **NCAA volleyball** rows in **Playing**, offered only while each tournament is on
- 🧭 Setup on the device page: **Quick start** or **Make it yours**, starting with **Where is this scoreboard?** to name the panel, with your home teams in one tap, opening by itself on a new panel (also on the page you pressed **Factory reset** on, once the panel is back on your Wi-Fi) and from **Run setup** on the Device tab after that; the panel says the name you give it, shows your town with its weather and how many home teams it has (with the app's **Use my location**, their logos, sliding into your row when you add them), shows each team you add, the brightness as you slide it and a sample of each celebration you tap while setup is open, **Dark until your next game** for **Nothing, dark until a game**, and ends on **ALL SET** with every team's logo and your next game
- 💡 **Help shape Game Day** at the bottom of the device page: suggest an idea or a change, or try what's coming next in the Beta Lab
- ⛳ Golf leaderboards between games: pick the PGA Tour, LPGA or DP World Tour on the **Golf leaderboard** card, or search golfers by name and they're pinned on wherever they stand
- ⛳ **Golf** under **Showing**: the top six racing to the flag, the day's movers, your golfer, a course map with every golfer on their hole and a hole cam replaying their last hole, picked on the **Golf page** card under Customize, with short films when a hole in one, an eagle or a new leader lands
- 🔆 A new panel starts at full brightness; a panel that already has a brightness keeps it
- 📶 The panel says **ON WI-FI** the moment setup gets it online, then asks once to make it yours, and never brings setup back over the board. Set up from the app, it shows no QR code and no address. Set up on the hotspot page, the phone's setup page ends with an **Open my scoreboard** button and the panel shows a QR code that opens its own device page, so nothing has to be typed
- 🔳 Holding the button shows a QR code for the device page beside the address and IP, and a panel with no team asks you to pick one in the app or hold the button, in place of its IP. The address no longer shows at start-up unless you turn on **Show how to connect when the panel starts**, which every panel has off after this update
- 🎆 **Try it** under **Celebrations** plays your first favorite's score celebration on the panel right away, so you can see what Full or Subtle looks like
- 📐 **Panel size** on the Device tab is one row, **128x64** or **64x64**, in place of the **Matrix** pictures; open it only if you built your own with one 64x64 panel
- 🎛️ **Remote** on the Device tab is one **Add a remote** row until a WiZmote is paired, with a **Get one** link; tap it and press the remote to pair, and the panel listens for 30 seconds only after you tap
- 📋 Team records under the logos step aside while the game clock runs and come back at breaks, so a long hockey record no longer runs into the clock; **Team records during games** on the Display tab can keep them up or off all game
- 🩺 A problem report page at `/gameday/report` gathers the version, memory, Wi-Fi signal, last crash and recent warnings for support, with your town, network names, addresses and links left out

### 🐛 Fixes

- 🖥️ On the Clock, Effects, Flights or Weather, the device page's board says which page the panel is showing instead of **No live games right now**
- 📺 **Live games** with no leagues picked and no favorites follows every league, as a new panel does, instead of the NFL alone
- 🌤️ A town typed under **Weather** is found and its weather read within a few seconds while a game is live, instead of waiting for the game to end
- 🔁 Back on the **Scoreboard** from another page, the board comes up with the score current instead of showing the old score for up to a second first
- ⚡ Switching to **Live games** puts your first favorite's card up at once while the panel checks what's on, instead of **Looking for a live game** for up to 4 seconds, and switching back to **Favorite teams** is quicker too
- 📜 **FCC information** on the panel shows the FCC ID of the Wi-Fi module the scoreboard really has, 2AC7Z-ESPS3WROOM2
- 🔢 A ranked college team's AP rank is in the ticker, like **#19 ILL 7-0**, instead of on a patch that covered part of its logo

## v2026.11.7

Effects play in your team's colors, and with After the game on Show effects, holiday effects come on for July 4, Halloween and Christmas.

### ✨ New

- 🎨 Effects start on your team's colors, with your opponent's during a live game
- 🎄 **Holiday effects** under **After the game**: fireworks on July 4, ghosts on Halloween and snow December 24 to 26 when **Show effects** is picked
- 🔘 A button on top of the case works like the boot button: press to turn the panel on or off, hold for its address or a reset

### 🐛 Fixes

- 🔁 The Clock and Effects pages come back after a restart or a power cut, as the Smart board, Flights and Weather do, with the effect playlist that was playing
- 📺 Turned back on, or back on the Scoreboard from another page, the panel stays on the game it was showing with the score current, instead of looking for a game again; in Live games a restart mid-game comes back to it too

## v2026.11.6

A new Flights page shows the planes over your home, women's college basketball and volleyball join in, it can play an effect whenever no game of yours is on, a Game Day card shows a QR code between games, and Add network lists nearby Wi-Fi.

### ⚠️ Heads up

- 📱 Update the Game Day app too: an older app doesn't find the panel once it runs this release
- 🏠 On the Clock, Effects, the Smart board or Flights the panel stops reading scores, and Home Assistant's game entities and game events wait for the Scoreboard; back on it, scores from while it was away don't fire
- 🌙 A dark panel, turned off or at night, rests: it draws nothing, turns no cards, reads nothing from ESPN but your next game and sends Home Assistant nothing about games, then catches up in a second or two when it lights
- 🌡️ **Chip Temperature**, **Effect FPS**, **Effect Render Time** and **Effect Output Time** leave Home Assistant, where they wrote a row every 10 to 30 seconds; delete the old entities (the chip temperature is on the device page under Diagnostics)

### ✨ New

- 📶 **Add network** lists the 2.4 GHz networks the panel can see, strongest first: tap one to fill in its name, or type a hidden one
- 🔳 **Game Day card** puts a QR code for gameday-scoreboard.com on the board every 20 minutes between games, off until you turn it on under **Between games**
- ✈️ **Flights** under **Showing** and **After the game**: the planes near your home with their airline, route, type, altitude and distance, from adsb.lol's free community data or your own ADS-B receiver
- 🌤️ **Weather** under **Showing** and **After the game**: your town's weather now and the next 6 hours with the chance of rain, and a bottom line with your live game's score, rain on the way, or the next sunrise or sunset
- ✨ **Show effects** under **After the game**: the panel plays your effect whenever no game of yours is on, between seasons too, and goes back to the scoreboard before your next game
- 🏀 Women's college basketball joins the panel: follow any Division I women's team from the new NCAAW tab in the team picker
- 🏐 Women's college volleyball joins the panel: the big numbers are the set's points, with the set and the sets won under them; follow any Division I team from the new NCAAVB tab in the team picker

### 🐛 Fixes

- 🏀 Basketball's two bottom rows tell the story on a 128-wide board: the team in its color and what's happening ("USA on a 16-2 run", "FAMU scoreless 4:24", "FAMU three"), then the detail under it ("7 of 13 shooting", "Baker Jr. from 25 feet"). A timeout brings both teams' shooting, threes and rebounds, players checking in stay off the ticker, and a missed shot no longer shows as the last basket
- 🏙️ A town typed for Weather while the Clock, Effects or the Smart board is up is looked up right away, instead of waiting for the Scoreboard
- ⏱️ The device page's Weather card counts up the time since the last forecast read, where it could stay on the same number for minutes
- 🎆 Editing the effect playlist that's playing no longer starts it over: it carries on from the effect that's up, and a change to that effect shows at once
- 🎚️ Speed and intensity for each effect in an effect playlist are sliders instead of number boxes
- 🌧️ **Speed** on the Rain effect slows it down now; before, it fell at the same pace at any speed
- 🎮 A **Remote** button set to **Live games** or a league's live games, like **All NFL live games**, shows that name on the board for a moment, as a playlist's button does
- 🏷️ Home Assistant lists the panel as **Scoreboard by Game Day** instead of gameday-scoreboard by bharvey88
- 🪵 The panel's log stays at INFO, so it shows what matters; **Log detail** under Diagnostics, or **Log Level** in Home Assistant, turns on DEBUG while troubleshooting, until the next restart
- 🔎 Loading the scoreboard says **Looking for** and your team, or the live games it follows, instead of Looking up scores
- 🖼️ Adding a picture while a message card on **Whenever no game is on** holds the board says so, and which setting to change, instead of "It's up next"
- 🌇 The kickoff forecast shows a sun until sunset at the stadium, where a 5 PM kickoff in early November could show a moon with the sun still up
- 🌙 Night mode turned off for a night that starts between 1 and 2 AM stays off when the clocks go back, instead of the panel dimming again at the second start
- 📅 **Date countdown** reads **Today** until midnight on the day the clocks go back, and is gone at midnight on the day they go forward, where it ended an hour early or late

## v2026.11.5

The new Smart board shows your own text from Home Assistant, effect playlists step through your effects, and remote buttons can pick live games, any team, a page or a playlist.

### ⚠️ Heads up

- 💡 In Home Assistant, **Power** and **Brightness** are now one light with the panel's name that can join a light group or an area and fade; an automation or dashboard that used either needs the light instead

### ✨ New

- 🏠 **Smart board** under **Showing**: up to four rows of live text from Home Assistant, any entity or attribute, with color tags like [red]; it can also go up between games under **After the game**
- 📶 **Add network** under **Wi-Fi networks** on the device page saves a network by name and password while the panel stays on its Wi-Fi, and offers to switch to it now when it's in range
- 📉 The panel downloads a fifth of the data from ESPN or less: it asks for the scores compressed, so **ESPN data** on the device page climbs much slower
- 🎆 **Effect playlists**: up to 4 named lists of effects (any name but **None**, the choice that stops one), each one up for 1 second to an hour, in order or shuffled, made on the Customize tab and played from there, the Home tab, a **Remote** button or Home Assistant
- 🎮 **Live games**, **Scoreboard**, **Clock**, **Smart board** and **Effects** in the **Remote** button pickers: Live games switches the panel back to Live games with the leagues it had, so a favorite's button pressed during Live games is no longer a one-way trip; a page choice puts that page up, and an Effects button keeps its own effect, palette, speed and intensity, set with **Change** under it
- 🏈 The **Remote** button pickers are grouped by sport, with every league: **All NFL live games** follows that league only, leaving your own Live games leagues as they are, and **Another NFL team...** puts any team on a button, marked **Button only** under **Favorites**
- 🏟️ **Sports in playlists**: a playlist can hold whole leagues beside its teams, like NFL plus the Mavericks; it shows those leagues' live games, and its own teams take over while they play
- 🔁 A remote button set to a team, playlist, sport or Live games now brings the panel back to the scoreboard when the Clock, Smart board or an effect is up, and ends **After the game**'s clock or Smart board until the next game's final

### 🐛 Fixes

- ⏱️ Live games shows a game within seconds of a change or at startup, instead of an empty board for 10 seconds or more while the panel read every league
- 📶 **Forget** on the Wi-Fi network the panel is on moves it to your next saved network right away, instead of staying on the forgotten one until the next restart
- 🎮 A WizMote paired or unpaired just before a power cut stays that way, instead of the old pairing coming back
- 🪝 A webhook address no longer takes a little of the panel's memory with every event it posts, which over a week of game days without a restart could run the panel low
- 📶 The round arrow above the app's Wi-Fi list now has the panel look for networks again, so a phone hotspot turned on after the panel started shows up
- 🔓 After **Reset Wi-Fi** the panel stays in setup for the app instead of joining an open Wi-Fi network nearby that it never saved
- 🌅 A panel turned back on now shows what's current: a Smart board row no longer stays frozen mid-scroll on the text it had when it went dark

## v2026.11.3

Pick the best game now starts off, so Live games shows a random game until you turn it on. Favorites reach the board faster: several added in a row, or a live favorite with Favorites take over on, shows within seconds.

### ⚠️ Heads up

- 🎲 **Pick the best game** in Live games is now off by default, and this update turns it off once; turn it back on under **Live games** on the device page

### ✨ New

- 📊 The win chance shows after a touchdown, field goal, turnover or a swing of 10 points or more, instead of every few seconds

### 🐛 Fixes

- ⭐ Adding several favorites in a row shows the right game within seconds, instead of waiting behind a schedule card's download
- 🔁 Turning on Favorites take over, or adding a favorite while it's on, shows a favorite's game that's on now within seconds, instead of waiting hours when nothing else was live
- 🏈 An interception, fumble or sack celebrates once, instead of again each time ESPN rewrites the play
- 🏒 A hockey intermission stays on the board until the puck drops, records and game leaders included, instead of ending when ESPN puts up the next period's clock early

## v2026.11.2

Big plays: dunks, interceptions, grand slams, hat tricks and braces get their own pixel-art celebrations. The row under the clock reads in words, and each league tab in the team chooser starts with today's games.

### ⚠️ Heads up

- 📜 New firmware code is open source under GPLv3 instead of MIT, so anyone who builds on it keeps the author's name on it and shares their source; code released before stays MIT

### ✨ New

- ©️ The bottom of the device page names the firmware's author and license
- 🎆 On **Full** celebrations your team's big plays get their own pixel-art scene: dunks and alley-oops, interceptions, pick sixes, fumbles and sacks, grand slams and walk-offs, hockey hat tricks, and soccer braces, hat tricks, penalties and late go-ahead goals, with a **Big plays** switch to turn them off
- 🔤 On a wide board the row under the clock reads in words in place of the score margin chart and the win chance bar: the win chance ("ND 84% to win") in football and basketball, the last basket, points leaders and playoff series in basketball, shots on goal and the latest goal in hockey
- 📋 Each league tab in the team chooser starts with that league's games today, so you can add a team from its game

### 🐛 Fixes

- 🏷️ A team ESPN has no logo for, like a small college on a Division I schedule, shows its abbreviation in its team color instead of an empty space
- ⭐ A favorite you add shows within a few seconds instead of leaving the board empty for about a minute

## v2026.11.1

Fixes from a full review of the firmware: Wi-Fi and setup, backups, updates, the scoreboard and the device page. Schedule and Season recap come to basketball and hockey.

### ✨ New

- 🗓️ Schedule and season recap cards now work for NBA, WNBA, NHL and college basketball favorites too, every league but MLB

### 🐛 Fixes

- 🌙 On the night the clocks go back, turning night mode off for the night lasts until the real end time, instead of the panel going dark again an hour early
- ⚽ A cup tie won on penalties after losing the second leg celebrates the right team, on the panel and in Home Assistant
- ⭐ A favorite whose game didn't load comes back within minutes instead of staying off the board for up to six hours
- 🏀 Halftime and final leaders with accented names, like Dončić, show their letters instead of empty boxes
- 📱 The team picker's league tabs fit on a phone, with Done always in reach
- 🎮 Unpair remote stays unpaired after a restart
- 🎮 The press that pairs a WizMote does nothing else (pairing with OFF used to turn the panel off), and pressing the paired remote turns Discovery off
- 🏀 In a playoff game the series no longer draws over the score margin chart on a wide board: the series has the row
- 🏒 A hockey record too long for the space under the logo, like 30-12-10, shows as points instead of wrapping
- 🌡️ 100 degrees and up, or -10 and below, fits on a wide weather card instead of losing the degree sign to the edge
- 🏈 Going back to the Scoreboard during a football game no longer draws timeout pips over the field strip
- 📊 A board that switches games at halftime or the final starts the new game on its board, not on the last game's line score
- ✨ Effects no longer starts over the heat or power mark or a Wi-Fi sign-in message, or leaves the panel black when effects could not start
- 🔘 The countdown for a Wi-Fi or factory reset shows in front of a banner or the heat mark while you hold the button
- 🧪 Turning Follow beta off gets you the release your beta was building toward, instead of waiting for the one after it
- 🔄 A restart partway through a download no longer marks that release as one that "didn't take", so the panel still installs it on its own
- 🔄 The device page says when an install fails instead of showing "Installing" for five minutes
- 💾 The device page restores its own settings backups again once you have several playlists; it used to call them too big
- 💾 Restoring a backup saved in Live games keeps Live games, instead of switching the panel to Favorite teams
- 💾 A backup with the same team in two favorite slots restores, with the second slot left empty
- 📶 Tapping Save on the setup hotspot page without picking a network no longer forgets every saved network at the next restart
- 🗓️ Moving or deleting playlists while a schedule is playing one no longer brings back the wrong playlist when it ends, or wipes every playlist's schedule after a restart
- 🏒 A slow connection can no longer restart the panel while it reads a basketball or hockey favorite's season schedule
- 🔁 Changing favorites or the mode while the panel reads a game can no longer crash it
- 🧪 Follow beta works on Waveshare boards: they used to find no update at all with it on, stable releases included
- 🎮 Renaming a playlist keeps the remote buttons set to it, instead of sending them back to their own favorites
- ⭐ After a favorite slot is emptied, editing a playlist keeps its teams instead of dropping or swapping them
- 📱 Field strip, Win chance bar, Score margin, Install updates automatically and Follow beta flip as soon as you tap them on the device page
- 📱 The brightness slider keeps following changes from Home Assistant after you use it, and a Panel on tap the panel never got goes back
- 📱 Add a team opens at once instead of waiting on every league's games, and a settings change gives up after 8 seconds when the panel stops answering
- 📱 A message list or webhook address with accented letters or curly quotes gets a note instead of looking saved
- 🔄 Check for updates on a panel running a newer beta no longer says an update is available
- 🏈 A very long Last Play shows in Home Assistant instead of "unknown"
- 🔆 The QC and FCC screens stay at full brightness when Brightness changes at night, and QC stays lit when Power goes off
- 📋 The scoring plays on the halftime and final ticker no longer list a score twice when ESPN briefly sends an older copy of the game
- 🏈 A safety after a missed extra point gets its own line in the scoring plays instead of joining the touchdown's
- 🏠 Home Assistant's period events name an NHL shootout and soccer's extra time and penalties, instead of calling them overtime
- 🏆 Two teams tied for 25th both show on the Top 25 card
- 💬 A message with a character that isn't valid text no longer keeps the apps from reading the panel
- 🌙 Night mode turned off for a night that ends between 1 and 2 AM stays off through the repeated hour when the clocks go back
- 🖼️ A looping GIF's first frame keeps its own timing on every pass
- 🖼️ A picture half saved or half deleted when the power went out no longer takes up room after a restart
- 🏈 Field strip, Win bar and Margin spark stay the way you set them when no game is on, instead of switching back in Home Assistant and in backups
- 🌙 The kickoff forecast shows a moon for evening games in fall and winter, from 5 PM in December, instead of a sun until 7 PM
- 🌡️ After midnight the weather card shows the new day's high and low instead of yesterday's
- 🏒 Hockey's ticker shows the records in the regular season instead of ESPN's season series line
- 🕰️ The device page picks US Central for a browser in Ojinaga, Mexico, and US Mountain for one in Ciudad Juárez
- 📶 A new password for a saved network, typed on the setup hotspot page, no longer replaces the one that worked until the panel joins with it
- 📶 At start-up the panel looks for all its saved networks on its first Wi-Fi scan, not only the last one set up
- 📶 Forgetting a network, or a failed setup from the app, no longer leaves the panel trying just one saved network until it restarts
- 📱 The app can find the panel over Bluetooth after a later Wi-Fi drop, even when a phone stayed connected after setup
- 📱 Setup from the app only reports success once the panel is on the new network, and the network list comes back at once with no Wi-Fi in range
- 🧾 Updates and restarts no longer show up as watchdog crashes in the crash report, and a brownout keeps a saved crash's details

## v2026.11.0

The device page in five tabs, Game-day wake and After the game, weather, news, the Top 25, game leaders, season cards, your own pictures, Effects, and a build for the Waveshare ESP32-S3-RGB-Matrix board.

### ⚠️ Heads up

- 🔌 The panel no longer dims itself when hot or after a power dip, and the Clear button is gone: a thermometer or plug in the corner says what happened, and after a power dip it starts at half brightness for 3 seconds

### ✨ New

- 📱 The device page has five tabs (Home, Teams, Display, Customize and Device), fits a phone's screen, shows brightness as a percent, and has a light, dark or follow-the-phone look
- 🔍 Searching **On now** in the team chooser finds a team that isn't playing today, under a **Teams** heading
- 🏆 Game leaders: at halftime and the final the board takes a turn with each team's top players, from the box score. Off under Between games on the device page.
- 📅 Each playlist can have a schedule (days and hours), keep the panel on its own teams, and its own **Only today's games**
- 🎛️ Set each WizMote button 1 to 4 yourself under **Remote** on the device page: a favorite, a playlist, a sport, all favorites or nothing; making a playlist no longer moves the buttons
- 🎨 Give each playlist a color and an icon: when a remote button or **Playing** switches to it, the panel shows its name in that color with the icon above
- 🌙 The remote, a team pick or **Panel on** turns night mode off for the rest of the night
- ⏰ **Game-day wake** turns the panel on before your game, and **After the game** turns it off or shows the clock once the final has been up a while
- 🔔 While a new release waits, the ticker says **Update ready: open the Game Day app** for an hour a day, never during a live game, and **Important update ready** for a release that fixes something broken; the device page's Firmware box says **Important update** too, and its Diagnostics show when the ticker last said so
- 🏟️ Home Assistant gets an event at the start, every score, lead change, period end and final, with both teams' colors, plus a heads-up before the start; the same events can go to a webhook address on your network
- 🌤️ A weather card between games: your town's temperature, today's high and low and the next two days, once you set a town under **Between games** on the device page
- 📰 A news card between games: ESPN headlines for your teams or leagues, one every 3 minutes, off until you turn on **News headlines**
- 🎵 **Playing** has a row for each sport in your favorites, like **All football**, that keeps up with your list on its own; the **One per sport** button is gone
- 🏈 While you follow a college team, the AP Top 25 takes a turn between games every 10 minutes, for college football and basketball
- 🔢 A college team in the AP Top 25 has its rank on the top corner of its logo, on the next-game card, during the game, and on Live games' Later today and final score cards
- 🖼️ Your own pictures between games: add up to 4 photos or GIFs under **Pictures** on the device page, and a GIF animates
- 🎆 **Effects**, a third page under **Showing**: one of 52 moving patterns fills the panel in place of the scoreboard; the board comes back when you pick the Scoreboard again or when the panel has something to tell you
- 🗂️ Between games on the device page is one list with a switch for each card: next game, clock, both countdowns, the message card, pictures, game leaders, Top 25, news and weather
- 🗓️ Schedule and season recap cards between games: a football or soccer favorite's next three games, and its record and playoff result once its season is over
- 🧩 A build for the Waveshare ESP32-S3-RGB-Matrix board, the board in ready-made Game Day Scoreboards: the installer now asks for your board first. It hasn't been tested on a real board yet.

### 🐛 Fixes

- 🎨 A white or pale team's color flash after a score has dark text, so you can read it
- 📶 A new panel goes back to **SETUP** after **Can't join**, not to **Wi-Fi lost**
- 📅 A New Year's Day game seen on Dec 31 says **Tomorrow**, not a weekday

## v2026.10.2

Favorite teams replaces My team, with playlists, countdowns to the next game and to your own day, a second try after a wrong Wi-Fi password, and fixes for Bluetooth setup restarts, memory and missed scores.

### ⚠️ Heads up

- ⚠️ My team is gone: to follow one team, make it your only favorite. A panel that was in My team switches to Favorite teams, so add your team back as a favorite.

### ✨ New

- 🎵 Playlists: group your favorites, like your football teams, and play just that group
- ⏳ Countdowns to your next game, and to a day you pick, like Christmas
- 🏀 Season leaders and the playoff round in the pre-game ticker for baseball, basketball and hockey
- 🏈 Football's ticker starts with the week and shows the forecast at open-air stadiums
- 📶 Wrong Wi-Fi password in the app? The panel says **Can't join** and the app asks again
- 📜 The panel can show its FCC information on its own screen

### 🐛 Fixes

- 📱 Setup from the app no longer restarts the panel right after it joins Wi-Fi
- 💾 Settings are saved the moment you change them
- 🧠 Long favorites lists no longer run the panel out of memory
- 🌐 **No internet** instead of **Getting ready** when the internet is down
- 🌙 The night schedule keeps its brightness after a restart
- 🕛 "Tomorrow" turns into "Today" at midnight, and late West Coast games stay in Live games
- 🖼️ A logo that missed its download tries again

## v2026.10.1

Line scores at halftime and the final, a night schedule, a panel that protects itself when it runs hot or its power is weak, Wi-Fi that rides out power cuts and sign-in pages, and a Diagnostics section on the device page.

- At halftime and the final the board takes turns with the line score: each team's points by quarter, period or inning and the total, with runs, hits and errors in baseball. On a 64x64 panel it's a shorter form, by half in football and basketball. With Last play on, the halftime and final ticker also lists the scoring plays the panel saw, like "Q1 7:12 Lamb 12 yd pass, DAL 7-0", and the final adds ESPN's headline for the game.
- Before a football game the ticker shows each team's passing leader for the season, like "Prescott 1,381 yds 9 TD". A new Pre-game season leaders switch on the device page turns them off. On a single 64x64 panel, which has no room for the records on the board, the pre-game ticker also shows both teams' records.
- In football, with Last play on, the ticker adds how a scoring drive went next to the play, like "Drive: 4 plays, 58 yards, 1:36". With Pre-game odds and TV on, it also shows ESPN's win chance during the game for the side it favors, like "KC 72% to win".
- The ticker's "Game situation" switch is now one switch per sport: "Down and distance" for football, "Count and at-bat" for baseball and "Match stats" for soccer. The device page shows only the ones for sports your panel follows, so turning off football's line no longer turns off the baseball count. After the update all three start where your old switch was.
- A night schedule dims the panel, or turns its screen off, between two times you pick, 11 PM to 7 AM to start. Turn it on in the Panel card on the device page, then choose Screen at night: On at a night brightness of its own, or Off. A live game for your team or a favorite keeps the panel at its normal brightness until the game ends. While it's on, the device page says so, like "Night mode until 7:00 AM". It's off on a new panel.
- Live games has a new Favorites take over switch: the panel keeps showing the games on, but when one of your favorites is playing, its game takes the panel until it ends, your team on the left. With two favorites playing, it sticks with the one higher in your list or alternates between them every Switch every minutes, your pick under Two favorites at once. It's off until you turn it on.
- Live games follows the best game on instead of a random one: the closest game with the least time left, with overtime and ranked college teams first, and it moves on only at a break in play. When the better-ranked college team trails late, the panel flashes UPSET ALERT in red over that game. It's on for every panel; turn off Pick the best game on the device page for a random game every Switch every minutes, as before.
- Back up a panel's settings to a file and load them back: Export settings and Import settings in the Setup card's Backup section on the device page. The file has your team, favorites, modes, ticker switches, night schedule, messages and the rest, not the Wi-Fi networks or the WizMote pairing, so after a factory reset, a replacement panel or a second panel for another room you load it and the panel picks up where it was.
- The device page's favorites picker stays open so you can add several teams in one go: teams already on the list have a check mark and a tap takes one off again, a line at the top counts them against the limit, and Done closes it. Change team still closes on a pick.
- Two new switches in the Favorites card. Jump to the action moves the panel to another favorite's game at its big moment, like the red zone, the bases loaded or a close finish, then back; it's off until you turn it on. Score banner, on to start, shows another favorite's score along the bottom for five seconds while one favorite's game is on, like "KC TD, 21-17".
- Put your own words on the panel from the Message card on the device page: a banner over the board for a few seconds ("Pizza's here!"), or a message card that takes turns with the scoreboard between games and steps aside when a game you follow goes live. Home Assistant can show a banner too, with the Message text entity or the show_message action.
- A panel with no team picked follows live games in every league, not only football, so a new panel on a weeknight in October shows the hockey, basketball and baseball games that are on. College basketball comes from the Top 25 games until you pick a team. Every 3 minutes the app's QR code comes back saying "Pick your team in the app"; on a single 64x64 panel the words and the QR code take turns.
- When nothing is live on a panel with no team picked, the board shows the games still to come today under "Later today", each with both logos, the start time and the TV channel, and then the latest final scores for every league it follows, not only football ("Yesterday's NHL scores"). A game drops off the list once it starts.
- When no game is left today, the "Next" card names the matchup as well as the time, like "Next: BOS at NYR Thu 6:00 PM".
- Between seasons the board shows a clock in your team's colors instead of "No upcoming game" or "No live games" for months. Under the time is the next game once it's on the schedule, like "Next: at PHI Mar 26 7:05 PM" (in the ticker on a single 64x64 panel), or else the date. Outside football, the clock comes up once the next game is more than 10 days away, so a football bye week never shows it. A panel with no team picked shows the clock in gray.
- After a power cut the panel waits for your router instead of asking you to fix the Wi-Fi. A panel that hasn't found its network 30 seconds after starting says "Waiting for" the network and "Just had a power cut? Routers take a few min", and only shows "Wi-Fi lost" with the app QR code after 3 minutes.
- A panel that runs hot, in a sunny window or a closed cabinet, dims itself a step at a time instead of cooking. A small thermometer pulses slowly in its top right corner, and every two minutes the bottom line says "Too warm, dimming". It goes back to your brightness as it cools. The device page says so too, and shows the chip temperature under Diagnostics. Home Assistant gets a Chip Temperature sensor.
- A panel that restarts twice in a row because its power dipped, as on a phone charger or a power supply too weak for it, keeps its brightness low so it stays on. A small plug pulses slowly in its top right corner, and every two minutes the bottom line says "Check power supply", until you press Clear on the device page.
- On a bar, hotel or dorm Wi-Fi that joins and then wants you to sign in on a web page, the panel says "Wi-Fi needs sign-in, use home or a hotspot" with the QR code for the app, instead of "Can't reach ESPN" forever. The panel can't sign in to those pages, so set it up on a home network or a phone hotspot. The device page says the same, and the message goes away by itself once scores come through.
- On a network that blocks time servers (some guest, office and school Wi-Fi), the panel now sets its clock from ESPN a few seconds after joining and shows today's games, instead of saying "Getting ready" all day. It switches to a time server's clock as soon as one answers.
- The installer and the updates moved to install.gameday-scoreboard.com, and the setup page to app.gameday-scoreboard.com/setup, which the QR code on the panel opens. One installer now covers the Game Day Scoreboard controller and any board on the MoonHub75 pinout: pick one panel or two, then click Install. After the install, give it a few more seconds and the same window asks for your WiFi. The early test controllers on the scoreboard75 pinout have their own installer, linked from the main page.
- The Device card on the device page has a Diagnostics section: why the panel last restarted and when (power on, restart, update, crash, froze or a power dip), any crash, freeze or power dip since it was plugged in, free memory, the Wi-Fi signal, the last read from ESPN and the firmware version and build. If the panel restarted on its own, this says why. Under Signal it draws the last day of Wi-Fi signal, says when the signal is weak, and counts Wi-Fi drops with the cause of the last one.
- Reset Wi-Fi keeps the saved networks. The panel restarts into setup for 15 minutes so you can give it a new network; unplug it, or let the 15 minutes run out, and it goes back to the networks it already knows. The setup screen takes a turn saying "Unplug it to rejoin saved Wi-Fi". Factory Reset still erases everything.
- The button on the controller resets Wi-Fi or the whole panel without the app or the device page, and nothing happens until you let go. Hold it: at 5 seconds the screen starts counting down, at 10 it says "Release to reset Wi-Fi", at 20 "Release to erase all" for a factory reset, and at 30 "Release to cancel". Before, a 10 second hold reset Wi-Fi while you were still holding it, and there was no factory reset on the button. Holding the button on a panel that's switched off turns it on, so you can see the countdown.
- When the panel can't reach ESPN, the device page now says the same as the panel, and its Up next list says "Not checked yet" for a favorite the panel hasn't read yet, keeping "No game scheduled" for when ESPN says there is none.
- In Live games, a change to the leagues, or to the favorites they follow, takes effect right away instead of leaving the old leagues' final scores up until the next check.
- If an update crashes as it starts and the panel goes back to the firmware it had, the panel remembers that version and doesn't install it on its own again, so it no longer restarts into the same bad update every night. A later release still installs, and Install on the device page still tries it by hand.
- When an update crashes as it starts and the panel goes back to the firmware it had, the device page says the update didn't take and which version the panel went back to.
- Home Assistant: new Game Live, Team Score and Opponent Score entities follow the game in Game Status, and the panel fires an `esphome.gameday_score` event on every score in that game and `esphome.gameday_final` when it ends, in every sport, so an automation can flash the lights when your team scores.
- The device page's link to an update's release notes opens that release on install.gameday-scoreboard.com/changelog.
- Accented letters in names, like the é in Atlético or the ñ in Peña, show in the pre-game ticker and the panel's other small text.

## v2026.10.0

- Pick a team from MLB, the NBA, the WNBA, men's college basketball, the NHL, MLS or the Premier League on the device page, and the panel follows it the way it follows football.
- Baseball shows the inning, the count, outs and the runners on a small diamond. Hockey and basketball show the period and clock, and the playoff series when there is one. Soccer shows the minute, stoppage time, the latest goal and red cards, and follows Premier League clubs into the Champions League, Europa League and Conference League and MLS clubs into the CONCACAF Champions Cup.
- Baseball celebrates runs and home runs, and hockey and soccer celebrate goals. Basketball only celebrates the win, since a basket every few seconds would keep the screen covered.
- Favorites hold up to 16 teams from any league, in priority order. Turn on "Only today's games" to cycle through just the favorites playing today; a new panel starts with it on. Buttons 1 to 4 on a WizMote still jump to the first four.
- Live games replaces Live NFL, Live college and Live anything. Pick the leagues on the device page. A panel set to one of the old live modes keeps working.
- Live games and the On now list on the device page include every Division I men's basketball game, not only the Top 25.
- Until you pick leagues, Live games follows the leagues of your team and favorites, and the device page now says so. After you pick by hand, "Back to automatic" returns to that. When nothing is live, the page says whether the panel is showing your team or recent final scores until a game starts.
- When two favorites play at once, a new panel alternates between them. A panel that was already set up keeps showing the higher one.
- The ticker switches on the device page have names that fit every sport, with a line under each saying what it shows. "Down and distance" is now "Game situation".
- Jacksonville State is JXST, ESPN's current abbreviation, in the device page's team picker and on the panel while it loads a newly picked team. It was JVST. A panel already following them keeps its team.
- Football works the same as before.
- New "Install updates automatically" switch on the device page and in Home Assistant, off unless you turn it on. With it on, the panel installs a new release between 3 and 5 AM, never during a live game it is showing.
- A panel nobody has picked a team for no longer quietly follows Dallas. It shows live games, and when nothing is on, the latest final scores and when the next game starts. A panel in My team or Favorites with Dallas picked keeps it. Until you pick a team, the app QR code comes back for 13 seconds every 3 minutes.
- When it starts up and joins Wi-Fi, every panel shows the QR code for the Game Day app, then its address, then your game. Turn off "Show how to connect when the panel starts" to go straight to the game.
- After you set up Wi-Fi, the panel sets its clock within a second or two instead of up to a few minutes, and says "Getting ready" until then instead of "No upcoming game".
- A panel that cannot reach ESPN says "Can't reach ESPN" instead of "No upcoming game", after a restart and after a team change. Favorites no longer sits on a blank board while reads fail.
- A panel that can't get back on Wi-Fi restarts itself after a minute instead of ten, and never while you are setting it up from the app. If the app hands it a wrong password during an outage, it goes back to the network it had.
- The panel remembers up to five Wi-Fi networks. Set it up on a phone hotspot for a tailgate or a bar and it still knows your home network when it gets back; it joins whichever saved network it can see, trying the last one that worked first. The device page lists them and can forget one. Reset Wi-Fi and Factory Reset still clear them all.
- Each panel's setup hotspot has its own name, like "Game Day 2f6a70", shown on the panel's setup screen, so two panels in one house are easy to tell apart.
- Long Wi-Fi names, and names with a curly apostrophe like an iPhone hotspot's, show correctly while the panel joins. Accented letters in names show too, instead of a box.
- A postponed, canceled or suspended game no longer shows as Final, and a suspended game no longer gets a WINS splash.
- A game whose kickoff time isn't set yet, like a college game two weeks out, shows "Sat TBD" instead of a made-up time like "Fri 11:00 PM", and the panel finds that game's scoreboard on the right day.
- Bowl and playoff games show their name, like "Rose Bowl" or "NFC Wild Card", at the start of the pre-game ticker and under the score on the device page.
- After you change teams, both logos are there when the scoreboard shows up, instead of popping in one at a time.
- The device page works better with a screen reader. Switches say whether they are on or off, the brightness and speed sliders, menus and team search have names, and the mode, league and picker tab buttons say which one is chosen.
- Live modes use much less data when nothing is on: the panel waits for the next kickoff instead of checking every 2 minutes. During a game it checks every 10 seconds, as often as ESPN updates, and when ESPN has trouble it waits longer between tries.
- Home Assistant: Game Status changes when a game starts, scores or ends instead of every few seconds, and the free memory sensors read every 5 minutes instead of every 30 seconds and are off on a newly added panel, so your history grows much more slowly.
- On the device page, quick taps on modes, leagues, favorites and switches no longer leave the page showing something the panel didn't save. In Favorite teams with no game ahead, the page says "None of your favorites has a game coming up".
- When the panel stops answering, the device page dims the board and says "Panel not answering since 9:41 PM" instead of only turning the dot grey. Reboot says the panel is restarting and the page reconnects on its own when it's back. Reset Wi-Fi and Factory reset say the panel is restarting into setup, where this page can't follow it.
- The device page's panel picker names the panel we ship: "One 128x64 panel", or two 64x64 side by side. Before, you had to pick "Two panels wide" for one panel.
- Built your own? The DIY installer at gamedayscoreboard.app asks whether you have one 64x64 panel or a 128x64 (or two 64x64 side by side) and installs the matching firmware, so a two-panel build starts on the whole board.
- The hidden demo (do=demo) is gone from the regular firmware.
- During a game the panel asks ESPN for just that game instead of the whole day's scoreboard, about a tenth of the data it downloaded before. The device page shows how much the panel has pulled from ESPN since it started, for anyone on a capped plan.
- The device page's header shows a GD mark instead of a football. The lines under the Live games and Favorite teams bars now name the settings that decide the behavior: Switch every, the favorites' slot order, and Alternate.
- A team logo that will not download is asked for less and less often, instead of every 15 seconds, and a logo that ESPN refuses waits much longer. The score keeps updating as before, and the logo shows up once a request goes through.

## v1.5.5

- Switching games no longer freezes the panel.
- A wrong Wi-Fi password in the app no longer leaves the panel offline.
- A Wi-Fi drop under 10 seconds no longer shows "Wi-Fi lost".
- The device page shows "data stale" when updates stop.

## v1.5.4

- A Game Day Scoreboard controller with a 128x64 panel now starts up using the whole panel. Before, a freshly installed or factory-reset panel drew the picture twice side by side (two setup QR codes) until you picked the panel size. DIY builds on a 64x64 panel are unchanged.

## v1.5.3

- The panel has your scoreboard up sooner after a restart or an update. It no longer starts Bluetooth on every boot, which slowed down joining your Wi-Fi. Bluetooth only comes on when the panel needs setting up. This replaces the v1.5.2 change, so the panel picks your strongest Wi-Fi access point again.
- Setting up a panel in the Game Day app, the list of Wi-Fi networks shows up right away instead of after about 10 seconds, and the panel shows the name of the network it is joining.
- "Switch every" goes down to 1 minute, and a new panel starts at 1 minute. Choosing 1 minute no longer puts the panel back in My team the next time it restarts.
- The panel's log no longer shows your Wi-Fi password after you set it up from the app.
- No more gray or white bar down the right edge of the panel. It was a scrollbar that should have been turned off in v1.4.1.
- Refresh Now works in Favorites mode. It re-reads the team on the board.

## v1.5.2

- The panel has your scoreboard up sooner after a restart or an update. It now rejoins the Wi-Fi access point it used last time, instead of spending about 8 seconds searching for networks first. A restart goes from about 17 seconds to about 8 before scores show.

## v1.5.1

- Adds firmware for the Game Day Scoreboard controller, and the installer at gamedayscoreboard.app now installs that version by default.
- Built your own panel on a MoonHub75 board? Install from the DIY installer at gamedayscoreboard.app/install/diy/ instead. Panels that are already set up keep updating over WiFi as before, each with the firmware for its own board.

## v1.5.0

- The panel gets to your scoreboard sooner after it starts. It checks for Wi-Fi and the time every half second instead of every five, and in My team it remembers your team's next game for a day, so it can skip a download on the way.
- The start-up screen now stays up, saying "Looking up scores", until your scoreboard is ready, for up to 10 seconds. You no longer see a board of dashes with "Loading" underneath first.
- Changing your team or the mode shows "Looking up scores" while the new game loads, instead of a half-empty board that says "Loading" or "No upcoming game".

## v1.4.5

- During Bluetooth setup the panel can now tell the Game Day app which Wi-Fi networks it can see, strongest first, so you can pick yours from a list instead of typing its name. The list needs an app version that asks for it; setup works the same as before either way.
- A panel that is not set up yet now says "Pick a team in the Game Day app or at" its address, instead of telling you to open its web page on your phone. Picking a mode or a favorite now counts as setting it up too, as does picking the team it already shows (Dallas out of the box), so the prompt goes away from the app, the page or Home Assistant.

## v1.4.4

- While the panel is waiting to be set up, or has lost its Wi-Fi, it now takes turns showing its message and a QR code. Point your iPhone camera at the code: it opens the Game Day app if you have it, or the setup page at gamedayscoreboard.app if you do not.
- A panel waiting to be set up says SETUP and points you at the Game Day app again, instead of switching to the hotspot instructions half a second later. The hotspot instructions still come round in turn, for setting it up without an iPhone.
- On two chained panels the QR code sits on the left with the words beside it, so nothing has to take turns.
- Once a new panel joins your Wi-Fi it shows the QR code for the app instead of a fast-scrolling address. The address still takes a turn when "Show address at boot" is on, split over two lines so it stays still, and holding the boot button shows the full address for 20 seconds. A panel that already has a team shows just its address at start-up, as before, with no QR code.
- Text on the setup screens no longer scrolls fast. The few lines that are too long to fit, like a long Wi-Fi name, now scroll slowly enough to read.
- Holding the boot button on a panel that is not set up yet no longer blanks the screen until a restart. Off Wi-Fi, the setup and Wi-Fi lost screens now always stay up.
- If handing the panel a new Wi-Fi password from the app fails, a panel that lost its Wi-Fi keeps saying so, instead of switching to the hotspot instructions.

## v1.4.3

- The firmware no longer names a specific controller board. It runs on any ESP32-S3 HUB75 controller wired to the MoonHub75 pinout, and the update manifest moved to firmware/moonhub75/. Panels on v1.4.2 or older will not see this update by themselves: install once over USB from gamedayscoreboard.app and updates resume from there.

## v1.4.2

- The panel now checks gamedayscoreboard.app for firmware updates instead of the old GitHub Pages address.
- New setup, privacy and support pages at gamedayscoreboard.app.

## v1.4.1

- The panel lights up whenever it has power. It no longer comes back dark because it happened to be off when the power went out.
- Turning the panel back on redraws the whole board. It used to return with only the ticker moving and the score, logos and clock still black.
- Changing the team or the mode turns the panel on, from the page, the app or Home Assistant. So do the four favorite buttons, and brightness up and night, on the remote.
- One consequence of always lighting up: a panel you switched off comes back on after a firmware update, and after the restart it does when it cannot find its Wi-Fi.
- A team logo that fails to download is asked for again a few seconds later, instead of leaving an empty square until you change teams.

## v1.4.0

- The panel now says "Wi-Fi lost, open the Game Day app" instead of leaving an old score on the screen, and Bluetooth switches back on so the app can hand it a new password. A panel that cannot get back on Wi-Fi restarts itself after ten minutes.
- When scores stop updating the ticker says how long it has been since the last one, instead of a bare asterisk that meant nothing.
- A college team in a favorite slot now finds its games. It was asking the NFL scoreboard.
- The boot screen shows an address you can actually type, and holding the boot button warns you before it erases your Wi-Fi, with five seconds to let go.
- "Switch every" can be set as low as 1 minute.
- After a game ends the panel moves on to the next one instead of sitting on a final, even when ESPN keeps reporting the finished game.
- The live modes show your team instead of an empty board when no game is on, and go back to live games the moment one starts.
- Refresh Now re-reads the schedule instead of only re-polling the game already on the board, so a game that moved, was postponed or has finished shows up as soon as you press it. For the first six hours after a restart the button did nothing at all.

## v1.3.8

- After connecting, the panel points at the Game Day app first and shows its address as the fallback. Holding the boot button still shows the address.

## v1.3.7

- Fixes the restart loop from v1.3.0 onwards. Bluetooth now runs only while the panel has no Wi-Fi (first setup, or after Reset Wi-Fi) and switches off once it is connected, so scores and updates have their memory back.

## v1.3.5

- The panel shows "Setup, open the Game Day app" while it waits to be set up over Bluetooth, and "Joining Wi-Fi" while it connects, instead of sitting on the boot screen.

## v1.3.4

- Fixes panels restarting every minute after the Bluetooth update. Bluetooth and secure-connection buffers now live in the larger PSRAM, so score fetches and update checks have room again.

## v1.3.3

- After Reset Wi-Fi (button or the 10 second boot hold), the panel now offers its hotspot and Bluetooth setup within a second of restarting instead of a minute later.

## v1.3.2

- Hold the boot button for 10 seconds to reset Wi-Fi. The panel forgets its network and restarts into setup mode; team, favorites and the rest of your settings stay. Shorter holds still show the page address.

## v1.3.1

- Reset Wi-Fi button on the page and in Home Assistant. The panel forgets its network, restarts, and waits for setup from the app over Bluetooth or through its hotspot.
- Factory reset button. Erases everything the panel remembers, including the team and favorites, then restarts.

## v1.3.0

- Set up Wi-Fi from your phone over Bluetooth. The panel advertises while it has no network; the Game Day iPhone app finds it and sends your Wi-Fi details. The hotspot and captive portal still work as before.

## v1.2.0

- New "Favorite teams" mode. Set up to four favorites on the page (the same slots the remote buttons use), and the panel cycles through their next games. When one of them is about to kick off, the panel locks onto that game and follows it like My team does, then goes back to cycling after the final.
- Lock-on time (default 15 minutes before kickoff) and how long the final stays up (default 30 seconds) are adjustable from the page.
- Two favorites playing at once: the panel sticks with the one higher in your list, or alternates between them if you prefer.
- The Favorites card has arrows to reorder the slots. In Favorite teams mode the order is the priority.
- Up next lists every favorite's next game while this mode is on.
- A WizMote button press in this mode jumps to that favorite and stays in the mode.

## v1.1.6

- Installer page and README no longer name browsers. No change to the firmware.

## v1.1.5

- Installer page wording under the demo video. No change to the firmware.

## v1.1.4

- The installer page plays the demo, and the README shows a touchdown, so you can see what you're getting before you flash. No change to the firmware itself.

## v1.1.3

- The device page no longer offers to install a version older than the one running (the panel treats any different version as an update; the page now checks which way).
- The Discovery toggle in the Remote card no longer picks up a phone browser's default button styling.

## v1.1.2

- The device page's cards flow in two columns with no gaps: a short card no longer leaves a hole beside a tall one.

## v1.1.1

- The possession marker is a gold underline under the team with the ball (under the score on a single panel), so it visibly jumps from one side to the other. The first cut of it was two dots in the middle that barely moved.

## v1.1.0

- Fireworks. Touchdowns and the win now set off fireworks on the panel behind the splash text, in the team's color. Field goals and extra points keep the quick color flash.
- Possession is a gold underline under the team with the ball. Team names stay in their own colors instead of turning gold, which read like the teams had swapped.

## v1.0.1

- The firmware box shows the version that's actually running after an update, without a manual refresh.
- Cards on the device page no longer stretch to match their neighbour, so Remote is as tall as its contents.

## v1.0.0

- First full release. One firmware for one or two panels, installed from the browser, with the team, layout and every other setting on the panel's own page. No Home Assistant needed.
- Next-game card with the line, TV and kickoff; live scoreboard with clock, down and distance, possession and timeouts; full-screen celebrations; a final that lingers, then the next game.
- Device page: mirrors the panel and its celebrations, lists the next three games, holds favorites for a WizMote remote, live modes that follow any game in progress, and updates the firmware over WiFi.
- Since v0.8.4: the installer pins its loader with an integrity hash and describes the current setup flow; the firmware box no longer reads "unknown" after a reboot (the first update check ran before the clock was set); Check for updates stays quiet during an install.

## v0.8.4

- A Setup card gathers the things you set once: the matrix pictures, the timezone, and the startup line, now labelled "Show the page address when the panel starts" with a note on what it does. Device is back to firmware, refresh, reboot and diagnostics.

## v0.8.3

- The mode picker is a row of buttons above the team bar: My team, Live NFL, Live college, Any live game. In a live mode the team bar becomes a one-line explanation with a small "switch every N min" field instead of the big slider.
- Hidden things on the page now stay hidden. A styling slip let some hidden rows show anyway, which is why the rotation slider was always there.
- Release notes on the device page are a bullet list again instead of one run-on paragraph. The page fetches the full notes from GitHub when it can and falls back to the short summary in the manifest.

## v0.8.2

- The board fills in right after boot again. Since v0.8.0 the season schedule for "Up next" was downloaded before the game, which held the board on "Loading" for up to half a minute. The game comes first now and the list follows a moment later.
- The page reloads itself after an install again. It was waiting for a version field the device no longer sends in the plain state, so it sat on "Installing" after the panel had already rebooted.
- A hidden demo for showing the panel off without a live game: POST /gameday/action?do=demo plays a scripted game with real splashes for about 50 seconds, then live data resumes.
- The "Preview setup screen" button is gone from the device page. The boot button still shows the address on a long press.

## v0.8.1

- Ready for ESPHome 2026.9: the timezone picker and the "Connecting to" screen use the new APIs, and the firmware still builds on 2026.8. No visible change.

## v0.8.0

- "Up next" on the device page: the three games after the one on the board, with the opponent's logo, home or away, kickoff in your timezone and the TV network when ESPN lists one. Refreshes with the schedule every 6 hours.
- The page now celebrates too. When the panel splashes a score, the same text flashes over the board on the page in the team's color.

## v0.7.2

- The Power switch and Brightness now take effect at boot. A panel that was switched off before a power cycle came back lit at a default brightness with the page showing it off, and turning it on jumped to your brightness setting. Both are applied as soon as the display starts.

## v0.7.1

- A panel that already has a team no longer sits on the setup screen for 45 seconds after every boot. It shows its address for 3 seconds and goes straight to the scoreboard. A new panel keeps the long setup screen, and it disappears the moment a team is picked.
- New "Show address at boot" toggle on the Device card, for skipping even the 3 seconds.

## v0.7.0

- The device page talks to the scoreboard directly instead of going through Home Assistant style entities, so it is faster to react and no longer limited by the 255-character cap those entities had. Nothing looks different; team changes, favorites, timezone and toggles all land the same way.
- Slimmer in Home Assistant: the page-only settings (favorites, timezone, ticker toggles, opponent splashes, rotation, panel count, preview button, the raw Game sensor) no longer appear as entities. Team, Mode, Power, Brightness, Scroll Speed, Select Page, Game Status, Last Play, Firmware, Refresh Now, Reboot and the WizMote switches stay.

## v0.6.0

- One firmware for both layouts. The installer has a single Install button, and a Panels card on the device page shows two pictures: click the one that matches your matrix (one 64x64 panel, or two side by side) and the panel restarts using it. A fresh install starts on one panel, so the setup screen is readable on any matrix.
- If you were on the two-panel build before this update, the panel comes up on the left panel only until you click the two-panel picture once. It remembers after that.
- Team logos use ESPHome's current image platform (no change on the panel, just quieter builds).

## v0.5.3

- The network name is gameday-xxxxxx.local again, with the panel's own six-character suffix, so two panels on one network never collide. The setup screen and the ticker hint show the exact name.
- Check for updates no longer pops a message when there's nothing new; the firmware row says so.

## v0.5.2

- The panel is now reachable at gameday.local (no more six-character suffix in the name).
- The setup screen reads like instructions: "On your phone, open gameday.local, or 10.10.10.97, then pick your team", and the hotspot screen says a setup page will open after joining. The ticker hint says the same until a team is picked.

## v0.5.1

- The setup screen shows the address itself in the larger font ("http://10.10.10.97", or just the address on a single panel) with "pick your team here" under it, so nothing important scrolls.
- A "Preview setup screen" button on the Device card plays the three setup screens on the panel (hotspot, connecting, address) without touching WiFi.

## v0.5.0

- Check for updates now answers. The button reads "Checking" for a few seconds and then the page says "You're up to date" or "Update available", instead of quietly doing nothing when there's no newer version.
- A real setup screen at boot. It says "Join WiFi: Game Day Scoreboard" while the hotspot is up, "Connecting" with the network name once credentials are saved, and "Open http://<address> to pick your team" for 30 seconds once it's on WiFi, with a progress bar while it works.
- Until a team has been picked once, the ticker starts with "Setup: http://<address>" so a new panel tells you where its page is.
- Hold the controller's boot button for 1.5 seconds and the address screen comes back for 15 seconds.

## v0.4.3

- The clock on the panel now comes from ESPN's raw clock and period instead of their pre-formatted text, which lagged a poll or two behind the down and distance. Everything on the board updates together.

## v0.4.2

- Switching teams is fast now. The panel shows the new team's name and logo immediately and fills in the game a second later, and the old opponent's logo clears instead of lingering.
- Logos come from ESPN already shrunk to 64 pixels (about 3KB instead of up to 95KB), so they load in well under a second and no longer stall the display while decoding.

## v0.4.1

- After an update from the device page, the page reloads within a few seconds of the panel coming back instead of up to 45 seconds later. It now watches the running version number rather than waiting to see the connection drop.

## v0.4.0

- WizMote remote support. Turn on discovery in the Remote card, press any button on the remote, and it's paired. ON and OFF control the panel, the brightness buttons work, NIGHT dims it.
- Four favorite teams. Set them in the Favorites card; buttons 1 to 4 on the remote switch the panel to that team (and back to My team mode if it was showing live games).

## v0.3.0

- Live game modes. A new Show dropdown on the device page: My team, Live NFL, Live college, or Live anything. In a live mode the panel picks a game in progress at random, follows it, and jumps to another when it ends or when the "switch games every" timer runs out (2 to 30 minutes, default 5).
- In live modes both teams get scoring splashes with their abbreviation, and the winner gets the final splash.
- The device page uses the width of the screen: bigger board and side-by-side settings on desktop.

## v0.2.5

- After installing an update from the device page, the page now reloads itself as soon as the panel is back, instead of waiting on the slow reconnect.
- The Time card is one line: the zone the panel is using and where it came from. The dropdown only appears if you ask to choose manually.

## v0.2.4

- The timezone now sets itself from whatever browser opens the device page. Picking a zone by hand turns that off so your choice sticks; the "Set from this browser" toggle in the Time card turns it back on.
- Shorter timezone list (US, Canada, Mexico, UK, Central Europe, Australia, UTC) and the stray "Display name" entry is gone.
- Removed the "Game clock in the ticker" toggle. The clock has its own row on the panel.

## v0.2.3

- A proper timezone list: all of North America plus the common zones worldwide.
- The device page notices the timezone your browser is in and offers it with one tap when the panel is set to something else.
- The Team and Timezone dropdowns show their real values after a reboot. A code-generation slip had wired the stored team into the Timezone dropdown and left Team blank, so the page said "No team chosen" even though the panel was following the right team.

## v0.2.2

- Fixed every control on the device page. ESPHome 2026.8 changed how its web server names entities, so team changes and toggles were silently failing with a 404. They work now.
- Over-the-air updates. The panel checks this project's releases every six hours. When a newer version exists, the Device card shows an Install button and the update runs over WiFi.
- Added a Check for Updates button.
- Every HTTPS request, including firmware downloads, is now certificate-verified.

## v0.2.1

- The team chooser has an "On now" tab: today's NFL and FBS games straight from ESPN, live games first. Tap the side you want to follow.
- Control requests from the page retry once and report the HTTP status if they fail.

## v0.2.0

- New device web page: a live board that mirrors the panel, a team chooser with logos and search, and settings grouped in plain language. Replaces the stock ESPHome entity list.
- The stored team and timezone are published again after the network comes up so the page shows the right values after a reboot.

## v0.1.3

- Kept the game clock on one line. "12:34 - 2nd" was wrapping onto the down and distance row.

## v0.1.2

- ESPN is polled every 5 seconds during a game.
- Two-panel layout: down and distance under the clock (red in the red zone), records under the logos, abbreviations in team colors with the team holding the ball in gold.
- The ticker sits on the very bottom row with a clear gap above it.

## v0.1.1

- Game clock and quarter shown in large type under the scores during the game.
- Fetching moved to its own task so the ticker keeps scrolling during downloads.
- Polling every 10 seconds during a game.
- No more reboot after 15 minutes without a Home Assistant connection.
- College teams labelled NCAAF in the team list.

## v0.1.0

- First release. Standalone football scoreboard for HUB75 LED matrix panels: flash from the browser, join WiFi, pick a team on the device page, and the panel follows the game from ESPN with no Home Assistant needed.
