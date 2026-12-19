# VacationRecomp

Play **your own copy** of Go Vacation on a Windows 10 or 11 PC, as a native PC program: real Wii Remotes and Nunchuks
(pointing without a sensor bar on a Wii Remote Plus), Nintendo Switch Joy-Cons, gamepads, the keyboard and the mouse,
up to four players, and online play with friends.

By **Lane Carle (crazyman12)**. Built on [SportsRecomp](https://github.com/Hottuck71/SportsRecomp), [ResortRecomp](https://github.com/Hottuck71/ResortRecomp),
[PartyRecomp](https://github.com/Hottuck71/PartyRecomp) and [Party9Recomp](https://github.com/Hottuck71/Party9Recomp): the same launcher and
runtime, moved to Go Vacation. All of them install and update from [RecompHub](https://github.com/Hottuck71/RecompHub).

> **VacationRecomp contains no part of the game.** No code, no graphics, no sound, nothing made from them, in this
> repository or in its downloads. Each player provides their own Go Vacation disc, and the launcher translates and
> builds that copy into a PC program **on their own PC**. Go Vacation is © Bandai Namco. VacationRecomp is not made,
> sponsored, or endorsed by Bandai Namco or Nintendo.

**Status: early version (0.1.0).** The game builds, boots and plays: the title, menus, Mii registration, and the Marine
Resort, walking, running, swimming, jumping and riding a marine bike, with sound, saving, and online play (0 desyncs in
testing). The other three resorts and the 50-odd activities haven't been played through yet. See
[docs/GO-VACATION.md](docs/GO-VACATION.md) for what has been tested and what hasn't; please report anything that goes
wrong.

## Playing

1. From [Releases](../../releases), download **`VacationRecomp-<version>-Setup.exe`** and run it (it asks where to
   put VacationRecomp), or download the `.zip` and unzip it yourself. Allow about 6 GB once set up, not inside
   Program Files. Windows may warn about an unknown program: "More info", then "Run anyway".
2. You need: your own **Go Vacation (USA, SGVEAF)** as a disc image you made from your disc (`.iso`,
   `.rvz`, `.wbfs` or `.nkit.iso`), and [Dolphin](https://dolphin-emu.org) installed (only its `DolphinTool.exe` is
   used, to extract the image).
3. Open `Launcher.exe`. On the **Play** tab pick your disc image and `DolphinTool.exe`, then press
   **Set up the game**. The launcher extracts the disc, translates the game's code with
   [DolRecomp](https://github.com/ExpansionPak/DolRecomp) (the main program and the 30 modules Go Vacation loads as it
   goes, for its resorts, activities and menus), and compiles it with the bundled GCC: about 15 minutes on a recent PC.
4. Press **Play**.

**Saves from a Wii or Dolphin:** on the Play tab, under **Save data**, **Import save** takes a `data.bin` copied to
an SD card from a real Wii (Wii Options, Data Management, Save Data; it's in `private/wii/title/SGVE` on the card) or
exported by Dolphin, as well as a loose `gamesys.bin` or the Miis' `RFL_DB.dat`. **Import from Dolphin** takes
Dolphin's Go Vacation save and Miis straight from its folders. Your old save is kept in `save-backups` first.

**Mods made for Dolphin:** put each mod in its own folder in `mods` next to the game (Recomp Hub does this for you
from a .zip or a folder, on the game's **Mods** page, with a tick box to switch each one on or off). The game reads:

- **texture packs**: PNGs with Dolphin's names (`tex1_..._<hash>_<format>.png`), HD ones too;
- **Riivolution** disc mods (`riivolution\*.xml` and the files it names) and plain `files` folders laid out like
  the disc's: they replace the disc's files;
- **Gecko and Action Replay codes**: Dolphin's `GameSettings` .ini, a .txt of codes, or a .gct.

What a recomp can't take is anything that changes the game's program (assembly codes such as C2, and code patches),
since the program is already translated; the report names those parts. For mods that need them, Recomp Hub can play
the game in Dolphin instead, with the same mods and your save. Online, only texture packs are used, so every PC's
game stays the same. `--dump-textures <folder>` saves each texture the game draws under Dolphin's name, to make packs.

The first time each scene appears, the graphics card prepares its shaders and that scene can stutter for a moment;
they're kept, so it's smooth from then on. On the Graphics tab, **Vulkan** prepares them fastest.

## Controllers and multiplayer

Up to four players. Wii Remotes take player 1, 2, 3 and 4 first, then Joy-Cons and gamepads, as they connect, even
mid-game; the keyboard and mouse always play as player 1 too.

- **Wii Remotes and Nunchuks:** pair each remote once on the launcher's **Wii Remote** tab, then play exactly as on the
  Wii. A **Wii Remote Plus points with its gyro: no sensor bar needed**; a plain Wii Remote points by tilting.
- **Nintendo Switch Joy-Cons:** pair them once on the launcher's **Joy-Con** tab (hold the sync button on the rail
  until the lights move, then click **The lights are moving**). Hold the right one upright like a Wii Remote, top
  towards the screen: A = A, ZR = B, stick = d-pad, Y = 1, B = 2, X = −, + = +, HOME = HOME, and R re-centres the
  pointer. With both connected the left one is the **Nunchuk** (stick, ZL = Z, L = C).
- **Gamepads** (Xbox, PlayStation, Switch Pro): left stick = the Nunchuk's stick (walk), right stick = pointer and tilt
  (or the pad's gyro), A = A, B or right trigger = B, X = C, left trigger = Z, Y = 1, left stick press = 2, Start = +,
  Back = −, Guide = HOME, d-pad = d-pad, right stick press re-centres. **Bumpers** shake the hands: right the remote,
  left the Nunchuk, both together to jump.
- **Keyboard and mouse:** the mouse points, left click = A, right click = B; **W A S D** = the Nunchuk's stick, Q = C,
  E = Z, **I J K L** tilt both hands (steer and lean), **Space** raises and shakes both hands, G the remote alone, F the
  Nunchuk alone; Z = A, X = B, 1 and 2, Enter = +, Backspace = −, H = HOME, arrows = d-pad. N takes the Nunchuk out or
  plugs it in.

In the resort: walk with W A S D or the left stick; hold B and press Space (or both bumpers) to jump;
C and the stick look around; − (Backspace) gets on and off a vehicle beside you. On a marine bike: B speeds up, Z brakes,
J and L (or the right stick) steer, and Space jumps.

The launcher's **Sideways controls** (or F8 in the game) make gamepads and the keyboard a remote held sideways, for
activities that ask for it.

## Playing online

Everyone plays the host's game and save; only controller input travels (lockstep, like Dolphin's netplay), so it
stays smooth: about 67 ms of input delay on a home network, more over the internet, measured when the room starts.
A room window shows each player's number, name, controller and delay as they join, and the host presses **Start
now** when everyone's in (the room doesn't need to be full). Players connect through a small relay server that
anyone can run, on **Windows** (double-click `relay\Start relay.bat`) or **Ubuntu** (one C file, a systemd
service). One relay serves all of these recomps. Step by step:
**[docs/ONLINE-SERVER.md](docs/ONLINE-SERVER.md)** (also in the download as `relay\SERVER-SETUP.txt`).

**Please don't share** your extracted game, your built `VacationRecomp-Game.exe`, or anything else made from your
copy. Everyone sets up from their own disc.

## How it works

The game's PowerPC code is translated statically to C by DolRecomp, then compiled for x86-64 with this project's
runtime: a hand-written replacement for the Wii's operating system, graphics (through
[aurora](https://github.com/encounter/aurora) and Dawn), sound mixer, disc and save access, Wii Remote driver, and
online lockstep. Go Vacation keeps nearly all of its code in RSO modules, one in memory at a time: each is translated ahead of time for the
address the game loads it at. See
[docs/HOW-IT-WORKS.md](docs/HOW-IT-WORKS.md) and [docs/GO-VACATION.md](docs/GO-VACATION.md).

## Building

[docs/BUILDING.md](docs/BUILDING.md). Building the toolkit never needs the game.

## Licence

VacationRecomp is free software under the [GNU GPL, version 3](LICENSE), because it builds on DolRecomp (GPL-3.0).
Third-party parts keep their own licences: [native/toolkit/THIRD-PARTY.txt](native/toolkit/THIRD-PARTY.txt).
Mii pictures in the launcher: My Avatar Editor, © 2009 Trevor McCauley, MIT.
