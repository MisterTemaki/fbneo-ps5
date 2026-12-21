// FBNeo PS5 frontend (2.6, fbneo-ps5#8): the borders downloaded from The Bezel Project, as Snes9x PS5 2.7 and Genesis Plus
// GX PS5 2.1 do it (Snes9x PS5's pull request #3 by thatboialex).
//
// The app ships the names of the arcade borders The Bezel Project has (data/border-index.txt, tools/make_border_index.py: its
// bezelproject-MAME repository, retroarch/overlay/ArcadeBezels/), never the pictures. They are named after the MAME ROM sets,
// which are FBNeo's names too: a game's border is its own set's name when the index has it ("sf2ce"), else its parent's
// ("sf2"). The helper payload downloads the picture, as it does the covers (fe_coverworker.h; the sandboxed app cannot): the
// app writes borders/priority.txt (the game being played) or borders/wanted.txt (Settings, Download all borders), and the
// file lands in borders/FBNeo/ under The Bezel Project's own name, so the pack finds it like any hand-copied border
// (fe_border.h). A 404 leaves <name>.missing.
//
// SPDX-License-Identifier: MIT
#pragma once

#include "fe_coverfetch.h"
#include "fe_games.h"

#include <string>
#include <vector>

namespace fe::border
{
// The names (no extension) of the borders The Bezel Project has for system s, sorted.
const std::vector<std::string>& IndexNames(System s);
// The index has this name for system s.
bool IndexHas(System s, const std::string& name);

// The Bezel Project's name for this game's border: its set's name when the index has it, else its parent's; "" when it has
// neither.
std::string BezelNameFor(const GameInfo& game);

// The picture's download address, in the repository of system s; FBNEO_BORDER_URL (a folder address ending in "/")
// replaces the base for the host tests.
std::string BezelUrl(System s, const std::string& name);

// The download this game's border needs ("FBNeo/<name>.png" and its address): false when The Bezel Project has none for it,
// the picture is already in `pack` (the borders folder), or a 404 was seen in the last 30 days.
bool BorderWanted(const std::string& pack, const GameInfo& game, WantedCover* out);

// The downloads the library still needs, one per bezel (a set and its clones share their parent's); a game with its own
// FBNeo/<set>.png is left out.
std::vector<WantedCover> MissingBorders(const std::string& pack, const std::vector<GameInfo>& games);

// borders/wanted.txt (the library, the helper works through it last) and borders/priority.txt (the game being played, first).
void WriteWantedBorders(const std::string& pack, const std::vector<WantedCover>& wanted);
void WritePriorityBorders(const std::string& pack, const std::vector<WantedCover>& wanted);
// Both emptied, when they have anything in them (border_download=0: a list written before must not keep the helper going,
// which reads it again at every start). True when one was emptied.
bool ClearBorderLists(const std::string& pack);
} // namespace fe::border
