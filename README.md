# ds5pad: the DualSense controller on PS3, over USB and Bluetooth

A system (VSH) plugin for a PS3 with Cobra CFW. Each DualSense becomes a virtual PS3 controller, PS button included.
Tested on a CECHC04 (4.93 CEX, Cobra 8.5): the PS button works in the XMB, and the controller works in games.

## What it does
- All buttons, both sticks, analog L2 and R2, and the **PS button**.
- Options = START; Create or a touchpad click = SELECT.
- Motion sensors (the signs of the axes still need checking on a console).
- The light bar and player LEDs show the controller number. Up to 4 controllers, DualSense Edge included.

## What it does not do
- Rumble from games: it is not known yet where a plugin can receive it.
- Over Bluetooth: no motion, no lights.
- Adaptive triggers, speaker, microphone: PS3 games do not know them.
- Pressure-sensitive face buttons: the DualSense does not measure pressure, so a press reads as full.

## Install
1. Copy `ds5pad.sprx` to `/dev_hdd0/plugins/` (FTP, for example webMAN MOD).
2. Add the line `/dev_hdd0/plugins/ds5pad.sprx` to `/dev_hdd0/boot_plugins.txt`.
3. Restart the console.

To remove it, delete that line and restart.

Safety net: at start the plugin writes `/dev_hdd0/tmp/ds5pad.boot` and deletes it after 10 quiet seconds. If the file is already there at start, the previous start did not finish, so this time it does nothing; the next start tries again.

## Bluetooth
The PS3 pairs with a DualSense by itself but loses the PS button. The plugin reads the full report from kernel memory (4.93 CEX only, read only) and adds the button through a virtual controller. The method was found by the [domyno6773/DualSense-PS3](https://github.com/domyno6773/DualSense-PS3) project; the code here was written separately.
- Real controller on number 1: it works directly, the plugin only adds PS.
- If a game does not accept it: Accessory Settings > Reassign Controllers, put it on 7. The virtual one becomes 1 and the game gets everything from it.
- Log: `/dev_hdd0/tmp/ds5pad.txt`.

A USB-only version: `ds5pad-usb-only.sprx`, source in `source-usb-only/`.

## Build and test
`build.sh` in a Linux shell (WSL works) with ps3dev / PSL1GHT. `tests/test_ds5.c` checks the report translation on a PC.

The code was written from scratch; from other projects only information about the system interfaces was used.

## License
MIT, see [LICENSE](LICENSE).
