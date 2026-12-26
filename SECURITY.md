# Security

## Reporting a problem

Report it privately on GitHub: open the repo's **Security** tab and choose
[Report a vulnerability](https://github.com/gameday-scoreboard/gameday-scoreboard/security/advisories/new).
Only the maintainers see the report. Please don't open an issue or a pull
request for it, since both are public right away and panels in people's
homes take time to update.

Say which firmware version and board you used (the Firmware row on the
panel's page), what someone could do with it, and the steps to see it
happen. Leave out Wi-Fi passwords and anything else private.

Anything that isn't a security problem goes in
[an issue](https://github.com/gameday-scoreboard/gameday-scoreboard/issues/new/choose).

## What the panel trusts

The panel is a score display, and it treats the home network it is on as
trusted. The device page is open, updates over the network have no
password and the ESPHome API has no key. That is deliberate, and the
README says why under [On your network](README.md#on-your-network). So
these aren't vulnerabilities:

- Someone already on your Wi-Fi can open the panel's page, change its
  settings or update it.
- Someone can do the same from the internet after a port was forwarded to
  the panel. It isn't made for that; don't forward one.

A way in from outside that network is one. For example:

- A website that changes or reads a panel through the browser of someone
  at home.
- An answer from a server the panel reads (scores, logos, weather, the
  update manifest) that crashes it or runs code on it.
- Someone within Bluetooth or Wi-Fi range, but not on the network, who
  takes over a panel or learns the Wi-Fi password.
- A way to change the released firmware, the update feed or the installer
  site without being a maintainer.

## Versions

Fixes go into the next release. Panels get them from the device page, the
Game Day app or, with it switched on, automatic updates. Older releases
don't get fixes of their own.
