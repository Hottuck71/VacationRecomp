# What's different about Go Vacation

VacationRecomp is Party9Recomp's launcher and runtime (itself PartyRecomp's and ResortRecomp's), moved to Go Vacation
(USA, SGVEAF). It is a different studio's engine, on Nintendo's SDK. This page is what had to change, and where.

## RSO modules

`main.dol` is small (1.5 MB): the SDK, the disc loader and a list of functions it offers. The rest is 30 modules packed
in `files/BIN000.DAT`: the resorts (`main`), the menus (`select`), the villa, the clothes, and one for each of the bigger
activities. The game unpacks one at a time to the same address
(0x8020DD60, the bottom of the free memory once `main.dol` has started) and has the SDK link it (`RSOLinkList`).

- The launcher unpacks them, does the linking itself (relocations, the imports from `main.dol` by name), and translates
  each for that address: `native/launcher/builder.cpp`, or `scripts/rel_build.py` by hand.
- The game's own linker still runs, since the modules' data needs it; the runtime only watches it, to know which
  module's translation the next call belongs to (`native/src/rel.c`).
- **Small data.** The modules reach some variables of `main.dol`'s through r13 and r2 (relocation type 109,
  `R_PPC_EMB_SDA21`). The builders write the register into the instruction as the game's linker does; without it Havok,
  the physics library, failed its own start-up check and the game crashed once a Mii was chosen.
- **Size.** Together the modules are 35 times `main.dol`'s code. Only functions something can reach keep an entry of
  their own, and they're compiled for size, which makes a 320 MB program instead of one over a gigabyte.

## Addresses

Found again in `main.dol` by matching function bodies against Mario Party 9's and Wii Sports Resort's
(`scripts/port_addresses.py`), and by hand: `native/replacements.txt`, the `#define`s at the top of `native/src/audio.c`
and `fake_remote.c`, and the hooks in `native/src/main.c`.

## The graphics FIFO

The menus draw from display lists recorded with the whole buffer as their size, which puts the FIFO's end before its
start. The write gatherer used to wrap whenever it was past the end, so those lists came out empty and the menus had no
pictures. It wraps only when it reaches the end itself, as the hardware does.

## The Nunchuk

The whole game is played with a Nunchuk, so the stand-in remote has one plugged in from the start (N, or `--nunchuk 0`,
takes it out). Its readings are sent encrypted, as a real one's are, for the game's WPAD library to decode with the
tables in its channel block: 0xB1C and 0xB24 here, 8 bytes further on than in Wii Sports Resort.

**Jumping** is B held and both hands raised. The stand-in shakes both hands in step, up and forward, about five times a
second (`shake_wave` in `fake_remote.c`); a shake forward and back alone, or the hands out of step, did nothing.

## The MotionPlus video

The menu's video about attaching a MotionPlus is a second program on the disc (`files/sys/mpls_movie/player.dol`), which
plays it and starts the game again. It isn't translated, so choosing it goes straight back to the title.

## What has been tested

Played by test scripts on this build: the title, the menus, registering a Mii, the Marine Resort's introduction, walking,
running and swimming in every direction, jumping the barriers, getting on a marine bike, riding, steering and jumping on
it. Saving, exporting and importing a save. Gamepads, with a virtual pad. Online: two players through a relay, 0 desyncs.

Not yet tried: playing with a real Wii Remote and Nunchuk or Joy-Cons, the other three resorts, most activities, and the
Wii Balance Board (not supported).
