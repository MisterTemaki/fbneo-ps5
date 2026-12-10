## New: TATE mode (a screen on its side)

Requested by chanksworld in [#7](https://github.com/MisterTemaki/fbneo-ps5/issues/7).

- **Settings > VIDEO > TATE mode (screen on its side)**, below Aspect ratio, turns the picture a quarter turn so you can play with the TV or monitor standing up.
- **Off:** as before.
- **Vertical games, screen turned right / left:** only vertical games turn; horizontal games stay as they are.
- **Every game, screen turned right / left:** all games turn, including horizontal ones.
- "Right" means the screen is turned clockwise, and "left" anticlockwise. The hint under the option explains "right".
- With the screen standing up and Screen size on Fit to screen (the default), a vertical game fills the full width of the screen, a third larger in each direction (1080x1440 instead of 810x1080).
- Changing the option in the pause menu turns the picture behind the menu straight away.
- The menus stay as they are (sideways on a turned screen).

The 2.5 test build was checked on a PS5 before this release. The TATE logic is covered by automated tests in `ps5/tests` (a test program draws a blue band on one side of the picture and checks where it goes for each option, in three games).

## Updating

- **From 2.4 or earlier:** Settings > SYSTEM > Updates offers 2.5 from the app. Or send `FBNeoPS5-v2.5.elf` to your payload loader. It updates the existing app under the same title ID (PPSA99924).

## Files

- **`FBNeoPS5-v2.5.elf`:** the installer, approximately 30.5 MB. It embeds the app.
- **`FBNeoPS5-v2.5-PPSA99924.zip`:** the app package the in-app update downloads (GPU build).
- **`FBNeoPS5-v2.5-arcade.dat`:** the arcade DAT for ROM checks.
- **`fbneo-ps5-v2.5-src.zip`:** the source at this release (`git archive`).
- **`fbneo-ps5-v2.5.bundle`:** the branch `fb25` on top of 2.4 (`git fetch <file> fb25:fb25`).
- **`sha-fbneo-v2.5.txt`:** SHA-256 for every file.

The installed app identifies itself as **FBNeo 1.0.0.3 - PS5 2.5**.

## Credits

PS5SX2 (the PCSX2 port) for the installer layout; [github.com/MisterTemaki](https://github.com/MisterTemaki). Thanks to chanksworld for the TATE request.
