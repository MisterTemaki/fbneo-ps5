// FBNeo PS5 frontend (2.6, fbneo-ps5#8): the border around the picture (art in /data/fbneo/borders, see ps5video::Border).
// Snes9x PS5 2.7's borders (pull request #3 by thatboialex), as Genesis Plus GX PS5 2.1 has them, for arcade games.
//
// The pack, in /data/fbneo/borders:
//   default.png          optional: for a game with no border of its own
//   default.ini          optional: its settings
//   FBNeo/default.png    optional: the same (the folder of covers/ and of the downloads); FBNeo/default.ini its settings
//   FBNeo/<set>.png      a border for one game, named after its ROM set ("sf2ce.png"); The Bezel Project's arcade bezels
//                        (retroarch/overlay/ArcadeBezels/*.png in bezelproject-MAME) have these names and work as they are,
//                        and the ones the app downloads land here
//   FBNeo/<set>.ini      optional, same name; keys: window=x,y,w,h (at least 480x270; use this window instead of finding it,
//                        and clear the picture inside it), off=1 (this game has no border even in Auto)
// A PNG is 1920x1080, 8 bits per channel, RGBA or palette with tRNS (or RGB with a window=, as it has no clear area of its
// own), under 8 MiB; its window is the clear area around the centre (an upright game's bezel has an upright window).
//
// Setting Auto picks, first hit wins (a file that is there but unusable is logged and skipped):
//   1. FBNeo/<set>.ini says off=1                                -> no border
//   2. FBNeo/<set>.png                                          ("own file")
//   3. FBNeo/<parent set>.png, for a clone                       ("parent"; most clones have no bezel of their own)
//   4. FBNeo/default.png, then default.png
//   5. the frame built into the app
// Default frame uses 4 and 5 only; Off sets none. Auto with no border of the game's own also asks the helper to download
// The Bezel Project's (fe_borderfetch.h), and puts it up while the game runs once it has landed.
//
// The window follows the picture: the art is refitted so the window has the picture's shape (its aspect ratio; 16:9 for
// Stretch to 16:9) or, for Integer scale, the size of the whole-multiple picture, with the side art scaled evenly and
// cropped, not squeezed (FitToShape in fe_borderimg.h).
//
// SPDX-License-Identifier: MIT
#pragma once

#include "fe_borderimg.h"

#include "ProsperoVideo.h"

#include <cstdint>
#include <memory>
#include <string>

namespace fe
{
struct GameInfo;
}

namespace fe::border
{
// Picks and loads the border for the game that was just loaded (its set's name and its parent's in `game`), fitted to
// `shape`, or clears it when `setting` is 0. setting: 0 Off, 1 Auto, 2 Default frame (fe_emu passes 0 while TATE mode turns
// the picture: a border is drawn for a screen the right way up). Calls ps5video::SetBorder. Never throws, never fails the
// game: a problem is one OrbisLog line. Only the pack on /data is read, nothing on a share.
void Select(const GameInfo& game, const Shape& shape, int setting);
// The setting or the picture's shape changed while a game is loaded. A new setting picks again for the same game. A new
// shape only refits the picture already chosen (kept decoded): no file read. A no-op with no game, and while the setting and
// the shape are the ones already applied (fe_emu calls it every frame and at every settings change: it compares a few
// numbers). A shape within half a percent of the last is the same shape.
void Reselect(const Shape& shape, int setting);
// The game was closed.
void Release();

// The choice itself, without the renderer, for the tests.
struct Pick
{
	std::shared_ptr<const ps5video::Border> border; // null: none
	std::string source; // "own file", "parent", "system default.png", "default.png", "built-in", "off", ""
	std::string file; // the picture's file name inside the pack ("FBNeo/sf2.png")
	std::shared_ptr<const Image> art; // with a border: the picture as decoded, before fitting (a new shape refits it)
	ps5video::Rect art_window = {}; // and its window as found or given, before fitting
};
// pack: the borders folder; setting: 1 Auto or 2 Default frame (0 is the caller's: no border); game: its set and parent;
// shape: what the window is fitted to (the default, not valid, keeps the art as drawn).
Pick Choose(const std::string& pack, int setting, const GameInfo& game, const Shape& shape = Shape());
} // namespace fe::border
