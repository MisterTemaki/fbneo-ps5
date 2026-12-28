# FBNeo PS5

> **New in 2.7 — the latest FinalBurn Neo, cheats, and menus that turn in TATE mode** (thanks to ciberspaciogdl,
> fbneo-ps5#12, bloodrosso, fbneo-ps5#11, and chanksworld, fbneo-ps5#10): the core is **FinalBurn Neo `31979b6`
> (2026-12-28)**, so the ROM sets match FBNeo's current DAT (**9,304 sets**, with FinalBurn Neo's own Sega Model 1 and
> Model 2, the ZN boards and Namco System 10 to 12); **Pause menu, Cheats** switches the game's cheats from FBNeo's and
> MAME's cheat files in `/data/fbneo/cheats`, kept per game; and when TATE mode turns a game, **the pause menu and its
> pages turn with it** (**Triangle** keeps them upright). See [Cheats](#cheats), [TATE mode](#tate-mode-a-screen-on-its-side)
> and the [2.7 release notes](ps5/RELEASE-2.7.md).

> **New in 2.6 — borders, a list view and other covers** (thanks to Retroid84, fbneo-ps5#8, and chanksworld,
> fbneo-ps5#9): **art around the picture** as in Snes9x PS5 and Genesis Plus GX PS5, with each game's arcade bezel from
> The Bezel Project downloaded the first time you play it (**Settings, VIDEO, Border**); the library as a **list** with
> the selected game's cover and details beside it (**the touch pad** on the shelf, or **Settings, LIBRARY, Library
> view**); and **Square** on a game switches its card between the **flyer, the title screen and a screenshot**. See
> [Borders around the picture](#borders-around-the-picture) and [The game shelf and covers](#the-game-shelf-and-covers).

> **New in 2.5 — TATE mode** (thanks to chanksworld, fbneo-ps5#7): turn your TV or monitor on its side and the vertical
> games are shown across its whole width, a third bigger each way (with Screen size: Fit to screen, the default), the way
> they were made to be seen. **Settings, VIDEO, TATE mode (screen on its side):** for the vertical
> games or for every game, with the screen turned right or left. See [TATE mode](#tate-mode-a-screen-on-its-side).

> **New in 2.4 — experimental netplay:** two-console Host/Join and rollback are available from the pause menu. See [netplay setup and limits](ps5/NETPLAY.md).

> **New in 2.4 — GPU output:** Vulkan/RADV now handles game texture scaling, 11 CRT filters and final presentation. The FBNeo core still generates the source frame on the CPU. Software output remains available. Initial PS5 logs confirm 3840x2160 output and the Easymode style GPU filter in four games; see [validation and limits](ps5/VALIDATION-2.4.md) and [GPU build and settings](ps5/GPU.md).

The installer for 2.7 is **`FBNeoPS5-v2.7.elf`**, produced by `make dist` in `ps5/`. It embeds the complete app and updates an existing installation (2.6 or earlier) under the same title ID. `fbneo-pie.elf` and `fbneo-gpu-pie.elf` are intermediate development files; they do not install the app. The supplied PS5 logs confirm the update from 2.3 to 2.4 and initial GPU operation. See the [2.7 release notes](ps5/RELEASE-2.7.md).

> **The title ID is now PPSA99924** (it was PPSA99012 up to 1.8, which another app in the homebrew catalog uses). From 1.9 on the app installs in `/data/homebrew/PPSA99924/`; our old version under `/data/homebrew/PPSA99012/` stays as a separate icon until you delete it (check that the folder is ours first), and your games, saves and settings are kept. Replace the old ELF in your autoload. See [New title ID](#new-title-id-ppsa99924).

[![FBNeo for PS5](ps5/docs/banner.jpg)](ps5/app/sce_sys/background-source.png)

[FinalBurn Neo](https://github.com/finalburnneo/FBNeo) (FBNeo) 1.0.0.3, the arcade emulator, running on a jailbroken
PS5 as a **native home-screen app** with its own icon and background. It plays the arcade games FBNeo emulates --
9,305 drivers (2.7): Capcom CPS-1, CPS-2 and CPS-3, **Neo Geo MVS/AES**, IGS PGM and PGM2, Cave, Toaplan, Psikyo, Sega
System 1/16/18/24/32, X and Y boards, **Sega Model 1 and Model 2** (Daytona USA since 2.3, FinalBurn Neo's whole Model 2
since 2.7), the ZN-1 and ZN-2 boards and Namco System 10 to 12 (2.7), Konami, Taito, Irem, Data East,
Midway, Kaneko, Seta, the classics of the 70s and 80s, and many more -- from their ROM sets (`.zip` or `.7z`), named as FBNeo names them, on the console, a USB
drive or a network share (SMB or NFS).

**Inside the emulator, to access the main menu press L3 + R3.**

This port is for the **arcade games only**. FBNeo's home-console drivers (Mega Drive, PC Engine, Master System,
NES, SNES, MSX, ColecoVision, SG-1000, ZX Spectrum, Channel F, GBA, Neo Geo Pocket) and the Neo Geo CD are not built
in: Genesis Plus GX PS5, Snes9x PS5 and Mesen2 PS5 cover the consoles.

The PS5 layer follows the layout of PS5SX2 (the PCSX2 port) and of Snes9x PS5, Mesen2 PS5 and Genesis Plus GX PS5,
the ports it comes from:

- `ps5/coreorbis` holds `main-boot.cpp`, the `orbis-shims/` and `include-orbis/`;
- `ps5/frontend` holds the user interface, the 3D game shelf and the glue to FBNeo's core (`fe_burn.cpp`);
- `ps5/core.mk` and `ps5/core/` build FBNeo's core from its own build lists;
- `ps5/proto/native` builds and signs `eboot.bin`;
- `ps5/installer` is the installer and helper payload.

Everything outside `ps5/` is FBNeo's source: since 2.7, **finalburnneo/FBNeo at commit `31979b6` (2026-12-28)**,
merged into the port with its history ([`ps5/core-base.txt`](ps5/core-base.txt); 2.2 to 2.6 were built on `658540d`
plus a few upstream commits), apart from this README (the original one is [README-FBNeo.md](README-FBNeo.md)) and the
port's own changes, five files: `src/burn/burn_hdd.cpp` and `.h` (2.2: where a game's hard disk image is found, and how
the game's writes to it are saved, see [Killer Instinct](#killer-instinct-hard-disk-images); upstream's own additions
merged in), `d_kinst.cpp`'s exit clearing its disk pointer, `src/burn/devices/thready.h` (2.7: FinalBurn Neo's
worker threads on the PS5's pthreads, at most four cores, with 2 MB stacks) and `src/burner/conc.cpp` (2.7: bounds on
what FBNeo's cheat loader reads, a "Disabled" option for a cheat with none, Nebula's files left out; see
[Cheats](#cheats)). 2.3 to 2.6 had their own Sega Model 2,
ported from MAME; 2.7 runs FinalBurn Neo's (see [Daytona USA](#daytona-usa-sega-model-2)). The core -- `src/burn` (the
drivers), `src/cpu` and the libraries it uses, and since 2.7 FBNeo's cheat file loader `src/burner/conc.cpp` (with the
changes above) -- is compiled as it is, with the object lists of FBNeo's `makefile.burn_rules` and the generated sources its makefiles
make (the driver list, Musashi's 68000 core, the CPS, Neo Geo, Cave, Psikyo, Toaplan and PGM render functions).
`ps5/frontend/fe_burn.cpp` is the frontend FBNeo's core needs, written again for this port the way FBNeo's own
frontends (`src/burner`) and its libretro port host the core: ROM loading from the sets' zips and 7z archives, inputs, DIP
switches, states, NVRAM, the picture turned the right way up and the sound.

> **Status (2.3):** **Daytona USA (new in 2.3) runs on a PS5** with this build, with the default CRT Easymode style
> shader: the race holds its 57.5 frames a second (every second of a three-minute session took 0.99 to 1.00 s for its
> 57 frames), with no gap in the sound and no frame left undrawn, the picture drawn on its own thread in about 11 ms a
> frame. The music, "Gentlemen, start your engines" and the voices are right, the engine sound is smooth, and the game
> starts in English (a saved JPN setting is set to USA). The earlier 2.3 test builds had the race music missing, a
> voice repeating, the game in Japanese, the engine sound stepping and, with the shader, gaps in the sound: all fixed.
> On the test machine (Linux, a 2-core 2.1 GHz Xeon), with a real set, the sound board's register writes match MAME's
> (the same commit, the same inputs: within 0.2 % in number, the engine's pitch track the same) and save states
> replay exactly. **The favorites (new in 2.3) work on a PS5:** Circle adds and removes a game, and Favorites shows
> on the shelf. The 2.3 build passes 820 host tests
> (2.2's 718, the new CPU, renderer, Daytona USA stand-in, controls and favorites tests included) and the app's import
> and system-call checks. Everything else is as 2.2 had it:
>
> **Status (2.2):** builds with the ps5-payload-dev SDK into a signed native app, and passes 718 host tests, which
> run the same code (FBNeo's core included) on Linux with the PS5 calls simulated: two arcade boards running a tiny
> test program each (a vertical and a horizontal game) are played through the whole chain -- the shelf, the pad,
> the core, the video and sound output -- and 39 more boards start, run, save and load a state under
> AddressSanitizer; the new MIPS III core passes its own tests in four builds. **Killer Instinct 1 and 2 (new in 2.2)
> run on a PS5** (tested with MAME's CHDs): both found their CHDs in MAME's layout, a clone (`kinst15ai`) used its
> parent's, full matches at 60 fps with the sound right, the game's disk writes kept in the `.diff` from one session to
> the next, a state saved and loaded, and the CHD's sha256 unchanged. If something fails, the logs in
> `/data/fbneo/logs/` say where.

## How it works

The PS5 gives the controller only to the app in front, so FBNeo runs as a native app opened from its icon, and the
payload you send is its installer:

| Piece | What it is | In PS5SX2 |
|---|---|---|
| `eboot.bin` in `/data/homebrew/PPSA99924/` | **FBNeo itself**, a native app opened from its icon | PCSX2 (PPSA99203) |
| `sce_module/libc.prx` | the C runtime module every native app carries | the same file, byte for byte |
| `FBNeoPS5.elf` (payload) | the **installer**: installs or updates the app, then stays running as the **helper** | PS5SX2Installer.elf + PS5SX2Helper.elf |

FBNeo is big (`eboot.bin` is 43 MB), so the installer carries it and the background compressed and unpacks them
on the console: `FBNeoPS5.elf` is about 22 MB.

When it opens, the app asks the helper to let it out of its sandbox; without that an app sees neither `/data`
nor USB drives. The request is the one PS5SX2 makes:

- **Who is asked, in order:** the FBNeo helper (127.0.0.1:9098 since 2.6; 1.9 to 2.5's used 9092, 1.8's 9082; older helpers used 9078 in
  1.0 and 9079 up to 1.7, and are left alone),
  then etaHEN (9028) and the daemon on port 9069.
- **If nobody answers:** the app carries a copy of the helper (`FBNeoPS5-helper.elf`), sends it to the ELF loader
  (127.0.0.1:9021) and asks again. So the icon keeps working after a reboot, as long as the ELF loader runs.
- **What the helper allows:** only title PPSA99924. It gives the process the system's root folder and uid 0, as
  elfldr does for payloads. No other app is touched.

FBNeo PS5 only uses `/data/fbneo/`, `/data/homebrew/PPSA99924/` and its own `/user/appmeta/PPSA99924/`. It sits
next to Snes9x PS5 (PPSA99922, helper port 9089), Mesen2 PS5 (PPSA99923, port 9091), Genesis Plus GX PS5 (PPSA99921, port 9088) and PS5SX2 (PPSA99203) without touching them.

## Versions

Every release carries its version in the file name: `FBNeoPS5-v2.7.elf` (`make dist`). When updating, replace the
old ELF with the new one in your autoload or Payload Manager. In this README, "`FBNeoPS5.elf`" always means the
current release's ELF.

**2.7:** three requests from the issues.

- **The latest FinalBurn Neo** (thanks to ciberspaciogdl, fbneo-ps5#12, whose sets didn't match the port's older ROM
  list): the core is FinalBurn Neo at commit `31979b6` (2026-12-28), merged into the port, and the arcade DAT made
  from it again: 9,304 sets (2.6: 8,393), 930 of them new, 97 whose ROMs changed, 19 removed or merged by FBNeo (the
  Killer Instinct versions are now picked with the BIOS DIP switch inside `kinst.zip` and `kinst2.zip`). New boards
  come with it: FinalBurn Neo's Sega **Model 1** and **Model 2** (83 sets; Daytona USA runs on its driver now, in
  English as before), the **ZN-1 / ZN-2** boards and Namco **System 10 to 12**. Save states of a driver FBNeo changed
  since October (Daytona USA's included) don't load: the app says so.
- **Cheats** (thanks to bloodrosso, fbneo-ps5#11): **Pause menu, Cheats** lists the game's cheats from FBNeo's own
  `.ini` files, MAME's `cheat.dat` and MAME's XML cheats in `/data/fbneo/cheats`, read by FBNeo's own cheat loader;
  Left / Right change one. The ones switched on are kept per game and switched on again at the next start; netplay
  needs the game started without them. See [Cheats](#cheats).
- **The menus turn with a TATE picture** (thanks to chanksworld, fbneo-ps5#10): while TATE mode turns a game, the pause
  menu and its pages are turned with it; **Triangle** in the pause menu keeps them upright instead (kept as `menu_tate`
  in `fbneo-ps5.ini`). See [TATE mode](#tate-mode-a-screen-on-its-side).

**2.6:** three requests from the issues.

- **Borders around the picture** (thanks to Retroid84, fbneo-ps5#8), as Snes9x PS5 2.7 and Genesis Plus GX PS5 2.1 have
  them (Snes9x PS5's design, pull request #3 by thatboialex): while a game runs, the area around the picture can show
  art instead of black bars. **Settings, VIDEO, Border:** Off (the default), Auto (the game's own border, else its arcade
  bezel from The Bezel Project, downloaded by the helper the first time you play it), or Default frame. Vertical games
  get their upright bezels; a clone uses its parent's. **Settings, LIBRARY, Download all borders** fetches the
  library's in the background. No border while TATE mode turns the picture. See
  [Borders around the picture](#borders-around-the-picture).
- **A list view** (thanks to chanksworld, fbneo-ps5#9): the games of the storage tab, the maker and the letter as a
  list on the left, fourteen at a time, with the selected game's cover and its details (title, version, board, maker,
  year, set name, what is missing) on the right. **Up / Down** a game, **L2 / R2** a page, **Left / Right** the letter.
  **The touch pad** on the shelf switches between the shelf and the list (**Settings, LIBRARY, Library view** too; kept
  as `shelf_view` in `fbneo-ps5.ini`).
- **The helper listens on a new port, 9098** (it was 9092 from 1.9 to 2.5): 2.5's helper can't download the borders or
  the other pictures, so after an update a 2.5 helper still running is left alone and the app starts its own through the
  ELF loader (as when no helper runs; after an update from the app too). Until the console restarts both may download
  the same covers in the background (each writes its own temporary files; the count of covers left may jump between
  their two numbers).
- **Other covers** (fbneo-ps5#9): **Square** on a game switches its card between its **flyer** (as before), its **title
  screen** and a **screenshot**, from the same libretro-thumbnails collection; the one chosen is downloaded the first
  time, and kept per set in `covers/art.txt`. Up to 2.5 Square downloaded the cover again; a picture the server didn't
  have is still asked for again when Square comes back to it. On the Network tab Square still scans the shares again.

The third request of fbneo-ps5#9, a game's own icon on the PS5 home screen, is planned for a later version.

**2.5:** **TATE mode** (thanks to chanksworld, fbneo-ps5#7). A vertical game (a shoot'em up such as Mushihime-sama
Futari, DoDonPachi, 1942 or Pac-Man) was made for a monitor standing on its side; on a TV lying flat it is shown upright
in a narrow column in the middle. With the TV or monitor turned on its side and **Settings, VIDEO, TATE mode** set, the
game's picture is turned a quarter turn: with Screen size: Fit to screen (the default) it is shown across the whole width
of the turned screen, a third bigger each way (1080x1440 instead of 810x1080 on a 1080p screen; Aspect ratio: 16:9
(stretched) fills all of it). The choices: **Off** (as
before), **Vertical games, screen turned right** or **left** (the horizontal games stay as they are), **Every game,
screen turned right** or **left**. Changed in the pause menu, the paused picture behind it turns at once. Kept in
`fbneo-ps5.ini` (`tate=0` to `4`). See [TATE mode](#tate-mode-a-screen-on-its-side).

For 2.4 (GPU output and netplay), see the notes at the top and [the 2.4 release notes](ps5/RELEASE-2.4.md).

**2.3:** **Daytona USA** (Sega AM2, 1993-1994; `daytona`, `daytonase`, `daytona93`, `daytonas`), FBNeo PS5's first
**Sega Model 2** game, ported from MAME (commit `b7f483f`): the main board's Intel i960KB and its MB86234 "TGP" geometry
coprocessor (two new CPU cores, MAME's interpreters), the Model 2 geometrizer and renderer (MAME's, its 3D drawn by bands
of lines on three worker threads), the System 24 tilemaps, the **Model 1 I/O board** (its Z80, the steering and pedals'
A/D converter, the EEPROM with the game's settings) and the **Model 1 sound board** (68000, YM3438, two MultiPCM). It needs
the I/O board's ROM, `epr-14869c.25`: in **`model1io.zip`** (MAME's name; the DAT lists it as a board set) or in the game's
zip. **Steering: the left stick; accelerator R2 and brake L2, as far as you press them; shift up / down R1 / L1; the four
view buttons Square, Triangle, Circle, Cross** (the new **Driving** layout, Auto's choice for Daytona USA). See
[Daytona USA](#daytona-usa-sega-model-2). Also in 2.3:

- **Buttons 7 and 8** in the controls (Settings, CONTROLS: Button 1 to 8, Coin, Start; `btn_7`, `btn_8` in
  `fbneo-ps5.ini` and the `.btn` files, nothing until set), and the **Driving** layout. A game's pedal on L2 or R2 is
  pressed as far as the trigger is; any other button on it is still a button.
- FBNeo's MultiPCM is upstream's with its state fix (`565c0d153`), and can now run two chips.
- **Favorites** (thanks to dsb2020, fbneo-ps5#5), as FB Neo had them on the PS4: on the shelf, **Circle**
  adds the selected game to your favorites ("Added to favorites"), and Circle again takes it out ("Removed from
  favorites"). A favorite's card and its line on the shelf wear a gold star. **L3 / R3** then show **Favorites** right
  after "All games": only your favorite games of the storage tab, with the letter tabs as for any maker. Favorites
  shows only while the tab has at least one; taking the last one out while you look at them goes back to All games, on
  the same game. The list is `/data/fbneo/favorites.txt`, one set name a line (a clone is its own entry), the same for
  every storage tab: a set moved from USB to the internal drive stays a favorite, and so does one whose zip isn't there
  today.
- The NVRAM's periodic save (every 5 seconds while it changes; Daytona USA's backup RAM changes all the time) writes
  its file on a thread of its own: the game no longer waits for the write and its flush to the console's storage.
- **The picture of a game paced by the sound** (one that doesn't run at 60 Hz, like Daytona USA) is drawn on a
  thread of its own while the next frame runs, with the shader on at most 4 threads there; a frame whose picture
  would make the sound run low is left undrawn (never two in a row) instead of a gap in the sound. The 60 Hz games
  draw as before.
- **On a PS5:** Daytona USA runs at full speed with its sound right and in English, and the favorites work (Status,
  above).

**2.2:** **Killer Instinct and Killer Instinct 2** (Rare / Midway, 1994 and 1995; `kinst`, `kinst14`, `kinst13`,
`kinstp47`, `kinst15ai`, `kinst2`, `kinst213`, `kinst211`, `kinst210`, `kinst214ai`), taken from upstream FBNeo (its
new MIPS III core, the hard disk module and the Killer Instinct fixes, up to `892a35c8f` of 2026-10-20). These games
boot from a **hard disk**: besides the ROM zip you need its image, a MAME CHD, in a folder named after the set next to
the zip -- **`kinst/kinst.chd` next to `kinst.zip`**, `kinst2/kinst2.chd` next to `kinst2.zip`, as MAME keeps them. The
shelf lists a set without it and says so ("needs kinst/kinst.chd next to the ROM zip"); Cross looks again and starts it
once it is there. The game writes its audits and settings to that disk: the image is never written, the changes go to
`/data/fbneo/saves/<set>.diff`. See [Killer Instinct](#killer-instinct-hard-disk-images). **Both run on a PS5** at full
speed. Also in 2.2:

- **Revolution X's parent changed upstream:** `revx` (revision 2.0) is the parent now, `revx1` and `revxp5` its clones.
  Split sets made with 2.1's DAT have the old layout: rebuild them with 2.2's (`revx` shows as incomplete until then).
- **Updates go where ShadowMount+ runs the app** (from Snes9x PS5 2.11, via Media Player Classic PS5 and Stella PS5):
  the in-app update and the installer payload write the folder the console really runs FBNeo PS5 from (a USB drive's,
  an extended drive's, another folder ShadowMount+ mounted), through its mount, instead of a second copy in
  `/data/homebrew`; an image or a read-only folder is said, not written; when the place can't be told for sure, the
  update goes to `/data/homebrew/PPSA99924` as in 2.1. See [Updates](#updates).
- **The C++ runtime is the app's own** (Snes9x PS5 2.11's "lesson 2"): libc++, libc++abi and libunwind are linked
  before the system's stubs, and every build checks that the app imports nothing of the C++ runtime from the system
  and loads only its eleven modules (`ps5/tools/check_imports.py`), and that its own code makes no raw system call
  (`ps5/tools/check_syscalls.py`: nothing from the SDK's `libc.a(syscalls.o)`); a failed allocation is a `std::bad_alloc` the code
  catches (it stopped the app before) -- a Killer Instinct that runs out of memory as it starts says "Not enough memory
  to start the game." and the shelf goes on. With the debug logs on, `boot.log` says `[boot] exceptions: ok` at start.
- A thread the system refuses no longer ends the app (no sound then, no covers; the game still runs); the crash report
  names SIGSYS too; a new version rebuilds everything that carries it (`build/defs.stamp`); the helper's HTTPS refuses a
  chunk size near 2^64 and a redirect from HTTPS down to HTTP.

**2.1:** **Choose which arcade player each controller plays** (thanks to gitloth, fbneo-ps5#3). The simple way:
**Choose players** in the pause menu (or at the top of Settings, CONTROLS, CONTROLLERS on the shelf) asks "Player 1:
press X on your controller", then Player 2, and so on: whoever presses X gets that player, as in many PS5 games. A
4-player game that ties each character to its cabinet's slot (The Simpsons, Sunset Riders) can be played by three
people on the slots they want. The advanced way: a row for each controller (its light bar's colour, and whether it is
connected) with the player it plays, Player 1 to 4 or none; choosing a player another controller has swaps them, so
nobody is left without one. There a single controller can play player 2 (the 2-player editions). Like the button layout, a change from a game's pause menu is kept for that game (and its clones), one from the
shelf's Settings for every game; **Default controls** (it was Default button layout) puts the buttons and the players
back. A game that starts with a controller on another player says so for a few seconds ("Controller 1: Player 3").
The pause menu (L3 + R3) stays on controller 1, whatever player it plays. When a user signs in or out during a game the
message comes again, and a pad that moves up a slot keeps working (it could stop answering for a few seconds before).
See [Controls](#controls).

**2.0:** **A button layout per game** (thanks to yuri310258, fbneo-ps5#2): change the buttons in Settings,
CONTROLS from a game's pause menu and the change is kept for that game only (`/data/fbneo/config/<set>.btn`); a
clone without its own uses its parent's, the others keep the general layout (the shelf's Settings). See
[Controls](#controls). **Auto now gives 6-button games Fighting (R1 R2)**, Capcom's PlayStation layout (punches
Square, Triangle, R1; kicks Cross, Circle, R2) instead of heavy kick on L1; a layout you chose stays, and Fighting
(6 buttons) is still there. **A game with no cover** gets a card with an arcade panel (a stick and six buttons)
instead of the SNES pad's four coloured buttons, and a long title starts below it (thanks to CroCop86,
genplusgxPS5#4). Also in 2.0, from 1.9.1 (not released on its own): the interface in English, Spanish, Portuguese
(Brazil), French and German, and debug logs off by default. And what the other ports have (CroCop86 asked for them on
Beetle PCE PS5, NES FCEUmm PS5 and Genesis Plus GX PS5), ported from NES FCEUmm PS5 1.1:

- **Sets on network shares (SMB and NFS):** keep your ROM sets on a NAS or PC and play them from the shelf (Settings,
  LIBRARY, Network shares, with an on-screen keyboard and Test connection). A set's parent and BIOS sets are found on
  the console first, then on the shares. A set is read as its driver starts; nothing is read from the share while it
  runs. Saves, states, NVRAM, high scores, DIP switches, button layouts, samples and covers stay on the console. The
  sets on a share are listed at once and checked in the background. After the design of
  [thatboialex](https://github.com/thatboialex)'s pull request to Snes9x PS5
  ([#3](https://github.com/MisterTemaki/snes9xPS5/pull/3)). See [Network shares](#network-shares-smb-and-nfs).
- **Shelf tabs:** Internal, USB and Network on **L1 / R1**, as in the other ports; the letters stay on Up / Down, **L2 /
  R2 now skip 10 games** (L1 / R1 did), and the makers moved to **L3 / R3** (the sticks pressed; L2 / R2 before).
  Square on the Network tab scans the shares again. See [Controls](#controls).
- **`.7z` sets:** a set can be a `.7z` (LZMA, LZMA2, PPMd...) instead of a `.zip`, as in FBNeo's own frontends, read
  with FBNeo's own LZMA SDK copy. See [7-Zip sets](#7-zip-sets).
- The new screens in the five languages. libsmb2 and libnfs (LGPL-2.1-or-later) are built in, as the other ports carry
  them.
- **Not tried on a PS5 yet:** the network shares and the `.7z` sets have run only in the host tests (a local folder
  standing in for the share).

**1.9.1** (not released on its own; in 2.0): **Interface languages:** English (the default), Spanish, Portuguese (Brazil), French and German
(Settings, SYSTEM, Language; see [Language](#language)). **Debug logs are off by default** (turn them on in
Settings, SYSTEM, Debug logs, to report a problem).

**1.9:** **New title ID: PPSA99924** (it was PPSA99012, which another app in the homebrew catalog uses; see
[New title ID](#new-title-id-ppsa99924)). Nothing under the old ID is touched (it may be
another app's): an earlier version of ours stays as its own icon until you delete it. Games, saves and settings are shared. The helper listens on port 9092 (9098 since 2.6).
**Updates from the app** (Settings, SYSTEM, Updates), as Porpoise does: see [Updates](#updates). A big library
no longer holds "Looking for games..." for long: each zip is looked at once per start (the ROM check of a set
keeps the size and date the folder walk read, instead of asking the drive again for every set, its parent and
its BIOS: 6613 file lookups for 2500 zips before, 2500 now), and the screen counts the zips found, then shows a
bar while the sets are checked.

**1.8:** **The helper downloads the covers with its own HTTPS.** Up to 1.7 the helper got nothing on the console:
the console's own HTTPS (libSceSsl) fails outside the app's sandbox, and every cover failed in a few milliseconds
while the counter went down. The helper now has its own HTTPS, as Genesis Plus GX PS5 1.6 and Snes9x PS5 2.3 do:
Mbed TLS, with Mozilla's list of certificate authorities, the server's certificate checked as a browser does. It
also keeps one connection for all its downloads. After updating, send `FBNeoPS5-v1.8.elf` once (or let the app
start its helper itself): the older helper keeps running until the console restarts, but 1.8 uses its own (port
9082).

**1.7:** **No hot keys on L2 and R2:** fast forward (R2) and the L2 combinations are gone. Save and load states,
change the slot, and press the machine's **Service** button or **Test** switch from the pause menu (L3 + R3), which
gains those two items. L2 and R2 do nothing unless the button layout puts a game button on them.

**1.6:** **L2 and R2 as game buttons**, handy in 6-button games: any arcade button can go to L2 or R2 in the
Custom layout, and a new **Fighting (R1 R2)** layout puts the punches on Square, Triangle, R1 and the kicks on
Cross, Circle, R2 (Capcom's own PlayStation layout). (See [Controls](#controls).)

**1.5:** **Settings, BIOS sets:** which BIOS sets your games need, and for each one whether its zip is there and
complete, with the missing ROMs named (see [ROM sets](#rom-sets)).

**1.4:**

- **Rewind removed.** Holding L2 + R2 does nothing now, and the setting is gone from the Settings screen. No
  snapshots are taken while you play, so no game spends any time on them (CPS-3's state is 10 MB). Save states
  (in the pause menu) are unchanged.

**1.3:**

- **CPS-3 (Street Fighter III and the rest) no longer slowed down by the rewind.** The rewind keeps a snapshot of the game every few
  frames, and 1.0 to 1.2 compressed each one on the game's own thread. CPS-3's state is 10 MB, so every third frame
  took several frames' time: the game crawled and stuttered. Now the game's thread only copies the state (a few
  milliseconds, every sixth frame for a state this big) and another thread compresses it; a snapshot that would
  have to wait is skipped. Every board with a big state (PGM2, Konami GX...) gains the same.

**1.2:**

- **The DIP switches are set before a game starts**, as in FBNeo's own frontends. 1.0 and 1.1 set them from the
  first frame on, so a driver that reads them while it starts saw them all off: the Neo Geo booted the first BIOS
  of its list instead of the one its BIOS switch names, and other drivers their first region. Your saved switches
  (`config/<set>.dip`) also go in before the start now, so they no longer need a Reset to take effect.
- A review of the frontend against FBNeo's own (what it must give a driver before and after it starts) found no
  other gap of the kind that left Cabal and Cobra Command black.

**1.1:**

- **Covers download in the background.** 1.0 downloaded them before the app opened (up to 30 s with the launch
  screen up) and restarted itself for new ones. Now the helper downloads them while you use the app: it starts at
  once, the covers around the selection come first, and each one appears on the shelf as it lands ("Downloading
  covers in the background... N left").
- **Black screen in Cabal (and other drivers that build their palette only when the frontend asks):** fixed.
  FBNeo's own frontends ask every driver for its palette once it starts; 1.0 didn't.
- From the 1.0 code review: merged sets (clones inside the parent's zip), a clone still listed with Show clones off
  when its parent isn't, repeated DIP switch names kept apart, ROMs read without a second copy, the set check
  redone after an FBNeo update.

After updating, send `FBNeoPS5-v1.1.elf` once (or let the app start its helper itself): 1.0's helper keeps running
until the console restarts, but 1.1 uses its own.

**1.0:** the first release.

## New title ID (PPSA99924)

Up to 1.8, FBNeo PS5 used the title ID PPSA99012. The homebrew catalog
([homebrew.page](https://homebrew.page/app/PPSA99012/)) lists that ID for another app, and two apps with one title ID
can't be on the console together: the second one's folder and home-screen icon take the first one's place. So
from 1.9 on the app is **PPSA99924**, an ID no listed app uses, and it installs in `/data/homebrew/PPSA99924/`.

**Nothing under the old ID is touched:** `/data/homebrew/PPSA99012/` may just as well be the other app's, so the
installer never renames, removes or unregisters it. When our own earlier version is still there (its
`param.json` carries FBNeo PS5's content ID), the notification says so: it is a separate icon, the old version. To
remove it, delete the folder `/data/homebrew/PPSA99012/` (over FTP, for example), then select the old icon on the home
screen, press **OPTIONS** and choose **Delete** (deleting only the icon isn't enough: ShadowMountPlus finds the folder
again and puts the icon back).

Games, saves, states, covers and settings live in `/data/fbneo/`, which doesn't depend on the title ID: the new
version finds everything where it was. The helper listens on a new port, because the helpers of 1.8 and older
only let PPSA99012 out.

**Replace the old ELF in your autoload** with the new ELF, or the old version keeps
being installed beside the new one.

## Updates

From 1.9 on, the app updates itself from this repository's GitHub releases, as
[Porpoise](https://github.com/elripalda/Porpoise-Dolphin-Emulator-for-PS5) does:

- **Settings, SYSTEM, Updates** shows the version you have and what to do: *Check now*, *Install 2.0 (60 MB)*,
  the download and install progress, then *Installed: restart* (Cross opens the new version).
- Once a day, when the app starts, it checks by itself; when a newer version is out, a notification says so.
  Nothing is installed without you choosing *Install*.
- The helper does the work (the app's own HTTPS doesn't work once it is out of its sandbox), with its own HTTPS
  (Mbed TLS, certificates checked). It asks `api.github.com/repos/MisterTemaki/FBNeo-PS5/releases/latest` for
  the newest release and takes its asset `FBNeoPS5-v<version>-PPSA99924.zip`. It is about 60 MB (the app's eboot.bin is stored as it is, so the console can check and write each file without unpacking).
- The zip is checked before anything is written: its size and SHA-256 against what GitHub gives, then every file
  against the zip's own list (`PPSA99924/manifest.sha256`). Each file is written beside the old one, then all are
  put in place with `eboot.bin` last; files the new version no longer has are removed, and the home screen's
  copy of the art is refreshed. If anything fails before that, nothing has changed.
- Only the app's folder changes: `/data/homebrew/PPSA99924/`, or (2.2) the folder ShadowMount+ runs the app from when
  it mounted another one on `/system_ex/app/PPSA99924` (a USB or extended drive's `homebrew/PPSA99924`, a folder of its
  scan paths): the update is written there, through the mount, so the copy the console runs is the one updated. An app
  run from an image ShadowMount+ mounted (`.ffpkg`, `.exfat`...) or from a read-only folder can't be updated in place:
  Settings, Updates says so (update the image or the folder by hand). When the place can't be told for sure (no mount
  table, a mount that isn't ShadowMount+'s), the update goes to `/data/homebrew/PPSA99924/` as in 2.1. The installer
  payload follows the same rules. Games, saves and settings aren't touched.
- **Your autoload:** the app updated this way is newer than the ELF in your autoload. The older ELF sees that and
  leaves the app alone (its notification says so), and its helper still serves the newer app when both listen on the
  same port. Put the new ELF in your autoload when you can: a new version may come with a new helper. 2.6's helper
  listens on a new port (9098): updated from 2.5 or older, the app starts its own helper through the ELF loader, as it
  does when no helper runs, and the older one (on 9092) is left alone until the console restarts.

For a release, `make dist` builds the zip (`build/dist/FBNeoPS5-v<version>-PPSA99924.zip`, the app
folder stored without compression, with its manifest). Attach it to the GitHub release, tagged `v<version>`,
next to the ELF. The same zip is what the homebrew catalog lists.

## Language

Settings (Triangle on the shelf), **SYSTEM**, **Language**: **English** (the default), **Español**, **Português
(Brasil)**, **Français**, **Deutsch**. The change applies at once, to every menu and message, and is kept in
`fbneo-ps5.ini` (`language=0` to `4`). The logs stay in English. Game names, board and maker names, DIP switch
texts (they come from FBNeo's drivers), the PS5's button names and the shaders' names are not translated; the
installer's and the helper's notifications stay in English.

## Requirements

- A jailbroken PS5 with **kstuff** (or kstuff-lite) and an **ELF loader** on port 9021: elfldr, etaHEN, or the
  one PS5 Payload Manager uses.
- **ShadowMountPlus**, so the icon appears on the home screen (the same one PS5SX2 uses).
- Your own ROM sets. None are included.

## Install and play

1. **Send `FBNeoPS5.elf`** with PS5 Payload Manager, or from a PC on the same network:
   ```sh
   nc -q0 PS5_IP 9021 < FBNeoPS5-v2.0.elf
   ```
   It installs the app in `/data/homebrew/PPSA99924/` (`eboot.bin`, `sce_module/libc.prx`, `param.json`, the
   icon and the backgrounds), shows **"FBNeo PS5 2.0 installed. Open it from the FBNeo PS5 icon on the home
   screen."** and stays running as the helper.
2. **Open the FBNeo PS5 icon.** The game shelf appears and the controller works.
3. **Copy your ROM sets** to `/data/fbneo/roms/` (over FTP, for example), or to `fbneo/roms/` on a USB drive.
   Subfolders are fine. The app makes the folders on its first start.

Tip: put `FBNeoPS5.elf` in your autoload, as PS5SX2 recommends for its payloads.

**Updating:** send the new `FBNeoPS5.elf` once. It compares every app file with the copy it carries and rewrites
only what changed; each file is written to a temporary file and then renamed, `eboot.bin` last. A deleted or
damaged file is put back the same way. A second copy sent while the helper is already running only installs and
exits.

**If "FBNeo PS5 has no access to /data" appears:** no helper answered and the ELF loader wasn't running. Send
`FBNeoPS5.elf` and open the icon again.

## ROM sets

FBNeo PS5 plays the ROM sets of FinalBurn Neo at the commit below, with the same names. "1.0.0.3" alone is not
enough: FBNeo keeps that version number while its sets change almost every day, so check your sets against the DAT.

**The list of sets: [`ps5/dat/fbneo-ps5-arcade.dat`](ps5/dat/fbneo-ps5-arcade.dat).** FBNeo PS5 doesn't use RetroArch
or the libretro core: it builds FBNeo's core itself, the arcade drivers only, from FinalBurn Neo 1.0.0.3 as of
commit [`658540d`](https://github.com/finalburnneo/FBNeo/commit/658540d46c1c0efce9627667c0f9236e7b2be916)
(2026-10-08), plus (2.2) the Killer Instinct commits up to
[`892a35c8f`](https://github.com/finalburnneo/FBNeo/commit/892a35c8f7bc864adedde14949037c706178d587) (2026-10-20); the
DAT's header says "658540d + KI commits up to 892a35c8f". Those commits also made `revx` Revolution X's parent (it was
a clone): split sets made with 2.1's DAT need rebuilding for it. The DAT lists every set it plays: 8,388 sets for its 8,389 drivers (two are named `neogeo`, the
BIOS and the cartridge-less system), BIOS and board sets included, each ROM with its name,
size and CRC, parents and clones, samples. FBNeo's own DAT writer makes it from the same sources the app is built
from (ClrMamePro / Logiqx XML, like FBNeo's `FBNeo_-_Arcade.dat`; `make dat`). It describes the core of FBNeo PS5 2.2
exactly (Killer Instinct's hard disks are in it as `<disk>` entries, with the SHA-1 of MAME's CHDs), and from now on each release carries it too (`FBNeoPS5-v<version>-arcade.dat`). Load it in ClrMamePro,
RomVault or RomCenter to check or rebuild your sets; merged, split and non-merged sets all work (below). Thanks to
JamesWestFR for asking ([fbneo-ps5#4](https://github.com/MisterTemaki/fbneo-ps5/issues/4)).

As in every FBNeo build:

- **One zip per set, named as FBNeo names it:** `sf2ce.zip`, `mslug.zip`, `pacman.zip` (or `sf2ce.7z`: see
  [7-Zip sets](#7-zip-sets)). The name is how the game is recognised; a renamed zip is not.
- **Clones need their parent:** `sf2ceua.zip` (a clone) loads what it shares with `sf2ce.zip` from there, so put the
  parent next to it (anywhere in the ROM folders: the console's, a USB drive's or a share's). Merged sets (the clones inside the parent's zip, as
  ClrMamePro's "merged" option makes them) work too: a clone with no zip of its own is listed when all of its ROMs
  are in its parent's zip with the right CRC (`boot.log`: `<parent>.zip#<clone>`).
- **BIOS sets:** the games of a board with a BIOS need the BIOS set too, anywhere in the ROM folders (a share's
  included):

  | Games | BIOS set |
  |---|---|
  | Neo Geo MVS / AES | `neogeo.zip` |
  | IGS PGM | `pgm.zip` |
  | other boards with a BIOS | the set FBNeo names for them: `decocass`, `skns`, `isgsm`, `bubsys`, `atarisy1`... and the chips' internal ROMs (`cchip`, `nmk004`, `ym2608`, `midssio`, `namcoc69`/`70`/`75`) |

  The BIOS sets are not games: they are not listed on the shelf. **Settings, BIOS sets** (Cross) shows them all:
  first the ones your games need, each **OK** (green), **Missing** (red: no zip) or **N ROMs missing** (red: the
  zip lacks some, named under the list), then the others. Under the list: where the zip is, how many of your games
  need it, and for `neogeo.zip` how many of its optional BIOS versions it has (the BIOS DIP switch picks one). The
  check is the one made when the shelf last read the game list; `boot.log` has it too (`[bios] ...` lines).
- **The set must match FBNeo 1.0.0.3** (the DAT above): ROMs are found by their CRC, then by their name. A set made for another
  emulator, or for a much older or newer FBNeo, can miss ROMs or have others.
- **Samples:** the few games that play recorded sounds (Donkey Kong's walk, for example) look for their sample set
  (`dkong.zip`) in `/data/fbneo/samples/`. Without it they play without those sounds.
- **High scores:** with FBNeo's `hiscore.dat` in `/data/fbneo/hiscore/` (from
  [libretro/FBNeo's metadata folder](https://github.com/libretro/FBNeo/blob/master/metadata/hiscore.dat)), the
  games it knows keep their high score tables (`<set>.hi`, same folder). Settings, "Save high scores", turns it
  off.

**Checked before they are listed:** at each start the shelf checks every set it finds the way FBNeo loads it (only
the archives' directories are read), and lists only the complete ones. The result is kept in
`/data/fbneo/config/romcheck.txt` and a set is checked again only when one of its archives changes (or after an update
to another FBNeo version), so later starts are quick. Sets on a network share are not checked before the shelf opens:
see [Network shares](#network-shares-smb-and-nfs).
The first start with a large merged collection takes longer: each clone is looked for in its parent's zip once. A set with ROMs missing is hidden unless
Settings, **Show incomplete sets**, is on; starting it then names the missing ROMs on the screen. `boot.log` lists
every set found (`[games] ... -> "<name>"`) and the ROMs a set is missing (`[games] <set>: N ROM(s) missing, first
<rom>`).

| Folder | Contents |
|---|---|
| `/data/fbneo/roms` | your ROM sets and BIOS sets (`.zip` or `.7z`), sub-folders included; on a USB drive, `fbneo/roms` |
| `/data/fbneo/shares.txt` | the network shares (Settings, Network shares; written with examples on the first start) |
| `/data/fbneo/saves` | NVRAM (`<set>.nvram`, written within 5 seconds of a change, on a thread of its own, and when the game closes), EEPROMs (`<set>.nv`), and Killer Instinct's hard disk changes (`<set>.diff`, and `.diff.<id>` set aside: see below) |
| `/data/fbneo/states` | save states, `<set>.state1` to `.state10` |
| `/data/fbneo/config` | the DIP switches you changed, per game (`<set>.dip`), the button layouts and players set in a game (`<set>.btn`), and `romcheck.txt` (the ROM check, of the console's sets and the shares') |
| `/data/fbneo/samples` | sample sets |
| `/data/fbneo/hiscore` | `hiscore.dat` and the high scores (`<set>.hi`) |
| `/data/fbneo/blend` | FBNeo's blend tables (`<set>.bld`, optional) |
| `/data/fbneo/covers` | covers: downloaded ones in `covers/FBNeo/`, your own as `<set>.png`; `wanted.txt` |
| `/data/fbneo/logs` | `boot.log` (the app), `installer.log` (installer/helper), `helper.log` (the helper the app starts), and the previous session's `.prev.log` files |
| `/data/fbneo/fbneo-ps5.ini` | the menu settings |
| `/data/fbneo/favorites.txt` | your favorite games (2.3): one set name a line (Circle on the shelf) |

### The home-screen app

```
/data/homebrew/PPSA99924/
  eboot.bin              FBNeo (a native app, signed as PS5SX2's is), with the helper inside
  sce_module/libc.prx    the native app's C runtime (the same as PS5SX2's and ps5-native-app-boilerplate's)
  sce_sys/param.json     title "FBNeo PS5", ID PPSA99924
  sce_sys/icon0.png      the icon (512x512; ps5/app/sce_sys/icon0.png in the source)
  sce_sys/pic0.dds       the home-screen background while the icon is selected (3840x2160, BC7)
  sce_sys/pic1.dds       the launch background (the same image)
```

The icon and the background are the project's art. The icon, `ps5/app/sce_sys/icon-source.png` (512x512), is an
FBNeo arcade cabinet in an arcade hall; `icon0.png` is the same image. The background -- the large image behind the
icon when FBNeo PS5 is selected on the home screen, and the launch screen -- is the project's key art,
`ps5/app/sce_sys/background-source.png` (3840x2160), encoded to `pic0.dds`/`pic1.dds` as BC7 by
`ps5/tools/make_art.py` (bc7enc_rdo, as ps5-native-app-boilerplate's `tools/prepare-assets.sh --background` does).
To change them, replace `icon0.png` (512x512 PNG) or `background-source.png` (16:9), run
`python3 tools/make_art.py app/sce_sys frontend/assets/fonts/Roboto-Regular.ttf <bc7enc>` for the backgrounds, and
rebuild. For another title ID: `make ps5 TITLE_ID=XXXX00000`.

**Home-screen art:** ShadowMountPlus copies the art in `sce_sys` to `/user/appmeta/PPSA99924/` only when it first
registers the title. The installer keeps that folder current on every update, but if the title was registered
before the art changed, register it again once: select **FBNeo PS5** on the home screen, press **OPTIONS**, choose
**Delete** (your games, saves and covers in `/data/fbneo/` stay), then send `FBNeoPS5.elf` again.

## Killer Instinct (hard disk images)

Killer Instinct and Killer Instinct 2 boot from a hard disk. FBNeo PS5 2.2 reads its image the way MAME keeps it:

- **Where:** a folder named after the set, next to the ROM zip: **`kinst/kinst.chd`** beside `kinst.zip`,
  **`kinst2/kinst2.chd`** beside `kinst2.zip`. A clone looks in its own folder first, then in its parent's
  (`kinst2uk/kinst2.chd`, then `kinst2/kinst2.chd`), so one CHD serves the game and its clone. **Since 2.7**
  (FinalBurn Neo `31979b6`) the program versions are no longer sets of their own: `kinst.zip` holds v1.5d and, as
  optional ROMs, v1.4, v1.3, the v4.7 prototype and v1.5d AnyIDE; `kinst2.zip` v1.4 and v1.3, v1.1, v1.0, v1.4 AnyIDE;
  `kinst2uk` (the KI2 upgrade kit) its own; the **BIOS** DIP switch (pause menu, DIP switches) picks one. The folders
  looked in, in order: the one the set's zip is in, the one its parent's zip is in, then every ROM folder (the console,
  USB drives, extended storage, network shares). Folder and file names may be in any case. `kinst.chd` is looked for
  first, then an old raw `kinst.img`.
- **Which file:** MAME's CHD (`kinst.chd`, `kinst2.chd`; the DAT has their SHA-1). Compressed or not, it is read a
  piece (a hunk) at a time, never opened for writing. A CHD whose SHA-1 is not the driver's starts anyway, with a
  warning in `boot.log`. A raw image (`.img`, the disk's sectors) gets Killer Instinct 1's geometry (13 heads, 47
  sectors), as upstream does; **a raw KI2 `.img` is unverified** (MAME's KI2 disk has 16 heads and 52 sectors): prefer
  the CHD. A path longer than 259 characters is refused, with its own message.
- **Missing:** the shelf lists the set and says "needs kinst/kinst.chd next to the ROM zip". Cross looks again (copy the
  CHD while the shelf is open, then press Cross; the console's folders first, then only the shares that are connected,
  so a share that is down never holds the shelf up) and starts it, or shows "Hard disk image missing": "Killer
  Instinct needs its hard disk image: copy MAME's kinst.chd into /data/fbneo/roms/kinst and press Cross again." (the
  game's name as FinalBurn Neo gives it; up to 2.6 "Killer Instinct (ROM ver. 1.5d)") An image that is there but can't be opened, or isn't a hard disk CHD, has its own message with its
  path.
- **The game's changes:** the game writes its audits, high scores and settings to the disk. The image is never changed:
  the sectors written are kept in `/data/fbneo/saves/<set>.diff` (`kinst.diff`), saved at the pause menu, after a save
  state, every 5 seconds while they change (on a thread of their own: the game doesn't wait), and when the game ends.
  Each write is atomic (`kinst.diff.tmp`, then renamed): a crash or a power cut in the middle of one leaves the last
  `.diff` whole. The game itself may still have been half-way through its own update of the disk when it was closed,
  as on the real machine. **Delete `kinst.diff` to reset the disk** (the audits and the operator settings) to the
  image's.
- **One `.diff` per image:** a `.diff` names the image it was made for (its SHA-1). Started with another image, the
  old `kinst.diff` is **set aside** -- renamed `kinst.diff.<first 8 hex digits of that image's SHA-1>` (`-2`, `-3`...
  when the name is taken; `.unknown` for a file without an image's id) -- never deleted, and a notification
  says so. When that image is used again, its `.diff` is **put back** (the newest one if there are several), and the
  other one goes aside in turn. A `.diff` made by upstream FBNeo (format v1, which names no image) at `kinst.diff` is
  kept as this image's.
- **When it can't be sure:** if a `.diff` can't be read or checked, or renaming one fails, nothing is written over:
  saving is off for that game until it ends, and a notification says which ("an old .diff could not be set aside",
  "this disk's saved changes could not be put back: saving is off for this game"). A save that fails (a full disk)
  is said once a game.
- **On a network share:** the CHD is read while the game runs (the game asks for its sectors when it needs them), so a
  slow or busy network can make it stutter; the shelf says "hard disk on a network share: may stutter". **Keep the CHD
  on the console or a USB drive** (the zip can stay on the share). A part of the image that can't be read (a share
  that dropped) is read as zeros, counted, and said once a game. The `.diff` is always on the console.
- **On a PS5:** Killer Instinct 1 and 2 run at full speed (60 fps, the sound right) from MAME's CHDs on the console's
  drive; the `.diff` keeps the game's writes between sessions, states save and load, and the CHD stays unchanged. Not
  yet tried on a console: a CHD on a USB drive or a network share, and a raw `.img`.

## Daytona USA (Sega Model 2)

Daytona USA came in 2.3 with the port's own Model 2, ported from MAME. **Since 2.7 it runs on FinalBurn Neo's own Sega
Model 2 driver** (`src/burn/drv/sega/d_model2.cpp`, based on MAME's, with the rest of the Model 2 games: 83 sets), and
the port's is gone. What the port adds is the same as before:

- **Sets:** `daytona` (Revision A, the parent), `daytonase` (Special Edition), `daytona93` (the first version, 1993),
  `daytonas` (with Saturn advertisements), and since 2.7 FinalBurn Neo's `daytonam` (To The MAXX) and `daytonagtx`
  (GTX 2004 Edition), named and checked as in FinalBurn Neo's DAT. **The Model 1 I/O board's ROMs** go in
  **`model1io.zip`** next to the game (the DAT lists `model1io` as a board set, like `neogeo`), or in the game's own
  zip: they are found by their CRCs either way. Since 2.7 that is FinalBurn Neo's set: **`epr-14869.25`** (Virtua
  Racing's, which the set needs) and Daytona USA's **`epr-14869c.25`**, which the game loads too (FinalBurn Neo lists
  it, with `epr-14869b.25`, as an option of the set; up to 2.6 the port asked for this one alone). Without
  `epr-14869.25` the game doesn't start and says which ROM and where it was looked for; without `epr-14869c.25` it
  doesn't start either ("FBNeo could not start daytona").
- **Controls (the Driving layout):** steering on the **left stick**; **R2 accelerator, L2 brake**, as far as the
  trigger is pressed (2.7: the pedals of every FinalBurn Neo Model 1 and Model 2 game take the triggers' pressure);
  **R1 shift up, L1 shift down**; **Square, Triangle, Circle, Cross the four view buttons** (VR1 red, VR2 blue, VR3
  yellow, VR4 green); touchpad Coin, OPTIONS Start. The pause menu's **Test** opens the game's own test menu. The layout
  can be changed as for any game (Custom: any of the eight buttons anywhere; a pedal on a digital button is all or
  nothing).
- **English:** the ROM is the Japanese one, whose factory setting is COUNTRY JPN: the game in Japanese. FBNeo PS5 sets
  it to **USA** (English) at every start, in the I/O board's EEPROM (saved settings that say JPN or EXPORT included,
  their checksum made again); on the very first start (no saved settings yet) the game starts once more right after it
  has written its factory settings. The test menu's GAME SYSTEM can still change it, until the game is closed.
- **One cabinet:** FinalBurn Neo's driver answers for the link board as a ring of one cabinet, so a game set up as
  linked (its factory setting) starts. (2.3 to 2.6 set the Link ID to Single instead; 2.7 leaves it as it is.)
- **Saves:** the game's settings are in the I/O board's EEPROM (`/data/fbneo/saves/daytona.nv`, kept from 2.6) and its
  records in the main board's backup RAM (`daytona.nvram`); a save state has the game, not the EEPROM's settings
  (FinalBurn Neo's EEPROM keeps its own file). The save states of 2.3 to 2.6
  don't load in 2.7 (another driver): the app says so and leaves the game as it was.
- **The picture:** 496 x 384 at 57.52 Hz (the sound sets the pace, as for the other games that don't run at 60 Hz).
- **Threads:** FinalBurn Neo's Model 2 draws its 3D with worker threads of its own (`thready.h`): on the PS5, as many
  as four cores give it, the game's thread included (2.3 to 2.6 had three workers of the port's).

## The game shelf and covers

![The FBNeo PS5 game shelf: letter tabs, covers and the selected game](ps5/docs/shelf.jpg)

The start screen is a 3D shelf of game covers, like PS5SX2's and Snes9x PS5's, with the author's line under the
wordmark: **github.com/MisterTemaki**.

- **Storage tabs:** **Internal** (the console's drive), **USB** (shown while a USB drive has sets) and **Network**
  (the shares), at the top; **L1 / R1** switch between them, and each keeps its own selection. The shelf opens on
  the tab it was left on (`last_tab` in `fbneo-ps5.ini`). The makers and the letters below work inside the tab.
- **A letter at a time:** with thousands of sets, the shelf shows one letter tab at a time -- **`#`** (titles that
  start with a digit or a sign: *1942*, *'99: The Last War*...) and **A** to **Z** -- sorted by title (a parent
  before its clones). The strip at the top shows every letter: the current one large, the ones with no games
  dimmed. **Up / Down** go to the previous / next letter that has games. Each game's line says its board, maker,
  year, the version (`World 920513`) and the set's name.
- **By maker:** **L3 / R3** (the sticks pressed; L2 / R2 up to 2.0) switch between "All games" and the makers and
  boards that have games: Capcom (CPS-1,
  CPS-2, CPS-3 and the rest), Neo Geo, Sega, Konami, Taito, "Toaplan, Cave, Psikyo", Data East, Irem, Midway, IGS,
  Classics (the 70s and 80s: Pac-Man, Galaxian and their kind) and Other; the letter tabs then show that maker's
  games (the letter is kept when the maker has games under it, else the nearest one). The shelf remembers the
  maker and the letter (and starts on the last game played).
- **Favorites (2.3):** **Circle** adds the selected game to your favorites, or takes it out (a short message
  says which: "Added to favorites", "Removed from favorites"); a favorite's card and its line show a gold star.
  "Favorites" is then the first maker after "All games" (L3 / R3): the storage tab's favorite games, by letter as
  for any maker, shown while the tab has one (take the last one out there and the shelf goes back to All games, on
  the same game). The shelf remembers it like the other makers. The list is `/data/fbneo/favorites.txt`: a set's
  name a line (`sf2ce`; a clone is its own entry), shared by the storage tabs (the same set on USB and on the internal
  drive is one favorite), written whole on each change (a `.tmp`, then renamed over the old one). Names of sets you
  don't have are kept; you can edit the file by hand while FBNeo PS5 is closed.
- **Clones:** the other versions of a game (other regions, revisions, bootlegs) are listed after it; Settings,
  **Show clones**, hides them (a clone still shows when its parent isn't listed, so no game disappears).
- **The list view (2.6, fbneo-ps5#9):** **the touch pad** switches between the 3D shelf and a list (Settings, LIBRARY,
  **Library view**: Shelf or List; `shelf_view=0` or `1`). The list shows the games of the storage tab, the maker and the
  letter, fourteen at a time (a clone a little to the right, a favorite with its star, the year at the end of the line),
  and on the right the selected game's cover with its title, version, board, maker, year, set name (and its parent's)
  and what keeps it from starting (missing ROMs, a hard disk image). **Up / Down** move a game (hold to speed up),
  **L2 / R2** a page, **Left / Right** go to the previous / next letter; the other buttons do what they do on the shelf.
- **Another picture for a card (2.6, fbneo-ps5#9):** **Square** switches the selected game's card between its **flyer**
  (as below), its **title screen** (`Named_Titles`) and a **screenshot** (`Named_Snaps`), its own or its parent's, and a
  short message says which. The one chosen is downloaded the first time (kept in `covers/FBNeo-Titles/` and
  `covers/FBNeo-Snaps/`), the card showing the flyer meanwhile; a game the server has none for says so on its line
  ("no title screen on the server") and keeps the flyer. The choice is kept per set in `/data/fbneo/covers/art.txt`
  (`<set> title` or `<set> snap` lines; a set not listed shows its flyer), so it follows the game to every storage tab.
  On the Network tab Square scans the shares again, as before: choose there on the Internal or USB tab, or in
  `art.txt`.
- **Automatic covers, in the background:** the art comes from libretro-thumbnails' **FBNeo - Arcade Games**
  collection over HTTPS. For each game, in order: its flyer
  (`Named_Boxarts`), its parent's flyer (most clones have none of their own), then a picture of the game
  (`Named_Snaps`), its own or its parent's.
  - The console's own HTTPS (`libSceHttp2`/`libSceSsl`) only works inside the app's sandbox, and the app can't see
    `/data` until it is out of it. So the **helper** downloads the covers, while you use the app, with HTTPS of its
    own (since 1.8): Mbed TLS, the server's certificate checked against Mozilla's list of certificate authorities,
    one connection kept for all the downloads. The app opens at once and lists the missing covers in
    `/data/fbneo/covers/wanted.txt`, and the ones around the selection in `covers/priority.txt` (fetched first);
    the helper downloads them one by one, and each cover replaces its card on the shelf as it lands. The top right
    corner shows "Downloading covers in the background... N left". The helper keeps going while the app is closed.
  - With another jailbreak daemon instead of the FBNeo helper (etaHEN, 9069), 1.0's way still works: a prefetch
    before the app asks for `/data` (30 s), and a restart when new games need covers.
  - Covers are kept in `covers/FBNeo/<the game's full name>.png` and never downloaded twice. A cover the server
    doesn't have is marked (`.missing`) and only looked for again after 30 days; **Square** coming back to the flyer
    forces a new try (2.6; up to 2.5 Square downloaded the cover again).
  - Without a network nothing is tried and the shelf works the same.
- **Your own covers:** a `.png` or `.jpg` named after the set, in `/data/fbneo/covers/FBNeo/` or `covers/`
  (`covers/sf2ce.png`), or next to the zip (not on a share: the covers of a share's sets are kept on the console),
  takes priority over downloads.
- **No cover:** the game gets a card with its title and board, and an arcade panel (a stick and six buttons) at the
  top right.
- **Turning downloads off:** Settings, "Download covers".

### Downloading all the covers yourself

To fill the shelf without the console downloading anything, download the whole collection on a PC:

| | Link |
|---|---|
| All at once (zip) | [FBNeo_-_Arcade_Games master.zip](https://github.com/libretro-thumbnails/FBNeo_-_Arcade_Games/archive/refs/heads/master.zip) |
| Browse the flyers | [Named_Boxarts](https://github.com/libretro-thumbnails/FBNeo_-_Arcade_Games/tree/master/Named_Boxarts) |
| Browse the screenshots | [Named_Snaps](https://github.com/libretro-thumbnails/FBNeo_-_Arcade_Games/tree/master/Named_Snaps) |

1. Unpack the zip on the PC.
2. Copy the `.png` files of **`Named_Boxarts`** (not the folder itself) to `/data/fbneo/covers/FBNeo/`. For the
   games with no flyer, the `.png` of `Named_Snaps` can go there too (only those: a snap with a flyer's name would
   replace it).
3. Open the app: games pick their cover up at once, and nothing is downloaded for them.

Notes:

- The files are named after the game's full name in FBNeo (`Street Fighter II_ Champion Edition (World
  920513).png`), with the characters `` & * / : ` < > ? \ | " `` replaced by `_` as in the repository. `boot.log`
  lists each game's name (`[games] ... -> "<name>"`).
- A few `.png` files in the repository are git links: a small text file holding the name of another picture.
  The app follows them; in the zip they come out as text, so copy the picture they name under that file's name.
- One cover: `https://raw.githubusercontent.com/libretro-thumbnails/FBNeo_-_Arcade_Games/master/Named_Boxarts/<name>.png`
  (spaces as `%20`).

The shelf is drawn by the CPU in real 3D perspective (each cover a quad turned about the vertical axis, drawn
column by column with bilinear filtering, mipmaps and anti-aliased edges, split across several cores).

## Network shares (SMB and NFS)

ROM sets can be read from a Windows, Samba, NAS or router share instead of a drive: the network shares of NES FCEUmm
PS5 1.1 (and Beetle PCE PS5, Genesis Plus GX PS5), which come from Snes9x PS5, where they are by
[thatboialex](https://github.com/thatboialex) (pull request [#3](https://github.com/MisterTemaki/snes9xPS5/pull/3)).
Add one on the console: **Settings (Triangle on the shelf) > LIBRARY > Network shares > Add a share**. Pick SMB or NFS,
type the server's IP address, the share (or export) and, if it needs them, a user name and password with the
on-screen keyboard (D-pad and Cross; Square deletes, Triangle is a space, L1 / R1 move the cursor, L2 is Shift, R2 the
symbols page, OPTIONS is Done). **Test connection** says what is in the folder, or why it cannot be reached, before
you save. Open a share in the list to change or remove it. (In the settings opened from the pause menu the row can't
be chosen: changing the shares reconnects them.)

The screen keeps its shares in `/data/fbneo/shares.txt` (the first start writes it with examples). You can edit the
file instead, one address per line (up to 8); the screen changes only the line you edit and keeps your comments:

```
smb://192.168.1.50/games/arcade
smb://jason@192.168.1.50/games/arcade?password=secret
nfs://192.168.1.50/export/arcade
```

Use the server's IP address. Inside a user name, password or folder, write `& = % # @ ; / ? ` and spaces as `%XX`
(`p@ss` is `p%40ss`). The password sits in this file in plain text (it is never written to a log or shown).

- The share's sets appear on the **Network** tab as soon as it has connected (sub-folders included, as on a drive);
  the other tabs do not wait for it. While a share is connecting, or cannot be reached, the tab says so (and why, in a
  sentence), and with no share set up it points to Settings > Network shares. **Square** on the tab scans again: it
  forgets the folder listings and connects the shares that were down once more.
- **Parents and BIOS sets:** as on a drive, a set finds its parent and its BIOS set anywhere in the ROM folders: the
  console's first (`/data/fbneo/roms`, then the USB drives), then the shares (the same share or another). So a
  `neogeo.zip` on the console serves the Neo Geo games of every share, and a share that holds a whole romset needs
  nothing on the console. A set that is both on the console and on a share is the console's.
- **The ROM check:** listing a share reads its folders only. A set whose check needs an archive on a share (its own,
  its parent's or its BIOS's) is listed at once as it is ("ROMs not checked yet" on its line), and a background pass
  then reads each archive's directory once -- never a whole archive -- while the shelf is open, and keeps the result in
  `config/romcheck.txt` like the console's sets (by size and date: a set is read again only when it changes). The
  shelf updates when the pass is done (a set found incomplete then leaves it, unless Show incomplete sets is on); the
  BIOS sets screen says "Not checked yet" meanwhile. An archive that could not be read (a link that dropped) is tried
  again at the next visit of the shelf, never remembered as incomplete. The pass stops while a game runs and while
  Settings is open.
- **A set is read as its driver starts** (its ROMs go into the driver's memory, from the share through a block cache
  with read-ahead; "Reading the game from the network share..." meanwhile): a big set (a Neo Geo or CPS-3 one, 30 to
  100+ MiB) takes a few seconds on a home network. Nothing is read from the share while the game runs, except when a
  driver loads a ROM again at a reset (the Neo Geo's BIOS).
- A share is read-only. Saves (NVRAM, EEPROMs), states, high scores, DIP switches, button layouts, samples, covers and
  settings stay on the console.
- If a share cannot be reached, a notification says why (no answer, wrong password, share not found...) and the
  same sentence is in `/data/fbneo/logs/boot.log` (`[net]`); a set on it that won't start says so too. A share lost
  while a game runs is announced once; the game goes on.
- SMB uses libsmb2 and NFS uses libnfs; both are LGPL-2.1-or-later and sit in `ps5/third_party/` with their licence
  notices.

## 7-Zip sets

A set can be a `.7z` instead of a `.zip` (`sf2ce.7z`), as FBNeo's own frontends read them, and the parent or BIOS set
of a `.7z` set can be either. Its ROMs are found by the CRCs and names its directory keeps, as in a zip.

- **In one folder,** when a set is there as both `.zip` and `.7z`, the `.zip` is used.
- **Methods:** LZMA, LZMA2 (7-Zip's default), PPMd, with the BCJ / BCJ2 / ARM / Delta filters, and stored files. Not
  BZip2, Deflate or Zstandard (7-Zip's other choices), and not encrypted archives: such a set says on the screen why
  it can't start (the method, "encrypted", a damaged archive).
- **Solid blocks:** 7-Zip packs a set's files in one "solid" block by default, and the whole block is unpacked to reach
  one file. An archive (the set's, its parent's, its BIOS's) unpacks a block once and copies the driver's ROMs out of
  it; it lets go of the block as soon as the ROMs the driver needs from it have been read, and every block is let go
  once the driver has started (a reset that loads a ROM again, the Neo Geo's BIOS, unpacks it again and keeps it
  until the game closes). A block over
  **512 MiB** is refused before anything is unpacked: that takes every FBNeo arcade set but the biggest PGM2 ones
  (`kof98umh`, `kof98umhd`), which can be packed as a `.zip`, or as a `.7z` with smaller solid blocks (7-Zip's "Solid
  block size"). The blocks a set's archives hold at one time stay within those 512 MiB together (a block that would go
  over makes the others let go of theirs first; they are unpacked again if the driver asks for more of them), and the
  decoder's other needs (an archive's directory, PPMd's model) come out of 72 MiB more per archive: at most about
  600 MiB besides the driver's own copy of the ROMs. An archive listing more than 65,536 files is refused.
- A `.7z` on a network share is read through the share like any file.
- The 7z decoder is FBNeo's own copy of the [LZMA SDK](https://www.7-zip.org/sdk.html) (`src/dep/libs/lib7z`, 25.01,
  public domain, unchanged), with NES FCEUmm PS5's reader (`ps5/frontend/fe_7z.cpp`): FBNeo's `src/burner/un7z.cpp`
  is not used, because it copies the length a driver asks for out of the decoded block without checking it against
  the file's size, has no memory limit, keeps the decoded blocks of the last eight archives, and ignores a read that
  fails. No other LZMA code in the app has the same names (FBNeo's libchdr has its own, `CHDR_`-prefixed); the build
  checks it.

## Controls

**Inside the emulator, to access the main menu press L3 + R3.**

**On the shelf**

| Button | Does |
|---|---|
| Left / Right (D-pad or stick) | change game (hold to speed up); in the list view: previous / next letter tab |
| Up / Down | previous / next letter tab (#, A-Z); in the list view: change game (hold to speed up) |
| L1 / R1 | previous / next storage tab (Internal, USB, Network); up to 2.0 they skipped 10 games |
| L2 / R2 | skip 10 games (in the list view: a page); up to 2.0 they changed the maker |
| L3 / R3 (the sticks pressed) | previous / next maker (All games, Favorites, Capcom, Neo Geo, ...) |
| Cross | play |
| Circle | add the game to the favorites, or take it out (2.3) |
| Triangle | settings |
| Square | the game's card: flyer, title screen, screenshot (2.6; up to 2.5: download the cover again); on the Network tab: scan the shares again |
| touch pad (2.6) | switch between the shelf and the list view |
| OPTIONS | quit FBNeo PS5 (asks first) |

**In a game:** the joystick is the D-pad or the left stick; **touchpad click = Coin**, **OPTIONS = Start**. The
buttons follow the **button layout** (Settings, CONTROLS):

| PS5 | Classic layout (games with up to 5 buttons) | Fighting (R1 R2) layout (6-button games: Street Fighter...) | Fighting (6 buttons) layout | Driving layout (2.3: Daytona USA) |
|---|---|---|---|---|
| Cross | Button 1 (Neo Geo A) | Button 4 (light kick) | Button 4 (light kick) | Button 8 (view 4) |
| Circle | Button 2 (Neo Geo B) | Button 5 (medium kick) | Button 5 (medium kick) | Button 7 (view 3) |
| Square | Button 3 (Neo Geo C) | Button 1 (light punch) | Button 1 (light punch) | Button 5 (view 1) |
| Triangle | Button 4 (Neo Geo D) | Button 2 (medium punch) | Button 2 (medium punch) | Button 6 (view 2) |
| L1 | Button 5 | -- | Button 6 (heavy kick) | Button 4 (shift down) |
| R1 | Button 6 | Button 3 (heavy punch) | Button 3 (heavy punch) | Button 3 (shift up) |
| L2 | -- | -- | -- | Button 2 (brake, as far as it is pressed) |
| R2 | -- | Button 6 (heavy kick) | -- | Button 1 (accelerator, as far as it is pressed) |
| touchpad click | Coin | Coin | Coin | Coin |
| OPTIONS | Start | Start | Start | Start |

The **Auto** layout (the default) uses **Fighting (R1 R2)**, Capcom's own PlayStation layout (punches on Square,
Triangle, R1; kicks on Cross, Circle, R2), for games with six buttons (since 2.0; up to 1.9 it was Fighting (6
buttons), heavy kick on L1), since 2.3 **Driving** for the games with more than six buttons whose first two are pedals
(Daytona USA), and the classic one for the rest. **Fighting (6 buttons)** is still there to choose. In **Custom**, any
arcade button can go to L2 or R2 too, and (2.3) Buttons 7 and 8 have rows of their own (nothing until set). A game's
pedal on L2 or R2 is pressed as far as the trigger is; on any other button, all the way or not at all.
L2 and R2 do nothing unless the layout gives them a game button: there are no hot keys on them. Games with analog
controls (wheels, dials, trackballs, guns) read
the left stick (and the right stick for a second axis or pedal).

| Combination | Does |
|---|---|
| L3 + R3 | pause menu: save / load state, slot, **DIP switches**, **Choose players** (2.1), the machine's **service** button and **test** switch (its own setup menu, on the boards that have one), settings, reset, power cycle, back to the list, quit |

That is the only combination: there is no fast forward, and saving or loading a state goes through the pause menu.

**Up to four players, and which one each controller plays (2.1, thanks to gitloth, fbneo-ps5#3).** The
controllers are the signed-in users' pads: **controller 1** is the user in front (the one who opened FBNeo PS5),
controllers 2 to 4 are the other signed-in users, in the order the console lists them. Their **light bars** say
which is which: controller 1 **blue**, 2 **red**, 3 **green**, 4 **pink**. Every controller uses the same button
layout. By default controller N plays player N.

**Choose players (the simple way):** in the pause menu (L3 + R3, under DIP switches), or from the shelf at the top of
Settings, CONTROLS, CONTROLLERS (`Choose players (press X on each controller)...`). The screen asks **"Player 1: press
X on your controller"**, then Player 2, and so on up to the game's number of players (four from the shelf): whichever
connected controller presses **X** gets that player; a controller that has joined already is passed over (who
joined is kept by user, so someone signing out while the screen is open doesn't move the others' players). The screen
lists the players as they fill (`Player 1  Controller 3 (green light)`) and the controllers, connected and free or not.
It ends by itself once every player of the game has a controller or every connected controller has joined. On
**controller 1**: **OPTIONS** ends it now (the players left get no controller; with nobody in yet it changes nothing),
**Square** starts again, **Circle** cancels (nothing changes). When it ends, the connected controllers that didn't press
X get no player, and the controllers not connected get the players left over, in order (so someone who signs in later
still plays). The
other controllers can only join. From a game's pause menu the result is kept for that game (only its players: its
buttons stay as they are) and the game resumes with the message saying who plays whom; from the shelf it is the
general setting. The X that joined doesn't reach the game.

**The list (the advanced way):** Settings, CONTROLS, **CONTROLLERS**: each controller's row
(`Controller 2 (red light), connected`) takes **Player 1** to **Player 4** or **No player** (Left / Right).
Choosing a player another controller already has **swaps** them: that controller gets this one's old player (or, when
this one had none, the lowest player left free), so each player has one controller at most and nobody silently loses
control. Each Left / Right on a row is one swap from the players as they were when the cursor came onto that row, so
stepping through the players moves one other controller at most, and stepping back to where you started puts every
controller back. In a game with fewer players, a player it doesn't have is shown dimmed. Examples:

- three people on a 4-player Sunset Riders who want the slots 1, 3 and 4: controller 3 on Player 4 (one step right;
  controller 4 gets Player 3), then controller 2 on Player 3 (one step right; controller 4 gets Player 2);
- one person on a 2-player edition who wants player 2's character: controller 1 on Player 2 (controller 2 gets
  Player 1). Controller 1's stick, buttons, coin (touchpad) and start (OPTIONS) are then player 2's.

The players are kept with the button layout: changed from the shelf's Settings, for every game (`fbneo-ps5.ini`,
`controller_1`...`controller_4` = the player's number, 0 for none); changed from a game's pause menu, for that game
only (its `.btn`, the same keys), and a clone without its own file uses its parent's (see below). A game keeps players
of its own only when you change them there (to something other than the general setting): changing a button in a
game keeps it on the general players. A `.btn` without these keys (2.0's, or a game whose players you never changed)
uses the general setting's players. Editing the files by hand: `0` is no player; a value that isn't a number is
ignored (in `fbneo-ps5.ini` that controller plays its own number, in a `.btn` it keeps the general setting's player).
A player named twice goes to the controller whose line you changed (the one that differs from controller N = player N
in `fbneo-ps5.ini`, from the general setting in a `.btn`), and the other controller gets the player left free: setting
`controller_4=1` swaps controllers 1 and 4. The log says so. When a game starts with a controller on another player,
or with controller 1 on no player of that game, a message says so for a few seconds (`Controller 1: Player 3`;
`Controller 1: Player 4 (not in this game). This game has 2 players.`).

**When someone signs in or out during a game,** the controllers after them move up or down a slot (the slots follow
the console's list of signed-in users) and so play that slot's player; the light bars change colour with them. A
message then says again who plays whom (`Controller 1: Player 1, Controller 2: Player 2`). Before 2.1 a pad that moved
up a slot could also stop answering for a few seconds; its handle now moves with it.
**The pause menu stays on controller 1** (L3 + R3 on controller 1, whatever player it plays; the other controllers'
L3 + R3 do nothing), and the menus are driven by controller 1.

**A layout per game (2.0):** Settings, CONTROLS from the shelf sets the **general layout**, the one every game uses
unless it has its own. Opened from a game's pause menu, it says whose layout it shows ("For this game: ..." or "This
game uses the general layout"), and a change there is kept for **that game only**, in
`/data/fbneo/config/<set>.btn` (next to its `.dip`): set King of Fighters' buttons without touching Street
Fighter's. A clone without its own file uses its parent set's. Since 2.1 the file also keeps which player each
controller plays (see above). **Default controls** (Default button layout up to 2.0) in a game puts it back on the
general layout and players (its file is removed; a clone whose parent has a layout gets a file saying
`layout=general`).

**DIP switches:** the pause menu's **DIP switches** shows the game's switches (difficulty, lives, coinage, cabinet,
the Neo Geo's BIOS and region...) with their current setting; **Left / Right** change one (`*` marks a setting
that isn't the game's default), **Default DIP switches** puts them all back. Changes are kept per game in
`/data/fbneo/config/<set>.dip` and set before the game starts, every time. Most games read their switches when
they start: after changing them in the pause menu, choose **Reset** (or start the game again).

## Settings

Triangle on the shelf, or "Settings" in the pause menu:

- **Video:** **shader** (see [CRT shaders](#crt-shaders); CRT Easymode style by default), screen size (fit to
  screen, integer scale, stretch), aspect ratio (the game's monitor -- 4:3, or 3:4 for vertical games --, square
  pixels, 16:9 stretched), **TATE mode** (2.5: for a screen turned on its side, see
  [TATE mode](#tate-mode-a-screen-on-its-side)), **Border** (2.6: Off, Auto, Default frame; see
  [Borders around the picture](#borders-around-the-picture)), smooth picture and scanlines (for the plain picture, with
  the shader Off), FPS counter.
- **Audio:** sound on/off, volume.
- **Emulation:** save high scores.
- **Controls:** **button layout** (Auto, Classic, Fighting, Fighting (R1 R2), Custom), then the PS5 button of
  each arcade button (Button 1 to 6, Coin, Start: Cross, Circle, Square, Triangle, L1, R1, L2, R2, OPTIONS, the
  touchpad, or none). In a game the rows show the game's own names for its buttons (`Button 1 (Weak Punch)`).
  Changing a button makes the layout Custom, starting from the one shown. Then **CONTROLLERS** (2.1): **Choose
  players** (each controller presses X in turn), then the player each controller plays (Player 1 to 4, or none;
  choosing a taken player swaps the two controllers; see [Controls](#controls)). **Default controls** goes back to Auto and controller N = player N. L3 and R3 stay for the
  pause menu.
  Saved in `fbneo-ps5.ini` (`layout`, `btn_1`...`btn_start`, `controller_1`...`controller_4`; L2 is 9 and R2 is 10
  there). From a game's pause menu, the change is for that game only (`config/<set>.btn`, the same keys; see
  [Controls](#controls)), and Default controls puts the game back on the general layout and players.
- **Library:** **Library view** (2.6: Shelf or List), download covers, **Download all borders** (2.6), show clones, show
  incomplete sets, **BIOS sets** (Cross: which BIOS sets your
  games need and whether each is there; see [ROM sets](#rom-sets)), **Network shares** (see
  [Network shares](#network-shares-smb-and-nfs); not from a game's pause menu).
- **System:** **Language** (see [Language](#language)); **Debug logs** (Off by default) -- see [Debugging](#debugging-logs-and-crashes); **Updates** -- see
  [Updates](#updates).

## Borders around the picture

While a game runs, the area around the picture can show art, such as an arcade cabinet's bezel, instead of black bars
(2.6, fbneo-ps5#8), as in Snes9x PS5 2.7 and Genesis Plus GX PS5 2.1 (Snes9x PS5's design, pull request #3 by
thatboialex). The picture sits in a window of the art (a rounded glass, for the built-in frame).

**Settings (Triangle on the shelf, or L3 + R3 in a game, then Settings) > VIDEO > Border:**

| Value | What you see |
|---|---|
| **Off** (default) | Black bars, as before. |
| **Auto** | The game's own border from `/data/fbneo/borders/FBNeo/`, else its parent's (a clone); without one, the game's bezel from The Bezel Project, downloaded the first time you play it (see below); until it lands, or for a game it has none for, `borders/FBNeo/default.png`, then `borders/default.png`; without those, the built-in frame. |
| **Default frame** | `borders/FBNeo/default.png` or `borders/default.png` if you put one there, else the built-in frame, for every game. |

It is saved as `border=0`, `1` or `2` in `fbneo-ps5.ini`. Changing it in the pause menu shows at once behind the menu.
It works with the CPU and the GPU output and every shader: the CPU draws the border and its soft edge over the picture;
with the GPU the border is drawn on the layer the menus use, clear over the picture, so the GPU's picture and its
shader show through the window. **No border while TATE mode turns the picture** (the art is drawn for a screen the right
way up); it comes back when TATE mode is Off or the game is horizontal.

**The window follows the picture.** The art is refitted until its window has the shape of the game's picture, and the
picture fills it: its **Aspect ratio** (the monitor's: 4:3, or 3:4 for a vertical game, whose bezels The Bezel Project
draws upright; square pixels; 16:9); **Stretch to 16:9**, a 16:9 window; **Integer scale**, a window exactly the
whole-multiple picture. The side art is scaled evenly and cropped, not squeezed; the 24 pixels along the window and the
corners of the window stay as drawn. A window that already has the shape (within 3%) is not touched.

**Your own borders.** Put PNG files in `/data/fbneo/borders` (over FTP, like the covers):

```
/data/fbneo/borders/
  default.png          used when a game has no border of its own (optional)
  FBNeo/
    default.png        the same, in the folder of the downloads (optional)
    sf2.png            a border for one game, named after its ROM set
    sf2.ini            optional settings for it
```

- A game's border is its set's (`sf2ce.png` for `sf2ce.zip`), else its parent's (`sf2.png`): a clone, a bootleg or
  another region of a game finds the original game's border.
- **The art:** exactly 1920x1080 pixels, a PNG with transparency (RGBA, or palette with a `tRNS` chunk), under 8 MiB.
  The clear area in the middle is the window. A file of another size, one without a clear centre, or one whose window
  is smaller than 480x270 is skipped, with a line `[border] <file>: <reason>` in `logs/boot.log`; the next choice
  applies and the game starts as usual. `boot.log` also says which file a game got
  (`[border] <set> -> <file> (<source>): window ..., rim N pixels, N ms, ...`).
- **The `.ini`** (same name as the PNG, `key=value` lines): `window=x,y,w,h`, the window in screen pixels (at least
  480x270) when it cannot be found by itself (an RGB image); `off=1`, this game has no border even when Border is Auto.
- **The Bezel Project:** its arcade bezels (`retroarch/overlay/ArcadeBezels/*.png` in
  [bezelproject-MAME](https://github.com/thebezelproject/bezelproject-MAME)) are named after the ROM sets and work as
  they are: copy them to `borders/FBNeo/`, or let the app download the ones you need.
- **Downloaded borders.** With Auto, a game that has no border of its own gets The Bezel Project's bezel for it. The app
  has the list of the 11,205 names the project has (built in from its bezelproject-MAME repository; the pictures are
  not) and looks for the game's set, then its parent's. The helper downloads the picture (100 to 400 KB) into
  `borders/FBNeo/` under the project's own name, the frame stays up until it lands, and then the game's border replaces
  it while you play. It is downloaded once. A game the project has no picture for keeps the default or built-in frame and
  is not asked about again for 30 days (`<name>.missing`).
  - **Settings > LIBRARY > Download all borders** fetches the borders of every game in the library in the background;
    the row shows how many are left.
  - Downloads need the helper (like the covers) and a network connection.
  - `border_download=0` in `fbneo-ps5.ini` turns downloading off: Auto then uses only what is in the folder, Download
    all borders does nothing, and what an earlier one asked of the helper is taken back when the game list opens.
  - The project states no licence for its pictures. The app does not include them; it fetches them from the project's
    GitHub repository on your console, only with Border on Auto or when you choose Download all borders.
- **The built-in frame** is original art, Genesis Plus GX PS5's, generated by `ps5/tools/make_default_border.py` (Python
  with Pillow and numpy; the result, `ps5/frontend/assets/borders/default.png`, is checked in and built into the app).

## CRT shaders

Every game starts through a CRT shader -- **CRT Easymode style** unless you pick another one. Twelve shaders are
built in, the same as Snes9x PS5's: the eleven CRT ones of Genesis Plus GX PS5 and ScaleFX + rAA + AA style. They
work only while a game is running (the shelf is drawn without them). Vertical games get them on their upright
picture.

**How to use them**

1. **In a game:** press **L3 + R3** to open the pause menu and choose **Settings** (on the shelf: **Triangle**).
2. **Shader** is the first row: **Left / Right** (or **Cross**) go through the list. The picture behind the menu
   changes at once, so you can compare them on the game you are playing.
3. **Circle** closes the settings; the choice is saved and used for every game from then on.
4. **Off** gives the plain picture; with it, the "Smooth picture" and "Scanlines" options apply.
5. The choice is kept in `/data/fbneo/fbneo-ps5.ini` as `shader=<number>` (the numbers below).

| `shader=` | Shader | Look | Weight | From |
|---|---|---|---|---|
| 0 | Off | the plain picture | -- | -- |
| 1 | **CRT Easymode style** (default) | flat screen, sharp, scanlines that widen on bright colours, aperture grille | medium | written for this port, after the look of EasyMode's crt-easymode |
| 2 | crt-lottes | curved screen, Gaussian beam, shadow mask, a little bloom | heavy | Timothy Lottes (public domain) |
| 3 | crt-lottes-fast | lighter Lottes: curved, 4-tap beam, aperture mask, tone mapping | medium | Timothy Lottes (public domain) |
| 4 | crt-1tap | very light, contrasty dynamic scanlines | light | fishku (CC0) |
| 5 | crt-2tap | crt-1tap with exact blending between two lines | light | fishku (CC0) |
| 6 | crt-hyllian-fast | sharp Catmull-Rom picture, strong scanlines, magenta/green dot mask | medium | Hyllian (MIT) |
| 7 | crt-nobody | curved screen with rounded corners, beam scanlines, magenta/green mask | heavy | Hyllian (MIT) |
| 8 | newpixie-mini | strongly curved TV, colour bleed, vignette, film tone | heavy | Mattias Gustavsson (Unlicense) |
| 9 / 10 | crt-blurPi-sharp / crt-blurPi-soft | light blur and screen-space scanlines (sharp or bilinear) | light | Oriol Ferrer Mesià (MIT) |
| 11 | monoCRT | a monochrome monitor (made for black-and-white pictures) | light | hunterk (public domain) |
| 12 | ScaleFX + rAA + AA style | not a CRT: pixel art redrawn smooth -- staircase edges become clean lines and curves, flat colours stay exact, then a light edge smoothing and deblur | **very heavy** | ScaleFX + rAA post-3x (Sp00kyFox, MIT) from the scalefx+rAA+aa-fast preset; its final steps rewritten for these ports |

**ScaleFX + rAA + AA style** is libretro's `scalefx+rAA+aa-fast` preset: ScaleFX redraws the picture at 3x (edges
interpolated up to six pixels long, only colours of the original), rAA removes the remaining stair-steps, then a
smoothing along the edges, the scale to the screen and a deblur. The preset's last three passes (FXAA, guest(r)'s
AA shader 4.0 and deblur) can't be built in (GPL, or no permission to copy), so original code with the same
purpose replaces them: the result is close, not identical. It is the heaviest of all: the boards with large
screens (CPS-3, Midway's 400x256) may not keep full speed with it.

They come from libretro's [slang-shaders](https://github.com/libretro/slang-shaders) (`crt/`), with their default
parameters. The GPU development backend runs the eleven CRT filters through Vulkan; ScaleFX + rAA + AA style
keeps its CPU implementation with GPU presentation. C++ implementations (`ps5/coreorbis/orbis-shims/ProsperoCrt.cpp`)
remain available for software output. Only shaders whose licence can sit with
FBNeo's (public domain, CC0, Unlicense, MIT) are built in. crt-easymode itself is GPL, so "CRT Easymode style" is
original code aiming at the same look. Every minute in a game, `boot.log` says how long the shader took per frame
(`shader N ms`); if a heavy one slows a demanding board down, pick a lighter one.

## TATE mode (a screen on its side)

Many arcade games -- most shoot'em ups (Mushihime-sama, DoDonPachi, Raiden, 1942...), Pac-Man, Galaga -- ran on a
monitor standing on its side ("tate", in Japanese; a monitor lying flat is "yoko"). On a TV lying flat FBNeo PS5 shows
them upright, at their monitor's 3:4 shape, in a column in the middle of the screen. Turn the TV or monitor on its side
and set **Settings, VIDEO, TATE mode (screen on its side)**: the game's picture is turned a quarter turn, and is shown
across the whole width of the turned screen, a third bigger each way (1080x1440 instead of 810x1080 on a 1080p screen,
with Screen size: Fit to screen; Aspect ratio: 16:9 (stretched) fills all of it).

| Choice | What it does |
|---|---|
| **Off** | As before: vertical games upright in the middle of a screen lying flat. |
| **Vertical games, screen turned right** | For a screen turned clockwise (its top edge on the right): the vertical games are shown across its whole width; the horizontal ones stay as they are (for a screen you turn back when you play them). |
| **Vertical games, screen turned left** | The same for a screen turned counter-clockwise (its top edge on the left). |
| **Every game, screen turned right** / **left** | Every game turned, the horizontal ones too (then they are upright on the turned screen, in a band across it). |

- If the picture comes out upside down, choose the other side.
- It is one setting for every game (from the shelf or from a game's pause menu). Changed in the pause menu, the paused
  picture behind the menu turns at once.
- The shaders, scanlines, screen size and aspect ratio work on the turned picture: for a vertical game the CRT shaders'
  lines then run along the screen's long side, as on a vertical arcade monitor.
- **The menus turn too (2.7, fbneo-ps5#10):** while TATE mode turns a game's picture, the pause menu and its pages
  (Settings, DIP switches, Cheats, Choose players, Netplay, BIOS sets) are drawn upright for the turned screen, a
  1080-wide column with more rows; the D-pad moves through them as you see them. **Triangle** in the pause menu
  switches them between turned and upright (the line under the box says which Triangle gives); the choice is kept in
  `fbneo-ps5.ini` as `menu_tate=` 1 (turned, the default) or 0 (upright, as up to 2.6). The shelf, the on-screen keyboard
  and the messages over the game stay as they are.
- Kept in `fbneo-ps5.ini` as `tate=` 0 (off), 1 / 2 (vertical games, screen turned right / left), 3 / 4 (every game,
  right / left).

## Cheats

2.7 (fbneo-ps5#11): **Pause menu, Cheats** lists the running game's cheats, read by FBNeo's own cheat loader and run by
its cheat engine, as FBNeo's Windows and libretro builds do.

- **The files** go in **`/data/fbneo/cheats/`** (made at the first start): FBNeo's own **`<set>.ini`** (a clone uses
  its parent's when it has none of its own; FBNeo's are at
  [finalburnneo/FBNeo-cheats](https://github.com/finalburnneo/FBNeo-cheats)), MAME's **`cheat.dat`**, MAME's XML cheats
  as **`<set>.xml`** (from [mamecheat.co.uk](https://www.mamecheat.co.uk/)'s `cheat.7z`: unpack it into the folder, the
  archive itself isn't read). Each file's cheats come under a heading with its name. (Nebula's `<set>.dat`, which
  FBNeo's Windows build reads too, isn't: its reader has no bounds.)
- **On the page:** Up / Down a cheat, **Left / Right** (or **Cross**) its option (Disabled, Enabled, or the values the
  file gives); it takes effect at once. A MAME cheat's comment shows under the box. A game with no cheat file says so,
  and where the files go.
- **Kept per game:** the cheats switched on are written to `/data/fbneo/config/<set>.cheats` (the cheat's name and its
  option) and switched on again the next time the game starts; a one-shot cheat (one that puts its values in once:
  `cheat.dat`'s, MAME's "Set") is not kept. The pause menu's Cheats row says how many are on.
- **A damaged file:** FBNeo PS5 bounds what FBNeo's loader reads (option and CPU numbers, includes, `cheat.dat`'s
  fields). Should a file still stop the app while it is read, or while the cheats kept for the game are switched on
  and its first two seconds run, the next start leaves the game's cheat files unread (the Cheats row says "Not read",
  the page why) until they change; **Read them again** on the page tries anyway.
- **Netplay:** a cheat can change the game's program, which a save state doesn't hold, so Host and Join are refused in a
  game in which a cheat was switched on (the netplay page says why): switch the cheats off, start the game again, then
  host or join. The Cheats page is greyed out while a session lasts.

## Picture and sound

- 1920x1080 output through `libSceVideoOut`, flipping on vsync. With little video memory it falls back to
  1280x720.
- The core draws in 32-bit colour (16-bit for the few drivers that need it); **vertical games are turned upright**
  (as FBNeo's own frontends turn them) and shown at their monitor's 3:4 shape in the middle of the screen, or (2.5) a
  quarter turn more for a screen on its side (see [TATE mode](#tate-mode-a-screen-on-its-side)).
- Sound through `libSceAudioOut` at 48 kHz, on its own thread; the core makes its sound at 48 kHz.
- **Speed:** boards between 58.5 and 61.5 Hz (CPS-1/2 at 59.6, the Neo Geo at 59.2, the many 60 Hz ones) run at
  the display's 60 Hz, paced by vsync -- smooth scrolling, the game up to 2.5% faster than the real board, its
  sound resampled to match (a small rate control, within 0.5%, keeps about 60 ms queued). The others (Mortal
  Kombat's 54.7 Hz, R-Type's 55 Hz, DoDonPachi's 57.55 Hz...) run at their own speed, paced by the sound.
- There is no fast forward and no rewind: one emulated frame per display frame.

## Debugging (logs and crashes)

**Turning the logs on or off:** Settings -> **SYSTEM** -> **Debug logs**. Off stops every log at once: the app
writes nothing more to `boot.log` (its last line says the logs were turned off), and the next starts -- the app,
the installer and the helper -- write no log files at all; the files of earlier runs are left as they are. On
starts writing at once. In a run that started with the logs off, it starts a new log file (`boot.log`, or
`installer.log` / `helper.log` for the helper); the one before is kept as `.prev.log`, and the new file's first
line names the version. The setting is `debug_logs=0` / `debug_logs=1` in `fbneo-ps5.ini`; it is off by default (since 1.9.1), so turn it on
if you want to report a problem.

If something fails, send the files in `/data/fbneo/logs/`: `boot.log` (the app), `installer.log` and `helper.log`,
plus the previous session's `.prev.log` files. They record every step:

- the sandbox request and who answered;
- the covers, one by one (`helper.log`: the background downloads; `boot.log`: the prefetch, when there is one);
- every `sceVideoOut*` call, and the picture's size and place on the screen;
- the controller handle and its first read;
- the sets found, their names and boards, and the ROMs a set is missing;
- the core's own messages (`[burn] ...`, `[core] ...`): the driver started, its screen, frame rate and buttons,
  ROMs found with another CRC, NVRAM and DIP switches;
- frames per second, queued audio and underruns, and the shader's time per frame, every minute in a game; since 2.3
  also the slowest frame of that minute (and the core's part of it) and the **silence refills**: when the game runs
  late the queued sound runs low, and the app then adds silence at once (`[emu] audio: ... ms of silence added`, the
  first 20 logged), heard as a short gap; and the picture's time a frame (for a game paced by the sound: on its own
  thread, how long the game waited for it, the frames not drawn).

If the app dies on a signal (the PS5's "Game or App Error" screen), a `== CRASH ==` block is written at the end of
`boot.log`: the signal, the address, the **stage** each part of the program was in (`stage[...]`: boot, shelf,
covers, emu, menu), and the return addresses, which map into `ps5/build/app/fbneo-pie.elf`.

## Known limitations

- Arcade games only: no console drivers, no Neo Geo CD.
- The PS and Create buttons are not reported by `scePadReadState`, so Coin is on the touchpad.
- No light-gun aiming beyond the left stick, no mouse, no keyboard games (mahjong panels, typing games).
- No IPS patches, no FBNeo "romdata" files, no input recording. Netplay needs a game started without cheats (2.7).
- The cover choice (2.6, Square) is made on the Internal and USB tabs: on the Network tab Square scans the shares again
  (the choice is per set, so a game on a share shows the picture chosen for the same set elsewhere, or set in
  `covers/art.txt`). No game icon of its own on the PS5 home screen yet (fbneo-ps5#9's third request).
- `.7z` sets packed with BZip2, Deflate or Zstandard, encrypted, or in a solid block over 512 MiB are refused; sample
  sets (`samples/`) must be zips.
- Network shares: SMB 2/3 and NFS 3/4, read only, up to 8; names of servers often don't resolve on the console (use
  the IP address). Beetle PCE PS5, NES FCEUmm PS5, Genesis Plus GX PS5 and Snes9x PS5 run the same network code.
- The heaviest boards (CPS-3, PGM2, Konami GX, Midway's 3D ones, and since 2.7 FinalBurn Neo's Sega Model 1 and
  Model 2 and the PlayStation-based ZN and Namco boards) depend on the PS5's CPU running FBNeo's interpreters.
  Killer Instinct's MIPS R4600 (2.2) runs at full speed on a PS5.
- Killer Instinct 1 and 2 (2.2): run on a PS5 from the console's drive; a raw KI2 `.img` is unverified (use the CHD); a
  CHD on a network share may stutter.
- Daytona USA: 2.3 to 2.6 ran it at full speed on a PS5 (the default shader on) with the port's own Model 2; 2.7 runs
  FinalBurn Neo's. One cabinet (no link play), no force feedback, no lamps.

## Building

Requirements: the [ps5-payload-dev SDK](https://github.com/ps5-payload-dev/sdk) v0.42 or newer, clang/lld 18,
perl and python3 (FBNeo's generated sources), and g++ with ASan for the tests.

```sh
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
cd ps5
make ps5 -j$(nproc)              # build/ps5/FBNeoPS5.elf (installer + helper, with the app inside)
make send PS5_HOST=192.168.0.10  # sends it to elfldr (port 9021)
make dist                        # build/dist/FBNeoPS5-v<version>.elf + the release zip + the ROM DAT
make dat                         # ps5/dat/fbneo-ps5-arcade.dat, again (after a core update or a version change)
make app                         # only build/app/PPSA99924/, to copy by hand
make test                        # Linux builds (app, installer, helper, headless core) + 848 host tests (ASan/UBSan)
make test-mips3                  # the MIPS III core alone, four builds (in make test)
make test-kinst-hdd              # Killer Instinct's hard disk alone, on synthetic CHDs (in make test)
```

The first build compiles FBNeo's 1,039 core files (about 15 minutes on 2 cores; `make core-ps5` builds just those).
The build has three stages:

1. `FBNeoPS5-helper.elf`, the helper alone.
2. `eboot.bin`: a PIE with the boilerplate's `app_crt.cpp`, FBNeo's core and the frontend.
   - The core (`ps5/core.mk`) is compiled from FBNeo's own object lists (`makefile.burn_rules`), less the
     console drivers (`ps5/tools/fbneo_sources.py`), with `makefile.sdl2`'s defines for a little-endian 64-bit
     build; the generated sources come from FBNeo's own scripts and tools (`ps5/tools/gen_headers.sh`:
     `gamelist.pl`, `m68kmake`, `ctv_make`, `pgm_sprite_create` and the `*_func.pl` scripts).
   - It is linked against static libc++, libc++abi and libunwind first (the app's own C++ runtime), then the SDK's
     stubs, with `ps5-pie.ld` + `ehframe.ld` and every symbol local; `tools/check_imports.py` then refuses any import
     of the C++ runtime from the system, any module but the eleven the app loads, and anything only libkernel_sys or
     libkernel_web has. The link also traces (`-y`) every function of the SDK's `libc.a(syscalls.o)` -- the payload
     SDK's raw system calls -- and `tools/check_syscalls.py` refuses the PIE if its code calls one (the app goes
     through libkernel's exports only).
   - Then it goes through `ps5-native-tool link` and `self --sign`, exactly like PS5SX2's `link-vk.sh`.
   - `libc.prx` goes with it, generated by `libc_builder` and checked against the published SHA-256
     (`ps5/proto/native/libc.prx.sha256`).
3. `FBNeoPS5.elf`, with the app folder built in (`eboot.bin` and the backgrounds zlib-compressed,
   `ps5/tools/pack_file.py`).

## Source layout

- **`ps5/coreorbis/main-boot.cpp`**: the app's entry point (`eboot.bin`). Asks the helper for the covers (or prefetches them), asks to leave the
  sandbox, brings up log, folders, video, sound and pads, starts the core, and hands over to the frontend on a
  thread with a 16 MiB stack. Exits through the system (`sceSystemServiceLoadExec("exit")`), as PS5SX2 does.
- **`ps5/installer/installer_main.cpp`**: `FBNeoPS5.elf` (installs the app and stays as the helper, which also downloads the covers) and, built with
  `FBNEO_HELPER_ONLY`, `FBNeoPS5-helper.elf`.
- **`ps5/coreorbis/orbis-shims/`**: the PS5 layer (video, CRT shaders, audio, pads, the sandbox request and the
  helper, the install, crash reports, notifications, `/data/fbneo` and the logs), shared with Genesis Plus GX PS5.
- **`ps5/core.mk`**, **`ps5/core/`**: the core's build; `burn_frontend.cpp` holds what FBNeo's core takes from
  its frontend (its folders, and neutral stand-ins for IPS patches, the Neo Geo CD and recordings).
- **`ps5/frontend/`**:
  - `fe_burn.cpp`: the core behind a small API -- the drivers, the ROMs from the sets' zips (by CRC, then by name;
    the set, its BIOS set and its parents), inputs, DIP switches, the picture turned upright, the sound, save
    states and NVRAM (with their layout checked on load), hiscores;
  - `fe_emu.cpp`: the running game on the PS5 -- pads and button layouts, pacing, the resampler,
    the picture and its overlays;
  - `fe_games.cpp`: the library (sets, parents, BIOS sets, the ROM check and its cache, the tabs);
  - `fe_favs.cpp` (2.3): the favorites (`favorites.txt`);
  - `fe_shelf.cpp`, `fe_covers.cpp`, `fe_prefetch.cpp`, `fe_http.cpp`: the 3D shelf, the list view (2.6) and covers
    (2.6: the title screen or screenshot chosen for a card, `covers/art.txt`);
  - `fe_border.cpp`, `fe_borderimg.cpp`, `fe_borderfetch.cpp` (2.6): the borders around the picture, the pictures'
    windows and fitting, and The Bezel Project's downloads (`data/border-index.txt`, `tools/make_border_index.py`; the
    built-in frame `assets/borders/default.png`, `tools/make_default_border.py`);
  - `fe_coverworker.cpp`, `fe_coverfetch.cpp`: the helper's background downloads, and the fetch code the app and
    the helper share;
  - `fe_tlshttp.cpp`, `fe_mbedtls_config.h`, `data/cacert.pem`: the helper's own HTTPS client (sockets, Mbed TLS,
    Mozilla's CA list);
  - `fe_menu.cpp`, `fe_settings.cpp`, `fe_text.cpp`: menus (the pause menu's DIP switches included), settings, text
    with PS5SX2's fonts;
  - `fe_netscreen.cpp`, `fe_osk.cpp`, `fe_ui.cpp`: Settings > Network shares, its on-screen keyboard and the screens'
    common drawing; `fe_tabs.h`: the shelf's storage tabs (from NES FCEUmm PS5, Beetle PCE PS5, Genesis Plus GX PS5
    and Snes9x PS5);
  - `fe_7z.cpp`: sets inside a `.7z`, read through the app's stdio calls with FBNeo's LZMA SDK;
  - `fe_hdd.cpp` (2.2): where a game's hard disk image is (MAME's layout); `src/burn/burn_hdd.cpp` reads it and keeps
    the game's writes in the `.diff`;
  - `third_party/`: minizip (unzip.c, ioapi.c), stb, Mbed TLS 3.6.7 (`mbedtls/`, its `include/` and `library/` as
    released).
- **`ps5/netfs/`**: network shares as folders (from NES FCEUmm PS5 1.1, Beetle PCE PS5 1.1.1, Genesis Plus GX PS5
  2.1.1 and Snes9x PS5): `shares.txt` (`netfs_share.cpp`, `netfs_edit.cpp`), the connections and their watchdog
  (`netfs_core.cpp`), folder listings and file blocks with read-ahead (`netfs_cache.cpp`), the libc calls for
  `/smb/...` and `/nfs/...` paths (`netfs_vfs.cpp`, `netfs_wrap.cpp`: the link's `--wrap` list, so the frontend,
  minizip and the 7z reader read a share like a drive), the SMB and NFS backends (`backend_smb.cpp`,
  `backend_nfs.cpp`) and the console's socket and resolver shims (`netfs_shims_ps5.cpp`).
  **`ps5/third_party/libsmb2/`**, **`ps5/third_party/libnfs/`**: the two libraries, as the other ports carry them. On
  the host, `ps5/host/netfs_dirbackend.cpp` turns a share into a local folder (`FBNEO_HOST_NETFS_DIR`); netfs's own
  tests are `test-netfs` (an in-memory share), `make test-nfs` (the NFS backend on a mock and on loopback sockets),
  `make test-nfs-server` (a real unfsd), `smb-test` (a real Samba, skipped without `smbd`), `make test-tabs`, and the
  7z reader's `make test-7z` (the archives in `ps5/tests/7z/`, made by `tests/make_7z_fixtures.py`). 2.2:
  `make test-mips3` (the MIPS III core in four builds, `tests/test_mips3.cpp`) and `make test-kinst-hdd` (the hard disk
  module and the IDE controller on CHDs `tests/make_chd.py` makes, `tests/test_kinst_hdd.cpp`). (2.3 to 2.6 also had
  `make test-cpus` and `make test-model2-video` for the port's own Sega Model 2, gone in 2.7 with it.)
- **Since 2.7** (FinalBurn Neo `31979b6`): FBNeo's cheat file loader `src/burner/conc.cpp` is built with the burner
  headers of FBNeo's headless frontend (`src/burner/headless`), what it takes from a frontend written in
  `ps5/core/burn_frontend.cpp`; FinalBurn Neo's `thready.h` runs its worker threads on the PS5's pthreads; the
  PlayStation CPU is built without its recompiler (`PSX_NO_DRC`) and the MIPS III one stays off.
- **`ps5/proto/native/`**: ps5-native-app-boilerplate's tools (BlackBearReloaded, GPL-3.0), taken from PS5SX2 and
  PS5_Vulkan (mihawk-99): `ps5-native-tool`, `app_crt.cpp`, `ps5-pie.ld`, `libc_builder.cpp` and its manifests.
- **`ps5/app/sce_sys/`**: param.json, icon and backgrounds; `ps5/tools/make_art.py` encodes the background.
- **`ps5/host/`** and **`ps5/tests/`**: the PS5 functions implemented on Linux (`sce_host.cpp`), the core alone
  on Linux (`fbneo_headless.cpp`: the drivers, a set's ROMs, the ROM DAT (`fbneo_dat.cpp`, with FBNeo's
  `src/burner/dat.cpp`), a run with a state saved and loaded back, NVRAM,
  DIP switches saved and read back and in place before a driver starts, a frame's and a save state's time, a driver's palette made at start), the
  stand-in ROM sets (`make_fake_set.py`: every ROM a driver lists, with its name and its CRC, as FBNeo's split
  sets are made), the test programs (`tests/data`: a tiny Z80 program on the Pac-Man board, red screen, green
  while the joystick or the button is pressed), and the 848 tests: picture, rotation, input and states on a
  vertical and a horizontal game, TATE mode's quarter turns (2.5: each choice on three games), the library (parents, BIOS sets, incomplete sets, the check's cache), a set with
  a ROM missing, DIP switches, button layouts (a layout per game, a clone using its parent's, Auto's Fighting (R1 R2) for 6-button games), sound latency and pacing by the sound, 720p, install (packed
  files), covers (flyer, parent's flyer, screenshot, 404, the no-cover card's arcade panel with a long title below it), tabs and clones, the CRT shaders (each one, both
  orientations, under ASan/UBSan), settings, no fast forward or rewind, the pause menu's Service, the pad, the helper and sandbox request
  (unknown titles refused, slow clients, links), covers downloaded by the helper while the shelf runs (and the
  prefetch with an older helper), debug logs, 26 boards started under ASan with a state round trip, Cabal's
  palette, the DIP switches set before a driver starts, Settings' BIOS sets screen (missing, OK, incomplete), L2 / R2 as game buttons, NVRAM, the helper's HTTPS (a local server with a test certificate authority:
  a certificate from another authority or for another name refused, chunked answers, redirects, the connection
  kept), and the fixes of the 1.0 code review (merged sets, clones of a hidden parent,
  the check's version, repeated DIP switch names, ROMs larger than the set says); the network shares (a local folder
  standing in for the NAS: sets with their parent and BIOS started from a share, a big set on a slow link, a BIOS set
  missing, the background check and its read errors, Settings stopping it, the Network shares screen typed with its
  keyboard, the storage tabs, their translations); the `.7z` sets (every method and refusal, a `.7z` set started
  from the shelf, a `.7z` clone on a share, an encrypted set and a block over the limit refused with the reason on
  the screen); the fixes of the 2.0 review (a share that drops or reconnects while the background check runs, Connect
  again in Settings, a zip directory cut by a read error, the check's cancel, a `.7z` letting go of its block); 2.2:
  Killer Instinct (the CHD's lookup, the shelf's notes and messages in English and German, a CHD copied while the shelf
  is open, a clone with its parent's CHD on a share, states, the `.diff` written by the periodic save, the pause menu, a
  save state and the end, set aside and put back, saving off, no thread, out of memory), 15 Midway sets under ASan,
  the app's imports and C++ runtime, the version stamp, ShadowMount+'s folder and the helper's HTTP limits; 2.3 (on
  FinalBurn Neo's driver since 2.7): Daytona USA's four stand-in sets under ASan and UBSan with a state round trip, the
  controls followed from the pad to the picture through stand-in programs for the I/O board's Z80 and the i960
  (`tests/make_model2_standin.py`: the steering, a pedal half and fully pressed, coin and start), the I/O board's ROM
  missing or in the game's zip, the country made USA in a saved EEPROM and on the first start (a synthetic block, one
  reset), the DAT, and in the app the Driving layout, a trigger's pressure on the accelerator, buttons 7 and 8; 2.7:
  the merged core (its drivers, a ZN-1 board, the sources as upstream has them but four files), the menus turned with
  a TATE picture both ways with Triangle and `menu_tate`, and the cheats in FBNeo's and MAME's formats (written into
  the game's memory, kept per game, switched on again, the Cheats page and its pause menu row).

## License and credits

- **FBNeo** (Team FB Neo, [github.com/finalburnneo/FBNeo](https://github.com/finalburnneo/FBNeo)): its own licence,
  `src/license.txt`, given in full below. It is **non-commercial**: FBNeo PS5 may not be sold, leased, rented or
  used to seek monetary profit in any way, no donations may be asked for it, every change to the source is public
  (this repository), and it is distributed without ROMs. As FBNeo uses MAME code, the MAME licence applies too.
  The libraries in FBNeo keep their own licences (listed in `src/license.txt`).
- **New code in `ps5/`**: MIT (each file says so), shared with Snes9x PS5, Mesen2 PS5 and Genesis Plus GX PS5; as
  part of FBNeo PS5 it is distributed under FBNeo's licence.
- **The home-screen idea** follows [PS5SX2](https://github.com/Swordpdf/PS5SX2) (Spyros): the PS5 layer's
  pattern (Prospero* shims, kernel toast, `/data` layout, the sandbox request, the cover prefetch and exiting
  through the system).
- **ps5-payload-dev SDK** (John Törnblom): toolchain, CRT, kernel access and import stubs (GPLv3+).
- **ps5-native-app-boilerplate** (BlackBearReloaded, GPL-3.0-or-later): `ps5-native-tool`, `app_crt.cpp`,
  `app_cpp_runtime.cpp`, `ps5-pie.ld` and the `libc.prx` generator, via PS5SX2 and PS5_Vulkan (mihawk-99).
- The VideoOut tiling and setup follow the SDK's SDL2 port (zlib license).
- **Killer Instinct's code from upstream FBNeo** (2.2): the MIPS III core (`src/cpu/mips3`, "based in part on the
  MAME MIPS III core by Aaron Giles"), the ADSP-2100 core and the Midway sound and IDE code come from MAME, whose parts
  by Aaron Giles are **BSD-3-Clause** (as their headers say); libchdr (Romain Tisserand, BSD-3-Clause,
  `src/dep/libs/libchdr/LICENSE.txt`) reads MAME's CHD format. They are part of FBNeo and used under its licence.
- **Sega Model 1 and Model 2** (2.7): FinalBurn Neo's own drivers, based on MAME's (R. Belmont, Olivier Galibert,
  ElSemi, Angelo Salese and others, as their headers say), part of FBNeo under its licence. (2.3 to 2.6 carried the
  port's own port of MAME's Model 2, commit `b7f483f`, BSD-3-Clause, now gone.)
- **Cheats** (2.7): FBNeo's cheat loader (`src/burner/conc.cpp`) and cheat engine (`src/burn/cheat.cpp`), part of FBNeo.
- **minizip** (Gilles Vollant) and **zlib** (FBNeo's copy, for the installer's unpacking too): zlib license.
- **LZMA SDK** (Igor Pavlov, [7-zip.org/sdk.html](https://www.7-zip.org/sdk.html)), FBNeo's copy in `src/dep/libs/lib7z`
  (25.01): public domain; only its C 7z decoder is built in.
- **libsmb2** (Ronnie Sahlberg and contributors, [github.com/sahlberg/libsmb2](https://github.com/sahlberg/libsmb2))
  and **libnfs** (Ronnie Sahlberg and contributors, [github.com/sahlberg/libnfs](https://github.com/sahlberg/libnfs)):
  LGPL-2.1-or-later, linked statically into the app for the network shares. Their full source, with the few changes
  Snes9x PS5 made (`ps5/third_party/libnfs/PATCHES.md`, `ps5/third_party/libsmb2/README.snes9xps5`), is in this
  repository, together with everything needed to rebuild and relink the app with a modified version. libsmb2 also
  contains code under other terms: "derived from the RSA Data Security, Inc. MD4 Message-Digest Algorithm",
  public-domain AES and MD5, and the RFC 4634 SHA/HMAC code (its notices are in the files); libnfs's generated RPC
  code is under its BSD licence.
- **The borders** (2.6: `fe_border*.cpp`, the border drawing in `ProsperoVideo.cpp`, the two download lanes of
  `fe_coverworker.cpp` and the built-in frame) come from Genesis Plus GX PS5 2.1, which took them from Snes9x PS5 2.7,
  where they are by [thatboialex](https://github.com/thatboialex) (pull request
  [#3](https://github.com/MisterTemaki/snes9xPS5/pull/3)); MIT. **The Bezel Project**'s pictures
  ([github.com/thebezelproject](https://github.com/thebezelproject)) are not part of FBNeo PS5: only their names are
  built in, and the app downloads a picture on the console when Border is Auto (the project states no licence for them).
- **The network share code** (`ps5/netfs/`, the Network shares screen, the on-screen keyboard) and the shelf's storage
  tabs come from NES FCEUmm PS5 1.1 (and Beetle PCE PS5 1.1.1, Genesis Plus GX PS5 2.1.1), which took them from
  Snes9x PS5, where they are by [thatboialex](https://github.com/thatboialex) (pull request
  [#3](https://github.com/MisterTemaki/snes9xPS5/pull/3)). The 7z reader (`fe_7z.cpp`) is NES FCEUmm PS5 1.1's.
- **Mbed TLS** 3.6.7 ([github.com/Mbed-TLS/mbedtls](https://github.com/Mbed-TLS/mbedtls), the Mbed TLS
  contributors): Apache-2.0 (`ps5/frontend/third_party/mbedtls/LICENSE`).
- **Mozilla's CA certificate list** (`ps5/frontend/data/cacert.pem`, as packaged by
  [certifi](https://github.com/certifi/python-certifi) 2026.07.22): MPL-2.0.
- **CRT shaders** from libretro's [slang-shaders](https://github.com/libretro/slang-shaders), rewritten for the CPU:
  crt-lottes and crt-lottes-fast (Timothy Lottes, public domain), crt-1tap and crt-2tap (fishku, CC0), monoCRT
  (hunterk, public domain), newpixie-mini (Mattias Gustavsson, Unlicense), crt-hyllian-fast and crt-nobody
  (Hyllian, MIT), crt-blurPi (Oriol Ferrer Mesià, MIT), ScaleFX and rAA post-3x (Sp00kyFox, MIT). Their notices are in `ps5/THIRD_PARTY_SHADERS.md`. "CRT
  Easymode style" is original code; the look it follows is EasyMode's crt-easymode.
- **stb_image / stb_image_resize2 / stb_truetype** (Sean Barrett): public domain or MIT.
- **UI fonts**, the same as PS5SX2's, in `ps5/frontend/assets/fonts/` with their licenses: Roboto Regular (Google,
  Apache 2.0), PromptFont (Yukari "Shinmera" Hafner, SIL OFL 1.1), Font Awesome Brands (Fonticons, Inc.; font
  SIL OFL 1.1, icons CC BY 4.0).
- **Icon and background:** the art chosen for the project (`ps5/app/sce_sys/icon-source.png`,
  `ps5/app/sce_sys/background-source.png`). The games, their characters and names, and the boards'
  and makers' names and logos are trademarks of their owners; this port is not affiliated with or endorsed by any
  of them, nor by Team FB Neo.
- **Covers:** [libretro-thumbnails](https://github.com/libretro-thumbnails) (FBNeo - Arcade Games), downloaded on
  the console, not included.
- **Port:** [github.com/MisterTemaki](https://github.com/MisterTemaki).

### FBNeo licence

The full text of FBNeo's licence (`src/license.txt`), verbatim:

<details>
<summary>src/license.txt</summary>

```
You may freely use, modify, and distribute both the FB Neo source code and binary, however the following restrictions apply to the FB Neo original material (see below for a list of libraries with differing licenses, please consult their respective documentation for more information):

 - You may not sell, lease, rent or otherwise seek to gain monetary profit from FB Neo;
 - You must make public any changes you make to the source code;
 - You must include, verbatim, the full text of this license;
 - You may not distribute FB Neo with ROM images unless you have the legal right to distribute them;
 - You may not ask for donations to support your work on any project that uses the FB Neo source code.

FB Neo can currently be obtained from https://neo-source.com.

FB Neo would not exist without a lot of code from the MAME project. The MAME project is subject to its own license, which can be found at https://raw.githubusercontent.com/mamedev/mame/5cef4e1f91010f0d573bbd662208979fa39e73ec/docs/mamelicense.txt. Due to the use of MAME code in FB Neo, FB Neo is also subject to the terms of the MAME license.

FB Neo is based on Final Burn (formally at http://www.finalburn.com), see additional text below.
Musashi MC68000/MC68010/MC68EC020 CPU core by Karl Stenerud (http://www.mamedev.org).
A68K MC68000 CPU core by Mike Coates & Darren Olafson (http://www.mamedev.org).
Z80 CPU core by Juergen Buchmueller (http://www.mamedev.org).
ARM CPU core by Bryan McPhail, Phil Stroffolino (http://www.mamedev.org).
ARM7 CPU core by Steve Ellenoff (http://www.mamedev.org).
H6280 CPU core by Brian McPhail (http://www.mamedev.org).
HD6309 CPU core by John Butler, Tim Lindner (http://www.mamedev.org).
I8039 CPU core by Mirko Buffoni (http://www.mamedev.org).
Konami CPU core by MAMEdev (http://www.mamedev.org).
M6502 CPU core by Juergen Buchmueller (http://www.mamedev.org).
M6800/M6801/M6802/M6803/M6808/HD63701/NSC8105 CPU core by MAMEdev (http://www.mamedev.org).
M6805 CPU core by MAMEdev (http://www.mamedev.org).
M6809 CPU core by John Bulter (http://www.mamedev.org).
NEC V20/V30/V33 CPU core by MAMEdev (http://www.mamedev.org).
PIC16C5X CPU core by Tony La Porta (http://www.mamedev.org).
S2650 CPU core by Juergen Buchmueller (http://www.mamedev.org).
SH-2 CPU core by Juergen Buchmueller (http://www.mamedev.org).
TLCS90 CPU core by Luca Elia (http://www.mamedev.org).
ADSP21XX CPU core by Aaron Giles (http://www.mamedev.org).
AY8910/YM2149 sound core by various authors (http://www.mamedev.org).
C6280 sound core by Charles MacDonald (http://cgfm2.emuviews.com).
DAC sound core by MAMEdev (http://www.mamedev.org).
ES8712 sound core by MAMEdev (http://www.mamedev.org).
ICS2115 sound core by O.Galibert, El-Semi (http://www.mamedev.org).
IREM GA20 sound core by MAMEdev (http://www.mamedev.org).
K005289 sound core by Brian McPhail (http://www.mamedev.org).
K007232 sound core by MAMEdev (http://www.mamedev.org).
K051649 sound core by Brian McPhail (http://www.mamedev.org).
K053260 sound core by MAMEdev (http://www.mamedev.org).
K054539 sound core by MAMEdev (http://www.mamedev.org).
MSM5205 sound core by Aaron Giles (http://www.mamedev.org).
MSM5232 sound core by MAMEdev (http://www.mamedev.org).
RF5C68 sound core by MAMEdev (http://www.mamedev.org).
SAA1099 sound core by Juergen Buchmueller, Manuel Abadia (http://www.mamedev.org).
Sega PCM sound core by MAMEdev (http://www.mamedev.org).
SN76496 sound core by Nicola Salmoria (http://www.mamedev.org).
UPD7759 sound core by Juergen Buchmueller, Mike Balfour, Howie Cohen, Olivier Galibert, Aaron Giles (http://www.mamedev.org).
VLM5030 sound core by Tatsuyuki Satoh (http://www.mamedev.org).
X1010 sound core by Luca Elia, Manbow-J (http://www.mamedev.org).
Y8950/YM3526/YM3812 sound core by Jarek Burczynski & Tatsuyuki Satoh (http://www.mamedev.org).
YM2151 sound core by Jarek Burczynski (http://www.mamedev.org).
YM2203/YM2608/YM2610/YM2612 sound cores by Jarek Burczynski & Tatsuyuki Satoh (http://www.mamedev.org).
YM2413 sound core by Jarek Burczynski (http://www.mamedev.org).
YMF278B sound core by R. Belmont & O.Galibert (http://www.mamedev.org).

Uses SMS Plus by Charles MacDonald (http://www.techno-junk.org).

7Z functionality provided by LZMA SDK (http://www.7-zip.org/sdk.html).
PNG functionality provided by libspng (https://libspng.org/).
Zip functionality provided by zlib (http://www.zlib.net).
Zip functionality also provided by kuba zip (https://github.com/kuba--/zip)
FLAC and MP3 functionality provided by dr_libs (https://github.com/mackron/dr_libs).

Uses Xbyak (JIT assembler for x86/x64) by Herumi (https://github.com/herumi/xbyak)

Some graphics effects provided by the Scale2x, 2xPM, Eagle Graphics, 2xSaI, hq2x/hq3x/hq4x, hq2xS/hq3xS/SuperEagle/2xSaI (VBA), hq2xS/hq3xS/hq2xBold/hq3xBold/EPXB/EPXC (SNES9X ReRecording) and SuperScale libraries (http://scale2x.sourceforge.net, http://2xpm.freeservers.com, http://retrofx.com, http://elektron.its.tudelft.nl/~dalikifa, http://www.hiend3d.com, http://code.google.com/p/vba-rerecording, http://code.google.com/p/snes9x151-rerecording, http://nebula.emulatronia.com).

IntegerScaling library for pixel-perfect integer-ratio scaling by Marat Tanalin (https://github.com/Marat-Tanalin/integer-scaling)

Miscellaneous other components from various sources. Copyright and license information are contained in the relevant parts of the source code.

All material not covered above Â© 2004-2025 Team FB Neo.

DISCLAIMER: The authors of FB Neo don't guarantee its fitness for any purpose, implied or otherwise, and do not accept responsibility for any damages whatsoever that might occur when using FB Neo. All games emulated by FB Neo, including any images and sounds therein, are copyrighted by their respective copyright holders. FB Neo DOES NOT INCLUDE any ROM images of emulated games.

The following information and license conditions accompanied the original Final Burn emulator. They also apply to FB Neo:

"Copyright (c)2001 Dave (formally of www.finalburn.com), all rights reserved. This refers to all code except where stated otherwise (e.g. unzip and zlib code)."

"You can use, modify and redistribute this code freely as long as you don't do so commercially. This copyright notice must remain with the code. If your program uses this code, you must either distribute or link to the source code. If you modify or improve this code, you must distribute the source code improvements."

"Dave"
"Former Homepage: www.finalburn.com"
"E-mail: dave@finalburn.com"


Portions Copyright © 1997-2022 MAMEdev and contributors
Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

Portions Copyright © 1997-2015 Nicola Salmoria and the MAME team
Unless otherwise explicitly stated, all code in MAME is released under the
following license:

Copyright Nicola Salmoria and the MAME team
All rights reserved.

Redistribution and use of this code or any derivative works are permitted
provided that the following conditions are met:

* Redistributions may not be sold, nor may they be used in a commercial
product or activity.

* Redistributions that are modified from the original source must include the
complete source code, including the source code for all components used by a
binary built from the modified sources. However, as a special exception, the
source code distributed need not include anything that is normally distributed
(in either source or binary form) with the major components (compiler, kernel,
and so on) of the operating system on which the executable runs, unless that
component itself accompanies the executable.

* Redistributions must reproduce the above copyright notice, this list of
conditions and the following disclaimer in the documentation and/or other
materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.


libspng:

BSD 2-Clause License

Copyright (c) 2018-2023, Randy <randy408@protonmail.com>
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

* Redistributions of source code must retain the above copyright notice, this
  list of conditions and the following disclaimer.

* Redistributions in binary form must reproduce the above copyright notice,
  this list of conditions and the following disclaimer in the documentation
  and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH 
```

</details>

---

Made in Brazil
