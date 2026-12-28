## FinalBurn Neo brought up to date

Reported by ciberspaciogdl in [#12](https://github.com/MisterTemaki/fbneo-ps5/issues/12): some ROM sets had changed in the latest FBNeo, so their CRCs didn't match.

- The core is now **FinalBurn Neo at commit `31979b6` (2026-12-28)**, merged into the port. 2.6 was built on `658540d` (2026-10-08) plus a few upstream commits.
- **The arcade DAT has 9,304 sets** (2.6: 8,393): 930 new ones, 97 whose ROMs changed (names, sizes or CRCs, as in FBNeo's own DAT), and 19 that FBNeo removed or merged into another set.
- **New boards:** FinalBurn Neo's Sega **Model 1** (14 sets) and **Model 2** (83 sets), Sony **ZN-1 and ZN-2** and Namco **System 10, 11 and 12** (193 sets), and the other drivers FBNeo added since October.
- **Killer Instinct:** the versions that were sets of their own (`kinst13`, `kinst14`, `kinstp47`, `kinst15ai`, `kinst210`, `kinst211`, `kinst213`, `kinst214ai`) are now program ROMs inside `kinst.zip` and `kinst2.zip`, picked with the **BIOS** DIP switch (pause menu > DIP switches). `kinst2uk` is the KI2 upgrade kit. The CHDs stay where they were (`kinst/kinst.chd`, `kinst2/kinst2.chd`).
- **Daytona USA** now runs on FinalBurn Neo's own Model 2 driver instead of the port's (2.3 to 2.6). The sets, the Driving layout and the pedals on R2 / L2 are the same, and the game still starts in English. `model1io.zip` is FinalBurn Neo's set now: it needs `epr-14869.25` (Virtua Racing's I/O board ROM) besides Daytona USA's `epr-14869c.25`, which was enough up to 2.6. The link board is FinalBurn Neo's (one cabinet), so the Link ID is no longer changed. Save states made with 2.3 to 2.6 don't load (another driver): the app says so and leaves the game as it is.
- Save states of other games whose drivers FBNeo changed since October may not load either; the app says so in the same way.
- The PlayStation CPU of the ZN and Namco boards runs on its interpreter (its recompiler is left out). FinalBurn Neo's soundtrack packs and MAME-style artwork are off, so the games look and sound as before. Samples in FLAC or MP3 are read too.

## New: the menus turn with the picture in TATE mode

Requested by chanksworld in [#10](https://github.com/MisterTemaki/fbneo-ps5/issues/10).

- When TATE mode turns a game's picture, the **pause menu and its pages** (Settings, DIP switches, Cheats, Choose players, Netplay, BIOS sets) are turned with it, so they read the right way up on the turned screen. The D-pad moves through them as you see them.
- **Triangle** in the pause menu switches them between **turned** and **upright**. The choice is kept (`menu_tate` in `fbneo-ps5.ini`), and the line under the pause menu says what Triangle does.
- The game list, and a game TATE mode doesn't turn, stay as they were. The on-screen keyboard stays upright.

## New: cheats

Requested by bloodrosso in [#11](https://github.com/MisterTemaki/fbneo-ps5/issues/11).

- **Pause menu > Cheats** lists the game's cheats with their options. **Left / Right** (or **Cross**) change one; it takes effect at once.
- Put the cheat files in **`/data/fbneo/cheats/`** (the app makes the folder): FBNeo's own `<set>.ini` files (the clone uses its parent's when it has none), MAME's `cheat.dat`, and MAME's XML cheats as `<set>.xml` (unpack `cheat.7z`: the archive itself isn't read). They are read by FBNeo's own cheat loader, with bounds added for damaged files; files that still stopped the app (while read, or in the game's first seconds with them) are left unread at the next start until they change, and **Read them again** on the Cheats page tries anyway. FBNeo's `.ini` files are at [finalburnneo/FBNeo-cheats](https://github.com/finalburnneo/FBNeo-cheats); MAME's XML cheats at [mamecheat.co.uk](https://www.mamecheat.co.uk/).
- The cheats you switch on are kept per game in `/data/fbneo/config/<set>.cheats` and switched on again the next time the game starts (one-shot cheats aren't kept).
- **Netplay:** a cheat can change the game's program, which netplay can't share, so Host / Join are refused in a game in which a cheat was switched on: switch the cheats off and start the game again first. The Cheats page is greyed out during a session.

The new code is covered by automated tests in `ps5/tests`: the merged core (its drivers, a ZN-1 board, Daytona USA's controls and country on FinalBurn Neo's driver), the turned menus in both directions with Triangle, and the cheats in FBNeo's and MAME's formats, written into the game's memory, kept and switched on again.

## Updating

- **From 2.6 or earlier:** Settings > SYSTEM > Updates offers 2.7 from the app. Or send `FBNeoPS5-v2.7.elf` to your payload loader. It updates the existing app under the same title ID (PPSA99924).
- **Your autoload:** replace `FBNeoPS5-v2.6.elf` with `FBNeoPS5-v2.7.elf`. The helper still listens on port 9098.
- **ROM sets:** check them against `FBNeoPS5-v2.7-arcade.dat`. The 97 changed sets and the Killer Instinct versions need FBNeo's current ROMs.

## Files

- **`FBNeoPS5-v2.7.elf`:** the installer. It embeds the app.
- **`FBNeoPS5-v2.7-PPSA99924.zip`:** the app package the in-app update downloads (GPU build).
- **`FBNeoPS5-v2.7-arcade.dat`:** the arcade DAT for ROM checks.
- **`fbneo-ps5-v2.7-src.zip`:** the source at this release (`git archive`).
- **`fbneo-ps5-v2.7.bundle`:** the branch `fb27` on top of 2.6 (`git fetch <file> fb27:fb27`).
- **`sha-fbneo-v2.7.txt`:** SHA-256 for every file.

The installed app identifies itself as **FBNeo 1.0.0.3 - PS5 2.7**.

Credits: PS5SX2 and [github.com/MisterTemaki](https://github.com/MisterTemaki). FinalBurn Neo by the FBNeo team; its cheat loader and cheat engine are FBNeo's own.
