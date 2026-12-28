// FBNeo PS5 frontend: settings file.
// SPDX-License-Identifier: MIT

#include "fe_settings.h"

#include "OrbisPaths.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

namespace fe
{
namespace
{
std::string IniPath()
{
	return OrbisRoot() + "/fbneo-ps5.ini";
}

int Clamp(int v, int lo, int hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

const char* const kButtonKeys[Settings::kButtons] = {"btn_1", "btn_2", "btn_3", "btn_4", "btn_5", "btn_6", "btn_coin",
	"btn_start", "btn_7", "btn_8"};
constexpr int kPs5ButtonChoices = 11; // emu::kPs5ButtonCount
constexpr int kShaderCount = 13; // ps5crt::Shader::Count
constexpr int kLayoutCount = 6; // emu::kLayoutCount
} // namespace

constexpr int Settings::kDefaultButtons[Settings::kButtons];

void Settings::DefaultButtons()
{
	for (int i = 0; i < kButtons; i++)
		buttons[i] = kDefaultButtons[i];
}

void Settings::DefaultPadPlayers()
{
	for (int i = 0; i < kPads; i++)
		pad_player[i] = i;
}

void FixPadPlayers(int* players, unsigned named, const int* base, const char* file)
{
	bool taken[Settings::kPads] = {};
	// pass 0: the named controllers whose line differs from the base (edited); 1: the other named ones; 2: the rest
	auto pass_of = [&](int i) {
		if (!((named >> i) & 1))
			return 2;
		return players[i] != (base ? base[i] : i) ? 0 : 1;
	};
	int pass_at[Settings::kPads];
	bool later[Settings::kPads] = {};
	for (int i = 0; i < Settings::kPads; i++)
		pass_at[i] = pass_of(i);
	for (int pass = 0; pass < 3; pass++)
		for (int i = 0; i < Settings::kPads; i++)
		{
			if (pass_at[i] != pass)
				continue;
			int& p = players[i];
			if (p < -1 || p >= Settings::kPads)
				p = i;
			if (p >= 0 && taken[p])
				later[i] = true; // given a free player once everyone else has theirs
			else if (p >= 0)
				taken[p] = true;
		}
	for (int i = 0; i < Settings::kPads; i++)
		if (later[i])
		{
			const int was = players[i];
			int p = 0;
			while (p < Settings::kPads && taken[p]) // (one is free: four controllers, four players)
				p++;
			players[i] = p;
			taken[p] = true;
			if (file)
				OrbisLog("[settings] %s: player %d named twice: controller %d plays player %d instead", file, was + 1, i + 1,
					p + 1);
		}
}

Settings& Config()
{
	static Settings s;
	return s;
}

void Settings::Load()
{
	// off by default (1.9.1); the host tests turn the default on (orbis_paths.cpp reads the same variable)
	if (const char* d = getenv("FBNEO_LOGS_DEFAULT"))
		debug_logs = atoi(d) != 0;
	FILE* f = fopen(IniPath().c_str(), "r");
	if (!f)
		return;
	char line[1024];
	unsigned pads_named = 0; // the controllers the file gives a player
	while (fgets(line, sizeof(line), f))
	{
		line[strcspn(line, "\r\n")] = 0;
		char* eq = strchr(line, '=');
		if (!eq || line[0] == '#' || line[0] == ';')
			continue;
		*eq = 0;
		const std::string key = line;
		const char* val = eq + 1;
		const int n = atoi(val);
		if (key == "gpu")
			gpu = n != 0;
		else if (key == "scale")
			scale = Clamp(n, 0, 2);
		else if (key == "shader")
			shader = Clamp(n, 0, kShaderCount - 1);
		else if (key == "aspect")
			aspect = Clamp(n, 0, 2);
		else if (key == "tate")
			tate = Clamp(n, 0, 4);
		else if (key == "menu_tate")
			menu_tate = n != 0;
		else if (key == "border")
			border = Clamp(n, 0, 2);
		else if (key == "border_download")
			border_download = n != 0;
		else if (key == "smooth")
			smooth = n != 0;
		else if (key == "scanlines")
			scanlines = n != 0;
		else if (key == "show_fps")
			show_fps = n != 0;
		else if (key == "audio")
			audio = n != 0;
		else if (key == "volume")
			volume = Clamp(n, 0, 100);
		else if (key == "hiscores")
			hiscores = n != 0;
		else if (key == "layout")
			layout = Clamp(n, 0, kLayoutCount - 1);
		else if (key.compare(0, 4, "btn_") == 0)
		{
			for (int i = 0; i < kButtons; i++)
				if (key == kButtonKeys[i])
					buttons[i] = Clamp(n, 0, kPs5ButtonChoices - 1);
		}
		else if (key.compare(0, 11, "controller_") == 0 && key.size() == 12 && key[11] >= '1' && key[11] < '1' + kPads)
		{
			// the player's number, 0 for none; anything else (empty, damaged): controller N plays player N
			const bool number = *val && strspn(val, "0123456789") == strlen(val);
			pad_player[key[11] - '1'] = number ? Clamp(n, 0, kPads) - 1 : key[11] - '1';
			if (number)
				pads_named |= 1u << (key[11] - '1');
		}
		else if (key == "state_slot")
			state_slot = Clamp(n, 1, 10);
		else if (key == "covers_download")
			covers_download = n != 0;
		else if (key == "show_clones")
			show_clones = n != 0;
		else if (key == "show_incomplete")
			show_incomplete = n != 0;
		else if (key == "language")
			language = Clamp(n, 0, 4);
		else if (key == "netplay_address")
			netplay_address = std::string(val).substr(0, 15);
		else if (key == "netplay_port")
			netplay_port = Clamp(n, 1, 65535);
		else if (key == "debug_logs")
			debug_logs = n != 0;
		else if (key == "shelf_family")
			shelf_family = Clamp(n, 0, 64);
		else if (key == "shelf_letter")
			shelf_letter = std::string(val).substr(0, 1);
		else if (key == "shelf_view")
			shelf_view = Clamp(n, 0, 1);
		else if (key == "last_tab")
			last_tab = Clamp(n, 0, 2);
		else if (key == "last_rom")
			last_rom = val;
	}
	fclose(f);
	FixPadPlayers(pad_player, pads_named, nullptr, "fbneo-ps5.ini");
	OrbisLog("[settings] loaded %s", IniPath().c_str());
}

void Settings::Save() const
{
	const std::string tmp = IniPath() + ".tmp";
	FILE* f = fopen(tmp.c_str(), "w");
	if (!f)
	{
		OrbisLog("[settings] can't write %s", tmp.c_str());
		return;
	}
	fprintf(f, "# FBNeo PS5\n");
	fprintf(f, "gpu=%d\n", gpu ? 1 : 0);
	fprintf(f, "scale=%d\n", scale);
	fprintf(f, "shader=%d\n", shader);
	fprintf(f, "aspect=%d\n", aspect);
	fprintf(f, "tate=%d\n", tate);
	fprintf(f, "menu_tate=%d\n", menu_tate ? 1 : 0);
	fprintf(f, "border=%d\n", border);
	fprintf(f, "border_download=%d\n", border_download ? 1 : 0);
	fprintf(f, "smooth=%d\n", smooth ? 1 : 0);
	fprintf(f, "scanlines=%d\n", scanlines ? 1 : 0);
	fprintf(f, "show_fps=%d\n", show_fps ? 1 : 0);
	fprintf(f, "audio=%d\n", audio ? 1 : 0);
	fprintf(f, "volume=%d\n", volume);
	fprintf(f, "hiscores=%d\n", hiscores ? 1 : 0);
	fprintf(f, "layout=%d\n", layout);
	for (int i = 0; i < kButtons; i++)
		fprintf(f, "%s=%d\n", kButtonKeys[i], buttons[i]);
	for (int i = 0; i < kPads; i++)
		fprintf(f, "controller_%d=%d\n", i + 1, pad_player[i] + 1);
	fprintf(f, "state_slot=%d\n", state_slot);
	fprintf(f, "covers_download=%d\n", covers_download ? 1 : 0);
	fprintf(f, "show_clones=%d\n", show_clones ? 1 : 0);
	fprintf(f, "show_incomplete=%d\n", show_incomplete ? 1 : 0);
	fprintf(f, "language=%d\n", language);
	fprintf(f, "netplay_address=%s\n", netplay_address.c_str());
	fprintf(f, "netplay_port=%d\n", netplay_port);
	fprintf(f, "debug_logs=%d\n", debug_logs ? 1 : 0);
	fprintf(f, "shelf_family=%d\n", shelf_family);
	fprintf(f, "shelf_letter=%s\n", shelf_letter.c_str());
	fprintf(f, "shelf_view=%d\n", shelf_view);
	fprintf(f, "last_tab=%d\n", last_tab);
	fprintf(f, "last_rom=%s\n", last_rom.c_str());
	bool ok = ferror(f) == 0;
	ok = fflush(f) == 0 && ok;
	ok = fsync(fileno(f)) == 0 && ok;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp.c_str(), IniPath().c_str()) != 0)
	{
		remove(tmp.c_str());
		OrbisLog("[settings] can't save %s (disk full?)", IniPath().c_str());
	}
}
} // namespace fe
