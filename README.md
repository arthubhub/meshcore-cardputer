# MeshCore for the M5Stack Cardputer ADV

[![English](https://img.shields.io/badge/lang-English-blue.svg)](README.md)
[![Français](https://img.shields.io/badge/lang-Fran%C3%A7ais-lightgrey.svg)](README.fr.md)

A standalone [MeshCore](https://github.com/meshcore-dev/MeshCore) firmware for the M5Stack Cardputer ADV
fitted with the Cap LoRa-1262. Your Cardputer becomes a self-contained mesh messenger: you type and read
messages on its own keyboard and screen, check your position on the built-in GPS, find your contacts with
a compass, search for the repeaters within radio range, and browse offline maps stored on a microSD card, where
you can also follow the route a received message took — no phone required.

If you would rather use the official MeshCore app, the same image also contains the stock companion
firmware. Switching to "phone mode" is a single menu entry, and pressing **esc** three times brings you
back (if the keyboard ever stops answering, typing `boot standalone` in a serial terminal does the same). Both modes
share the same radio identity, so the rest of the mesh sees a single node.

The interface is in English by default; French is one setting away (*Settings → Language / Langue*).

**First start.** A new Cardputer asks for its language, finds where it is from the GPS (or lets you pick your area
from a list), and suggests the legal radio preset, time zone and summer time for that place; you check and change
them, type your name, and can take a two-minute tour of the keys. Both come back from *Settings → First-start setup*
and *Settings → Tour of the keys*. Ask the people around you which radio preset they use: the suggestion is only a
starting point.

**Getting around.** The home screen is a dashboard followed by one page per part of the Cardputer (messages, contacts,
GPS, map, nearby repeaters, packet log, settings): **,** and **/** slide from page to page, **Enter** opens, and **.**
lists them all. The letters shown on each page (M, C, G, K, N, P, S) open their part directly, as before.

**Packet tracer** (page *Packet tracer*, or **T**). Every route heard is drawn live: the repeaters and senders of the
last 20 minutes, linked hop by hop, from green (little used) to red (busy). It starts blank and empties again on a quiet
mesh. **V** switches between a map (nodes at their position, when known) and a flow from the senders on the left to you
on the right; **,** **/** select a node to see how much it relayed.

**Tagging people.** In a conversation, type **@**: a list of your contacts and of the people who wrote recently
appears and narrows as you type; press **Enter** to tag the highlighted name. A message that tags you stands out in
orange and notifies you like a private message, even on a busy channel. Tags use the same `@[name]` form as the
MeshCore phone app.

**Radio settings outside Europe.** *Settings → Radio preset*, then **Enter**, lists the presets of the MeshCore app
for the USA, Canada, Australia, New Zealand, Brazil, Thailand, Vietnam and several European countries. Your Cardputer
only talks with nodes on the same preset: ask your local mesh which one it uses. *Custom…*, at the end of the list,
sets the frequency, bandwidth, spreading factor and coding rate by hand. The Cap LoRa-1262 is built for 868–923 MHz;
the screen warns when a custom frequency is outside that band (the range will be short).

**Themes.** *Settings → Theme* switches between Dark (the default), Light (for sunlight), High contrast, Night (red
only, keeps your night vision) and Amber. You can add your own: a small text file of colours in a `themes` folder on
the microSD card ([docs/themes](docs/themes/README.md) explains the format and has two examples).

**Handy in a conversation.** Under your channel messages, *sent · 3 rpt* tells how many repeaters were heard
passing it on (no extra radio traffic). While you type, the right of the line shows how long the message will take on
air. **Tab** shortens a long message (tomorrow → tmrw). Commands start with **/**: `/me waves`, `/msg Bob hi`,
`/join #hiking`, `/leave`, `/who`, `/nick NewName`, `/roll 2d6`, `/flip`, `/poll Lunch? pizza | sushi` (answers are counted
under the poll); `/help` lists them, `//` sends a text starting with a slash.

**Replies in a keystroke.** Select a message (**Fn+;**) and press **1**–**4** to answer *+1*, *<3*, *ok* or *lol*:
the reaction shows as a small badge under that message (the phone app sees an ordinary short message). `/q` opens ready-made
replies that fill themselves in: *On my way, about 12 min* uses the distance to your contact, *I'm here* your position,
*All good at 15:00, battery 82%* the time and battery. Add your own with `/q+ text` (with `{pos}`, `{batt}`, `{time}`,
`{eta}`, `{name}`) and remove them with `/q- number`. `/meet by the fountain` sends a meeting point at your GPS position;
open a meeting point (or any message with a position) to see how far it is, which way, and how long the walk takes.
`/expire 24h` makes a conversation's messages vanish from this Cardputer after 24 hours (also `30m`, `1h`, `7d`;
`/expire off` keeps them again); the title then shows *(24h)*. It only erases them here, not on the other person's
device.

**Time, sun and place.** The clock follows summer time by itself (*Settings → Summer time*: Europe, North America or
off; the time zone is your winter time). The GPS screen (scroll down) shows today's sunrise and sunset and how far a
magnetic compass points from true north. *Settings → Precision* rounds every position you send (adverts, `/meet`,
"send my position") to about 100 m or 1 km. The *Nearby repeaters* page shows the farthest node heard directly today, and a
banner celebrates a new distance record.

**Around you.** `/geo` joins the channel of your area (its name is the area's geohash, for example `#u09tv`, about
5 km across; `/geo 4` for about 30 km, `/geo 6` for about 1 km): anyone nearby, phone app users included, can join it.
*Settings → Auto share* sends your position every 15, 30 or 60 minutes while you move (never while you stay put).
In a message's details, **M** plays it in Morse.

**Help everywhere.** **Fn+H** on any screen lists its keys. On a message's route map, only the points of the route are
drawn, each with its name, so the route stays readable on a busy mesh. When the battery is empty, the Cardputer saves
everything and goes to sleep before it can lose data; charge it, then press the side button.

**Silent mode** (*Settings → Silent mode*) keeps the Cardputer running without lighting up its screen: *for me only*
wakes it just for private messages and messages that tag you, *on* never wakes it nor beeps. Messages still arrive and
are counted; a bell in the top bar shows the mode.

<table>
<tr><td align="center" width="33%"><img src="docs/images/readme_en_home.png" alt="Home: latest messages and neighbours" width="100%"><br><sub>Home: latest messages and neighbours</sub></td><td align="center" width="33%"><img src="docs/images/readme_en_chat.png" alt="Chat with delivery receipts" width="100%"><br><sub>Chat with delivery receipts</sub></td><td align="center" width="33%"><img src="docs/images/readme_en_gps.png" alt="GPS status" width="100%"><br><sub>GPS status</sub></td></tr>
<tr><td align="center" width="33%"><img src="docs/images/readme_en_compass.png" alt="Compass pointing to a contact" width="100%"><br><sub>Compass pointing to a contact</sub></td><td align="center" width="33%"><img src="docs/images/readme_en_map.png" alt="Offline map with contacts" width="100%"><br><sub>Offline map with contacts</sub></td><td align="center" width="33%"><img src="docs/images/readme_en_settings.png" alt="Settings, with the language switch" width="100%"><br><sub>Settings, with the language switch</sub></td></tr>
</table>

<sub>Screenshots from the PC simulator (`make -C app/sim readme-images`), which runs the same interface code as the device. The map uses synthetic test tiles.</sub>

## What you need

- an **M5Stack Cardputer ADV** (the original Cardputer is not supported yet);
- the **Cap LoRa-1262**, with its antenna screwed on *before* you power up — transmitting without an
  antenna can damage the radio;
- optionally, a **microSD card** (FAT32) for backups and offline maps.

No Cap at hand? The `cardputer_adv_demo` build runs the whole interface on its own, with simulated
contacts that chat back and a simulated GPS walk.

## Installing

Ready-to-flash images are attached to each [release](../../releases). Each file is a full image to be
written at address `0x0`:

| File | What you get |
| --- | --- |
| `cardputer_adv_dual` | **recommended** — keyboard messenger with offline maps, plus phone mode |
| `cardputer_adv_standalone` | keyboard messenger only |
| `cardputer_adv_standalone_map` | keyboard messenger with offline maps |
| `cardputer_adv_companion_ble` | phone mode only (official MeshCore companion) |
| `cardputer_adv_demo` | demo without the LoRa Cap |

The simplest route is a browser-based flasher such as
[ESPConnect](https://thelastoutpostworkshop.github.io/ESPConnect/). From a terminal:

```bash
esptool.py --chip esp32s3 write_flash 0x0 cardputer_adv_dual.bin
```

The standalone, map and demo images are also laid out for M5Launcher, which gives them all the free
flash for message history. A detailed,
step-by-step guide (in French) is in [`app/FLASH.md`](app/FLASH.md).

## Building from source

The project uses [PlatformIO](https://platformio.org/). MeshCore is pulled in as a git submodule, so
remember to clone recursively:

```bash
git clone --recursive <repository-url>
cd <repository>
pio run -e cardputer_adv_dual_standalone -e cardputer_adv_dual_companion
python3 tools/make_dual.py          # writes .pio/build/firmware-dual.bin
```

Flash it and open the serial monitor:

```bash
pio pkg exec -p tool-esptoolpy -- esptool.py --chip esp32s3 -b 921600 write_flash 0x0 .pio/build/firmware-dual.bin
pio device monitor -b 115200
```

The log is designed to make field debugging painless: the boot log is replayed as soon as a monitor
connects, a one-line status report is printed every ten seconds, and the standalone firmware has a small
console — type `help` to list its commands (raw keyboard events, raw GPS sentences, I2C scan, and so on).

If you forgot `--recursive`, run `git submodule update --init` before building.

## Testing without hardware

Most of the code can be exercised on a regular Linux machine:

```bash
make -C app/sim -j8 test run
```

`test` runs the keyboard, GPS and I/O-expander drivers against software models of the actual chips,
including the awkward cases: a GPS talking at an unexpected baud rate, a keyboard controller that loses
its configuration after a power glitch, a full event FIFO. `run` replays scripted user sessions through
the real interface and saves screenshots in `app/sim/build/`. Each session runs twice: once with keys
injected directly, once with every key press going through the emulated keyboard controller.

`make -C app/sim wire` compiles MeshCore's real network code on the PC, unchanged, and makes nodes and a repeater
talk over a simulated radio: packets with a region, IDs of 1 to 3 bytes, messages finding their route. It needs the
libraries PlatformIO installs (`pio pkg install -e cardputer_adv_standalone`).

The radio, the audio codec and the battery are not emulated; those still need a real device.

## Project layout

```
meshcore/            official MeshCore, as a git submodule pinned to a release
meshcore_base.ini    MeshCore's shared build settings (generated, do not edit)
platformio.ini       the firmware variants we build
variant/             board support: display, serial logging, dual-boot switching, partition tables
app/                 the keyboard interface, the portable drivers and the PC simulator
boards/              PlatformIO board definition
tools/               dual-image builder, offline-map converter, MeshCore update and roadmap scripts
docs/                roadmap and README screenshots
```

None of our code lives inside MeshCore, and MeshCore itself is never modified. This keeps upgrades
cheap: moving to a new MeshCore release is a matter of pointing the submodule at another tag.

## Staying up to date with MeshCore

Official MeshCore releases are published as `companion-vX.Y.Z` tags; their `main` branch follows those
releases, while day-to-day development happens on `dev`. This project tracks releases only.

To upgrade by hand:

```bash
python3 tools/update_meshcore.py --dry-run   # which release, and which of our dependencies changed
python3 tools/update_meshcore.py             # move to the latest release (or name a specific tag)
```

Then rebuild every environment, run the simulator, test on a device and commit `meshcore` together with
`meshcore_base.ini`.

There is also a scheduled GitHub workflow, *MeshCore update*, that does all of this every Monday. When a
new release is out, it prepares the upgrade on a separate branch and runs the full set of checks: every
firmware must build, stay within the memory budget and fit its flash partition, and every driver test and
interface scenario must pass. If anything fails, `main` is left untouched. If everything passes, it opens
a pull request so you can flash the result and try it before merging — or, if you set the repository
variable `MESHCORE_AUTO_MERGE` to `true`, merges it straight away (never across a major version bump).

For the workflow to push branches and open pull requests, enable *Read and write permissions* and
*Allow GitHub Actions to create and approve pull requests* under *Settings → Actions → General*.

## Offline maps

Maps are stored on the microSD card as raw tiles the Cardputer can draw without decoding. The converter
in `tools/tiles/` builds them from an MBTiles file (for instance one exported from QGIS) or from a tile
server whose terms allow offline use. Note that the public OpenStreetMap tile servers do not. See
[`tools/tiles/README.md`](tools/tiles/README.md).

## Roadmap

What comes next, with a priority and a size for every item, is in [`docs/ROADMAP.md`](docs/ROADMAP.md):
signal finding, range tests, syncing phone mode with keyboard mode, power saving and more. Each release
also lists the items completed since the previous one.

## Credits

Built on [MeshCore](https://github.com/meshcore-dev/MeshCore) by the meshcore-dev team, and on M5Stack's
M5Unified and M5GFX libraries. The keyboard layout follows M5Stack's M5Cardputer library.
