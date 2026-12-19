VacationRecomp
==============
Play your own copy of Go Vacation on a Windows 10 or 11 PC.
Built on VacationRecomp's, ResortRecomp's, PartyRecomp's and Party9Recomp's
launcher and runtime by Lane Carle (crazyman12).

VacationRecomp contains NO part of the game: no code, no pictures, no
sounds, nothing made from them. You need your own Go Vacation disc (USA,
SGVEAF), copied to your PC as a disc image, and Dolphin installed (only its
DolphinTool is used, to extract the disc). The launcher then translates your
copy into a PC program and builds it, here, on your own PC.

Go Vacation belongs to its makers. VacationRecomp isn't made, sponsored, or
endorsed by Nintendo or anyone else who made the game.

STATUS: EARLY VERSION (0.1.0). See "WHAT'S BEEN TESTED" at the end.


FIRST TIME
----------
1. Keep this folder somewhere with about 6 GB free (not inside Program Files).
2. Open Launcher.exe.
3. Play tab: pick your disc image, and DolphinTool.exe from your Dolphin
   folder under "Disc tools". Press "Set up the game".
4. Wait. The disc is extracted (a minute), then the game's code is
   translated and built with the compiler in the builder folder: about
   about 15 minutes.
5. Press Play.

CONTROLLERS AND MULTIPLAYER
---------------------------
Up to four players. Wii Remotes take player 1, 2, 3 and 4 first, then
Joy-Cons and gamepads, in the order they connect (even mid-game). The
keyboard and mouse always play as player 1 too.

Wii Remotes: pair each one once (Launcher > Wii Remote tab), then play as on
the Wii. No sensor bar is needed: a Wii Remote Plus or MotionPlus points with
its gyro. Hold it still for a moment after it connects, then point at the
middle of the screen and press A to centre it. C re-centres, F9 / F10 flip
left-right / up-down. A plain Wii Remote points by tilting it.

Nintendo Switch Joy-Cons: pair them once (Launcher > Joy-Con tab: hold the
sync button on the rail until the lights move, then click "The lights are
moving"). Hold the right one upright, its top towards the screen:
  A = A   ZR = B   stick = d-pad   Y = 1   B = 2   X = -   + = +
  HOME = HOME   R or pressing the stick re-centres the pointer
With both connected, the left Joy-Con is the Nunchuk (stick, ZL = Z, L = C).
A left Joy-Con on its own is a Wii Remote (right arrow = A, ZL = B).

Gamepads (Xbox, PlayStation, Switch Pro and others):
  left stick = the Nunchuk's stick (walk)   right stick = pointer and tilt
  A = A   B or right trigger = B   X = C   left trigger = Z   Y = 1
  left stick press = 2   Start = +   Back = -   Guide/PS/Home = HOME
  RIGHT BUMPER shakes the remote, LEFT BUMPER the Nunchuk; both to jump

Keyboard and mouse:
  mouse = pointer, left click = A, right click = B
  W A S D = the Nunchuk's stick   Q = C   E = Z
  I J K L = tilt both hands (steer, lean)
  SPACE raises and shakes both hands   G the remote alone   F the Nunchuk
  Z = A   X = B   1, 2   Enter = +   Backspace = -   H = HOME   arrows = d-pad
  N takes the Nunchuk out or plugs it in

In the resort: hold B and press SPACE (or both bumpers) to jump; C and the stick look around; - (Backspace) gets on and off a vehicle
beside you. On a marine bike: B speeds up, Z brakes, J and L (or the right
stick) steer, SPACE jumps.
F8 (or Launcher > Play > Sideways controls) makes gamepads and the keyboard a
remote held sideways, for activities that ask for it.

THE MOUSE AS THE POINTER
Move the mouse over the game window and it points for player 1, even with a
Wii Remote or gamepad in player 1's hands. It keeps the pointer while you
hold it still, until the remote or pad itself points somewhere else; move the
mouse again to take the pointer back.

THE FIRST TIME YOU PLAY: STUTTER
--------------------------------
The first time each scene appears, your graphics card has to prepare the
shaders it draws with, and the game waits for them. They're kept (in
%APPDATA%\Go Vacation Recomp), so from then on that scene loads and plays
smoothly.

ONLINE
------
Launcher > Online. Everyone plays the host's game and save; only controller
input travels, so it stays smooth. Input delay is measured when everyone has
joined: about 50 ms on a home network. Each PC plays as one player.
The easiest way is a relay server (no port forwarding for anyone but the
relay's computer). It runs on Ubuntu or Windows: see relay\SERVER-SETUP.txt,
or on Windows just double-click relay\Start relay.bat. A relay you already
run for another of these games works for Go Vacation too.

YOUR SAVE
---------
Kept in the "save" folder here. Play tab > Save data exports and imports it.

WHAT'S IN THIS FOLDER
---------------------
Launcher.exe            the launcher
PairRemote.exe          pairs a Wii Remote with Windows
PairJoyCon.exe          pairs Nintendo Switch Joy-Cons with Windows
builder\                the translator (DolRecomp), the runtime as source,
                        the graphics library, and a C compiler (GCC)
relay\                  the online room server, and how to run it
licenses\               the licence of every part (GPL-3.0)
*.dll                   libraries the game and launcher use
After setting up, you'll also have: game\ (your extracted disc),
VacationRecomp-Game.exe (your build), save\, and build-log.txt.
Don't share those: they're made from your copy of the game.

WHAT'S BEEN TESTED
------------------
Played by test scripts on this build:
- The title, the menus, registering a Mii, saving.
- The Marine Resort: the introduction, walking, running, swimming, jumping,
  and riding a marine bike.
- Online: two players through a relay, with 0 desyncs and both players'
  pictures identical.

Not yet tried: a real Wii Remote and Nunchuk or Joy-Cons, the other three
resorts, and most activities. The Wii Balance Board isn't supported, and the
menu's MotionPlus video goes straight back to the title. Please report
anything that goes wrong.
