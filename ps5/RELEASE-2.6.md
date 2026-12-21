## New: borders around the picture

Requested by Retroid84 in [#8](https://github.com/MisterTemaki/fbneo-ps5/issues/8), as in Snes9x PS5 and Genesis Plus GX PS5.

- **Settings > VIDEO > Border**, below TATE mode: **Off** (the default, black bars as before), **Auto** or **Default frame**.
- **Auto** shows the game's own border from `/data/fbneo/borders/FBNeo/` (named after its ROM set: `sf2.png`), else its parent's (a clone uses the original game's), else the game's arcade bezel from [The Bezel Project](https://github.com/thebezelproject/bezelproject-MAME), which the helper downloads the first time you play it. Until it lands, or for a game the project has no bezel for, the default frame is shown.
- **Default frame** shows `borders/FBNeo/default.png` or `borders/default.png` if you put one there, else the frame built into the app, for every game.
- Vertical games get their upright bezels; the window follows the picture's shape (aspect ratio, Stretch to 16:9, Integer scale).
- It works with the CPU and the GPU output and every shader. Changing it in the pause menu shows it at once behind the menu.
- **Settings > LIBRARY > Download all borders** fetches the bezels of every game in the library in the background.
- No border while TATE mode turns the picture.
- The app includes only the list of The Bezel Project's names (11,205 arcade bezels), never the pictures: they are downloaded on the console, only with Border on Auto or when you choose Download all borders. `border_download=0` in `fbneo-ps5.ini` turns the downloads off.

## New: the list view

Requested by chanksworld in [#9](https://github.com/MisterTemaki/fbneo-ps5/issues/9).

- **The touch pad** on the shelf switches between the 3D shelf and a list. **Settings > LIBRARY > Library view** sets it too; it is kept.
- The list shows fourteen games at a time (a clone a little to the right, a favorite with its star, the year at the end of the line), with the selected game's cover and its details on the right: title, version, board, maker, year, set name and parent, and what keeps it from starting.
- **Up / Down:** a game (hold to speed up). **L2 / R2:** a page. **Left / Right:** the previous / next letter. The other buttons work as on the shelf.

## New: other pictures for a card

Also from [#9](https://github.com/MisterTemaki/fbneo-ps5/issues/9).

- **Square** on a game switches its card between its **flyer**, its **title screen** and a **screenshot**, from libretro-thumbnails' FBNeo collection; a short message says which.
- The picture chosen is downloaded the first time (`covers/FBNeo-Titles/`, `covers/FBNeo-Snaps/`); the card shows the flyer meanwhile, and a game the server has none for says so on its line.
- The choice is kept per set in `/data/fbneo/covers/art.txt`.
- Up to 2.5, Square downloaded the cover again; a picture the server didn't have is still asked for again when Square comes back to it. On the Network tab, Square still scans the shares again.

The third request of #9, a game's own icon on the PS5 home screen, is planned for a later version.

The new code is covered by automated tests in `ps5/tests`: the border lookup, the pictures' windows and fitting, the border drawing on the CPU and for the GPU, the helper's download lanes, the list view, the cover choices and their downloads.

## Updating

- **From 2.5 or earlier:** Settings > SYSTEM > Updates offers 2.6 from the app. Or send `FBNeoPS5-v2.6.elf` to your payload loader. It updates the existing app under the same title ID (PPSA99924).
- **The helper listens on a new port, 9098** (it was 9092 from 1.9 to 2.5), because 2.5's helper can't download the borders or the other pictures. After an update from the app, the app starts its own helper through the ELF loader, as it does when no helper runs; a 2.5 helper still running is left alone until the console restarts (both may download the same covers meanwhile, each with its own temporary files, and the count of covers left may jump between their two numbers).
- **Your autoload:** replace `FBNeoPS5-v2.5.elf` with `FBNeoPS5-v2.6.elf`. An older ELF leaves a newer app alone, but its helper is the old one.

## Files

- **`FBNeoPS5-v2.6.elf`:** the installer. It embeds the app.
- **`FBNeoPS5-v2.6-PPSA99924.zip`:** the app package the in-app update downloads (GPU build).
- **`FBNeoPS5-v2.6-arcade.dat`:** the arcade DAT for ROM checks.
- **`fbneo-ps5-v2.6-src.zip`:** the source at this release (`git archive`).
- **`fbneo-ps5-v2.6.bundle`:** the branch `fb26` on top of 2.5 (`git fetch <file> fb26:fb26`).
- **`sha-fbneo-v2.6.txt`:** SHA-256 for every file.

The installed app identifies itself as **FBNeo 1.0.0.3 - PS5 2.6**.

Credits: PS5SX2 and [github.com/MisterTemaki](https://github.com/MisterTemaki). The borders' code is Snes9x PS5's (pull request #3 by thatboialex), by way of Genesis Plus GX PS5.
