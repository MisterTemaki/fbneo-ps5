// FBNeo PS5 frontend: settings kept in /data/fbneo/fbneo-ps5.ini (key=value lines).
// SPDX-License-Identifier: MIT
#pragma once

#include <string>

namespace fe
{
struct Settings
{
	// video
	bool gpu = true; // GPU presentation/shaders when built and available; changing this requires a restart
	int scale = 0; // ps5video::Scale: fit, integer, stretch
	int shader = 1; // ps5crt::Shader: 0 off, 1 "CRT Easymode style" (the default for every game), ...
	int aspect = 0; // emu::kAspects: the game's monitor, square pixels, 16:9
	// 2.5 (fbneo-ps5#7): TATE mode, for a screen turned on its side (emu::kTate: off; the vertical games or every game,
	// the screen turned right or left; burn::SetTate)
	int tate = 0;
	// 2.7 (fbneo-ps5#10): the menus over a game TATE mode turns are turned with its picture (Triangle in the pause menu
	// switches; false: upright, as before 2.7)
	bool menu_tate = true;
	// 2.6 (fbneo-ps5#8): art around the picture (fe_border.h): 0 Off, 1 Auto (the game's own, else a default), 2 Default
	// frame; and whether Auto downloads the game's border from The Bezel Project (border_download=0 turns it off)
	int border = 0;
	bool border_download = true;
	bool smooth = false; // bilinear when the scale isn't whole
	bool scanlines = false;
	bool show_fps = false;
	// audio
	bool audio = true;
	int volume = 100; // 0..100
	// emulation
	bool hiscores = true; // FBNeo's high score saving (needs hiscore.dat in /data/fbneo/hiscore)
	std::string netplay_address;
	int netplay_port = 55435;
	int state_slot = 1; // 1..10
	// controls: the button layout (emu::kLayouts: auto, classic, fighting, custom, fighting R1 R2, driving) and the
	// custom one: the PS5 button (index in emu::kPs5Buttons) of each arcade button, in emu::kArcadeButtons' order
	// (Button 1..6, Coin, Start, and since 2.3 Button 7, Button 8: none until set)
	int layout = 0;
	static constexpr int kButtons = 10;
	// Cross Circle Square Triangle L1 R1, touchpad, OPTIONS, none, none
	static constexpr int kDefaultButtons[kButtons] = {0, 1, 2, 3, 4, 5, 7, 6, 8, 8};
	int buttons[kButtons] = {0, 1, 2, 3, 4, 5, 7, 6, 8, 8};
	void DefaultButtons();
	// which arcade player each controller plays (2.1, fbneo-ps5#3): controller slot (ps5input: the foreground user's
	// pad first, then the other signed-in users') -> player 0..3, or -1 for none. Each player has at most one
	// controller (FixPadPlayers). Kept as controller_1..controller_4 = the player's number (0: none).
	static constexpr int kPads = 4;
	int pad_player[kPads] = {0, 1, 2, 3};
	void DefaultPadPlayers();
	// library
	bool covers_download = true; // fetch flyers from libretro-thumbnails
	bool show_clones = true; // the clones (other versions) of a game
	bool show_incomplete = false; // the sets with ROMs missing
	int language = 0;            // fe::Language: 0 English (the default), 1 Spanish, 2 Portuguese (Brazil), 3 French, 4 German
	bool debug_logs = false;     // boot.log and the others in /data/fbneo/logs (OrbisLogSetEnabled)
	int shelf_family = 0; // fe::Family the shelf shows
	std::string shelf_letter; // and its letter tab: "#", "A".."Z"
	int shelf_view = 0; // 2.6 (fbneo-ps5#9): how the library is shown: 0 the 3D shelf, 1 a list (the touch pad switches)
	int last_tab = 0; // the shelf's storage tab (fe_tabs.h): 0 Internal, 1 USB, 2 Network
	std::string last_rom; // the shelf puts the selection on this game

	void Load();
	void Save() const;
};

Settings& Config();

// Makes `players` (Settings::pad_player's form, kPads of them) valid: each one -1..3, and each player at most once (a
// controller whose player another one already has gets the lowest free one). For a file (`file`: its name, for the log;
// `named`: bit per controller it gives a player): the players a file names twice go first to the controller whose line
// differs from `base` (the arrangement the file is read over: controller N = player N, or the general setting's), so a
// line edited by hand wins over the line it conflicts with, which gets the free player (a swap); then the other named
// controllers, then the rest, each in order. Every controller moved is logged.
void FixPadPlayers(int* players, unsigned named = 0, const int* base = nullptr, const char* file = nullptr);
} // namespace fe
