// FBNeo PS5 frontend: the menus.
//
// Everything is drawn on the CPU into the 1920x1080 surface (fe_text: Roboto + PromptFont) and shown with
// ps5video::Present, which waits for vsync, so the menus run at 60 Hz.
//
// SPDX-License-Identifier: MIT

#include "fe_menu.h"
#include "fe_osk.h"

#include "fe_coverworker.h"
#include "fe_emu.h"
#include "fe_games.h"
#include "fe_i18n.h"
#include "fe_settings.h"
#include "fe_shelf.h"
#include "fe_text.h"

#include "OrbisPaths.h"
#include "ProsperoJailbreak.h"
#include "ProsperoPlaceText.h"
#include "ProsperoUpdate.h"
#include "ProsperoCrt.h"
#include "ProsperoInput.h"
#include "ProsperoSce.h"
#include "ProsperoVideo.h"

#include "netfs.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <unistd.h>
#include <vector>

namespace fe
{
namespace
{
using ps5video::Rgb;
// The size the menus are laid out in: the screen's, or (2.7, fbneo-ps5#10) the portrait canvas's while the menus over a
// game turn with its TATE picture (ps5video::BeginTurned)
int W()
{
	return ps5video::DrawWidth();
}
int H()
{
	return ps5video::DrawHeight();
}
// the option boxes' width: 1180, or what a portrait canvas leaves
int BoxWidth()
{
	return std::min(1180, W() - 40);
}

const uint32_t kBg = Rgb(14, 14, 28);
const uint32_t kPanel = Rgb(26, 24, 48);
const uint32_t kAccent = Rgb(150, 125, 255);
const uint32_t kSel = Rgb(78, 62, 170);
const uint32_t kText = Rgb(235, 235, 245);
const uint32_t kDim = Rgb(150, 150, 175);

// printf into a std::string (the translated formats)
std::string Fmt(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
std::string Fmt(const char* fmt, ...)
{
	char buf[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	return buf;
}

double Now()
{
	timespec ts = {};
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

// ---- input with key repeat ---------------------------------------------------------------------------
struct Nav
{
	bool up = false, down = false, left = false, right = false;
	bool ok = false, back = false, options = false, menu = false;
	bool triangle = false; // 2.7 (fbneo-ps5#10): the pause menu's menus turned / upright
};

class NavReader
{
public:
	NavReader()
	{
		ps5input::Poll();
		m_prev = ps5input::Pad(0).buttons; // buttons still held from before don't count
	}
	Nav Read()
	{
		ps5input::Poll();
		const uint32_t cur = ps5input::Pad(0).buttons;
		const uint32_t down = cur & ~m_prev;
		m_prev = cur;
		const double now = Now();
		Nav n;
		n.up = Repeat(cur, down, SCE_PAD_BUTTON_UP, now, 0);
		n.down = Repeat(cur, down, SCE_PAD_BUTTON_DOWN, now, 1);
		n.left = Repeat(cur, down, SCE_PAD_BUTTON_LEFT, now, 2);
		n.right = Repeat(cur, down, SCE_PAD_BUTTON_RIGHT, now, 3);
		n.ok = down & SCE_PAD_BUTTON_CROSS;
		n.back = down & SCE_PAD_BUTTON_CIRCLE;
		n.options = down & SCE_PAD_BUTTON_OPTIONS;
		n.triangle = down & SCE_PAD_BUTTON_TRIANGLE;
		const uint32_t combo = SCE_PAD_BUTTON_L3 | SCE_PAD_BUTTON_R3;
		n.menu = (cur & combo) == combo && (down & combo);
		return n;
	}

private:
	bool Repeat(uint32_t cur, uint32_t down, uint32_t bit, double now, int i)
	{
		if (down & bit)
		{
			m_next[i] = now + 0.40;
			return true;
		}
		if ((cur & bit) && now >= m_next[i])
		{
			m_next[i] = now + 0.07;
			return true;
		}
		return false;
	}
	uint32_t m_prev = 0;
	double m_next[4] = {};
};

void Present()
{
	// 2.7 (fbneo-ps5#10): the menu drawn on the portrait canvas (Background) is turned onto the screen first
	if (ps5video::Turned())
		ps5video::EndTurned();
	emu::NetplayPoll();
	ps5video::Present(0, 0, 0, 0, true);
}

void Header(const char* subtitle)
{
	ps5video::FillRect(0, 0, W(), H(), kBg);
	ps5video::FillRect(0, 0, W(), 150, kPanel);
	ps5video::FillRect(0, 150, W(), 4, kAccent);
	DrawText(80, 34, "FBNeo PS5", 6, kAccent);
	const char* ver = "FBNeo " FBNEO_CORE_VERSION " - PS5 " FBNEO_PS5_VERSION;
	DrawText(W() - 80 - TextWidth(ver, 2), 40, ver, 2, kDim);
	if (subtitle && *subtitle)
		DrawText(84, 104, FitText(T(subtitle), 3, W() - 168).c_str(), 3, kDim);
}

void Footer(const std::string& help)
{
	ps5video::FillRect(0, H() - 80, W(), 80, kPanel);
	DrawText(80, H() - 60, help.c_str(), 3, kDim);
}

// A box of label/value rows (pause menu, settings); a row with header=true is a section title.
struct Row
{
	std::string label;
	std::string value; // "" = an action
	bool enabled = true;
	bool header = false;
	bool action = false; // a value shown without "< >": Cross opens something, Left / Right change nothing
	uint32_t value_color = 0; // the value's colour (0: the usual)
	bool note = false; // with header: a line of text under a section's title (already translated), not a title
	bool raw = false; // 2.7: the label and the value shown as they are, not translated (a cheat file's texts)
};

// Returns the box's bottom edge.
int DrawOptionBox(const std::string& title, const std::vector<Row>& rows, int sel, bool over_game, int max_rows = 16)
{
	const int scale = 3;
	const int row_h = 46;
	// (2.7: a portrait canvas, fbneo-ps5#10, has room for more rows: as many more as it is taller)
	const int visible = std::min(int(rows.size()), max_rows * H() / ps5video::kHeight);
	const int bw = BoxWidth();
	const int bh = 120 + visible * row_h + 30;
	const int bx = (W() - bw) / 2;
	const int by = std::max(20, (H() - bh) / 2);
	int top = 0;
	if (int(rows.size()) > visible)
		top = std::max(0, std::min(int(rows.size()) - visible, sel - visible / 2));
	if (!over_game)
		ps5video::FillRect(bx - 4, by - 4, bw + 8, bh + 8, kAccent);
	ps5video::FillRect(bx, by, bw, bh, kPanel);
	ps5video::FillRect(bx, by + 86, bw, 3, kAccent);
	DrawText(bx + 40, by + 24, FitText(T(title.c_str()), 5, bw - 80).c_str(), 5, kAccent);
	for (int i = 0; i < visible; i++)
	{
		const Row& row = rows[size_t(top + i)];
		const int y = by + 110 + i * row_h;
		if (row.header && row.note)
		{
			DrawText(bx + 40, y + 6, FitText(row.label, 2, bw - 80).c_str(), 2, kText);
			continue;
		}
		if (row.header)
		{
			DrawText(bx + 40, y + 6, T(row.label.c_str()), 2, kAccent);
			ps5video::FillRect(bx + 40, y + 34, bw - 80, 1, kSel);
			continue;
		}
		if (top + i == sel)
			ps5video::FillRect(bx + 16, y - 6, bw - 32, row_h, kSel);
		const uint32_t col = row.enabled ? kText : kDim;
		// (2.7: a cheat file's option, as long as the file has it, gets half the row at most)
		const std::string tv = row.raw ? FitText(row.value, scale, (bw - 80) / 2) : std::string(T(row.value.c_str()));
		const std::string v = row.value.empty() ? "" : (top + i == sel && !row.action ? "< " + tv + " >" : tv);
		// a translated label is fitted to the room the value leaves (an English one is drawn as it is, but on the narrower
		// portrait canvas of 2.7's turned menus, and a cheat file's)
		const char* tl = row.raw ? row.label.c_str() : T(row.label.c_str());
		const int room = bw - 80 - (v.empty() ? 0 : TextWidth(v.c_str(), scale) + 30);
		DrawText(bx + 40, y, tl == row.label.c_str() && bw >= 1180 && !row.raw ? tl : FitText(tl, scale, room).c_str(), scale,
			col);
		if (!v.empty())
		{
			const uint32_t vcol = top + i == sel ? kText : row.value_color ? row.value_color : kAccent;
			DrawText(bx + bw - 40 - TextWidth(v.c_str(), scale), y, v.c_str(), scale, vcol);
		}
	}
	if (int(rows.size()) > visible)
	{
		const int track = visible * row_h;
		const int thumb = std::max(30, track * visible / int(rows.size()));
		const int ty = by + 104 + (track - thumb) * top / std::max(1, int(rows.size()) - visible);
		ps5video::FillRect(bx + bw - 12, ty, 6, thumb, kAccent);
	}
	return by + bh;
}

int Step(int sel, int dir, const std::vector<Row>& rows)
{
	const int n = int(rows.size());
	for (int i = 0; i < n; i++)
	{
		sel = (sel + dir + n) % n;
		if (!rows[size_t(sel)].header)
			return sel;
	}
	return sel;
}

const char* OnOff(bool b)
{
	return b ? "On" : "Off";
}

// ---- settings ----------------------------------------------------------------------------------------
enum SettingRow
{
	H_VIDEO,
	S_SHADER,
	S_SCALE,
	S_ASPECT,
	S_TATE, // 2.5 (fbneo-ps5#7)
	S_BORDER, // 2.6 (fbneo-ps5#8): the art around the picture (fe_border.h)
	S_SMOOTH,
	S_SCANLINES,
	S_FPS,
	H_AUDIO,
	S_AUDIO,
	S_VOLUME,
	H_EMU,
	S_HISCORES,
	H_CONTROLS,
	N_CONTROLS_FOR, // whose layout the rows are: the general one, or (in a game) the game's
	S_LAYOUT,
	S_BTN_FIRST,
	S_BTN_LAST = S_BTN_FIRST + emu::kArcadeButtonCount - 1,
	H_PADS, // 2.1 (fbneo-ps5#3): the arcade player each controller plays
	S_PAD_CHOOSE, // Choose players: each controller presses Cross in turn (the simple way)
	S_PAD_FIRST, // each controller's player (the advanced way)
	S_PAD_LAST = S_PAD_FIRST + emu::kPads - 1,
	S_BTN_DEFAULT, // "Default controls": the buttons and the players
	H_LIBRARY,
	S_VIEW, // 2.6 (fbneo-ps5#9): the shelf or the list
	S_COVERS,
	S_BORDERS_ALL, // 2.6 (fbneo-ps5#8): Download all borders (an action)
	S_CLONES,
	S_INCOMPLETE,
	S_BIOS,
	S_NETWORK, // Network shares: a screen of its own (fe_netscreen.cpp); not over a game (its sets may be on a share)
	H_SYSTEM,
	S_LANGUAGE,
	S_DEBUGLOGS,
	S_UPDATES,
	S_COUNT
};


// The Network shares row: how many shares are set up, and how many of them are connected.
std::string NetworkSummary()
{
	const std::vector<NetfsShareInfo> shares = netfs_shares();
	if (shares.empty())
		return "None";
	int ready = 0;
	for (const NetfsShareInfo& i : shares)
		ready += i.state == NetfsState::Ready;
	return Fmt(T("%d of %d connected"), ready, int(shares.size()));
}

// 2.6 (fbneo-ps5#8): Settings::border: nothing, the game's own art from /data/fbneo/borders (else a default, else the
// built-in frame), or the default frame only.
const char* BorderName(int b)
{
	switch (b)
	{
		case 1: return "Auto";
		case 2: return "Default frame";
		default: return "Off";
	}
}

// The Download all borders row: what the helper is doing (borders/progress.txt), or what the last press asked for.
struct BorderAsk
{
	double at = -1000;
	int queued = 0;
} g_border_ask;

std::string BorderDownloadValue()
{
	if (!Config().border_download)
		return "Downloads off"; // border_download=0 in fbneo-ps5.ini: the press does nothing
	const CoverProgress p = ReadBorderProgress();
	const double age = Now() - g_border_ask.at;
	if (p.valid && p.left > 0)
		return Fmt(T("%d left"), int(p.left));
	if (age < 6.0)
		return g_border_ask.queued > 0 ? Fmt(T("%d queued"), g_border_ask.queued) : std::string("Nothing to fetch");
	if (g_border_ask.queued > 0 && !p.valid && age < 120.0)
		return "Waiting for the helper";
	if (p.valid && p.fetched > 0)
		return Fmt(T("%d fetched"), int(p.fetched));
	return "";
}

// The game's buttons, when one is running (the layouts depend on how many it has: auto)
int GameButtons()
{
	return emu::GameLoaded() ? emu::GameButtonCount() : 0;
}

// ---- updates (ProsperoUpdate.h): the helper checks, downloads and installs; this screen shows it ----------------
struct UpdateView
{
	update::Status st;
	bool helper = false;
	double polled = -1;
};
UpdateView g_upd;

void PollUpdate(bool force)
{
	if (!force && Now() - g_upd.polled < 0.5)
		return;
	g_upd.polled = Now();
	std::string reply;
	g_upd.helper = jailbreak::UpdateRequest("status", reply) && update::Decode(reply, g_upd.st);
}

std::string UpdateValue()
{
	char buf[96];
	if (!g_upd.helper)
		return "Needs the helper";
	const update::Status& st = g_upd.st;
	switch (st.phase)
	{
		case update::Phase::Checking: return "Checking...";
		case update::Phase::UpToDate: return "Up to date";
		case update::Phase::Available:
			snprintf(buf, sizeof(buf), T("Install %s (%.1f MB)"), st.latest.c_str(), st.size / 1048576.0);
			return buf;
		case update::Phase::Downloading:
			snprintf(buf, sizeof(buf), T("Downloading %d%%"), st.total ? int(st.done * 100 / st.total) : 0);
			return buf;
		case update::Phase::Installing:
			snprintf(buf, sizeof(buf), T("Installing %d/%d"), int(st.done), int(st.total));
			return buf;
		case update::Phase::Done: return "Installed: restart";
		case update::Phase::Failed: return "Failed: try again";
		default: return "Check now";
	}
}

void UpdateAction()
{
	std::string reply;
	switch (g_upd.st.phase)
	{
		case update::Phase::Available: jailbreak::UpdateRequest("install", reply); break;
		case update::Phase::Checking:
		case update::Phase::Downloading:
		case update::Phase::Installing: break;
		case update::Phase::Done:
		{
			// the new build, opened in this one's place
			const char* path = "/data/homebrew/" FBNEO_TITLE_ID "/eboot.bin";
			OrbisLog("[update] restarting %s", path);
			Config().Save();
			OrbisLogClose();
			const int rc = sceSystemServiceLoadExec(path, nullptr);
			if (rc == 0)
				for (int i = 0; i < 100; i++)
					usleep(100 * 1000);
			OrbisLogOpen("boot-after-update");
			OrbisLog("[update] sceSystemServiceLoadExec(%s) -> %x: close the app and open it again", path, unsigned(rc));
			break;
		}
		default: jailbreak::UpdateRequest("check", reply); break;
	}
	PollUpdate(true);
}

Row SettingRowFor(int s)
{
	const Settings& c = Config();
	char buf[48];
	switch (s)
	{
		case H_VIDEO: return {"VIDEO", "", true, true};
		case S_SHADER: return {"Shader", ps5crt::Name(ps5crt::Shader(c.shader))};
		case S_SCALE: return {"Screen size", ps5video::ScaleName(ps5video::Scale(c.scale))};
		case S_ASPECT: return {"Aspect ratio", emu::kAspects[c.aspect % emu::kAspectCount].name};
		case S_TATE: return {"TATE mode (screen on its side)", emu::kTate[c.tate % emu::kTateCount].name};
		case S_BORDER: return {"Border", BorderName(c.border)};
		case S_SMOOTH: return {"Smooth picture", c.shader ? "(shader)" : OnOff(c.smooth), c.shader == 0};
		case S_SCANLINES: return {"Scanlines (CRT effect)", c.shader ? "(shader)" : OnOff(c.scanlines), c.shader == 0};
		case S_FPS: return {"Show FPS", OnOff(c.show_fps)};
		case H_AUDIO: return {"AUDIO", "", true, true};
		case S_AUDIO: return {"Sound", OnOff(c.audio)};
		case S_VOLUME: snprintf(buf, sizeof(buf), "%d%%", c.volume); return {"Volume", buf};
		case H_EMU: return {"EMULATION", "", true, true};
		case S_HISCORES: return {"Save high scores (hiscore.dat)", OnOff(c.hiscores)};
		case H_CONTROLS: return {"CONTROLS (arcade button  ->  PS5 button)", "", true, true};
		case N_CONTROLS_FOR:
		{
			Row r;
			if (!emu::GameLoaded())
				r.label = T("The general layout: for every game without a layout of its own");
			else if (emu::ControlsOwner() == emu::LayoutOwner::Game)
				r.label = Fmt(T("For this game: %s"), emu::GameTitle().c_str());
			else if (emu::ControlsOwner() == emu::LayoutOwner::Parent)
				r.label = Fmt(T("This game uses the layout of %s (a change is kept for this game)"), emu::ParentTitle().c_str());
			else
				r.label = T("This game uses the general layout (a change is kept for this game)");
			r.header = r.note = true;
			return r;
		}
		case S_LAYOUT: return {"Button layout", emu::kLayouts[emu::Controls().layout].name};
		case H_PADS: return {"CONTROLLERS (controller  ->  arcade player)", "", true, true};
		case S_PAD_CHOOSE:
		{
			Row r{Fmt(T("Choose players (press %s on each controller)..."), icon::Cross), ""};
			r.action = true;
			return r;
		}
		case S_BTN_DEFAULT: return {"Default controls (buttons and players)", ""};
		case H_LIBRARY: return {"LIBRARY", "", true, true};
		case S_VIEW: return {"Library view", c.shelf_view == 1 ? "List" : "Shelf"};
		case S_COVERS: return {"Download covers", OnOff(c.covers_download)};
		case S_BORDERS_ALL:
		{
			Row r{"Download all borders", BorderDownloadValue()};
			r.action = true;
			return r;
		}
		case S_CLONES: return {"Show clones (other versions)", OnOff(c.show_clones)};
		case S_INCOMPLETE: return {"Show incomplete sets", OnOff(c.show_incomplete)};
		case S_BIOS:
		{
			// the BIOS sets your games need: all there, or how many are missing / incomplete
			int needed = 0, bad = 0, pending = 0;
			for (const BiosStatus& b : BiosReport())
				if (b.games > 0)
				{
					needed++;
					pending += b.pending ? 1 : 0;
					bad += b.ok() || b.pending ? 0 : 1;
				}
			std::string v = needed == 0 ? "None needed" : bad > 0 ? Fmt(T("%d missing"), bad) : pending > 0 ? "Not checked yet" : "All OK";
			Row r{"BIOS sets (Cross: details)", v};
			r.action = true;
			return r;
		}
		case S_NETWORK:
		{
			Row r{"Network shares", NetworkSummary()};
			r.action = true;
			return r;
		}
		case H_SYSTEM: return {"SYSTEM", "", true, true};
		case S_LANGUAGE: return {"Language", LanguageName(c.language)};
		case S_DEBUGLOGS: return {"Debug logs", OnOff(c.debug_logs)};
		case S_UPDATES: return {Fmt(T("Updates (this is %s)"), FBNEO_PS5_VERSION), UpdateValue()};
		default:
			if (s >= S_BTN_FIRST && s <= S_BTN_LAST)
			{
				// (2.3: Button 1..8, Coin, Start)
				const int i = emu::kArcadeButtonRows[s - S_BTN_FIRST];
				const int b = emu::Controls().Button(i, GameButtons());
				std::string label = T(emu::kArcadeButtons[i].name);
				const int gb = emu::GameButtonOf(i);
				const std::string game = gb >= 0 ? emu::GameButtonName(gb) : "";
				if (!game.empty())
					label += "  (" + game + ")";
				return {label, emu::kPs5Buttons[b].name};
			}
			if (s >= S_PAD_FIRST && s <= S_PAD_LAST)
			{
				// the controller (its light bar's colour: ProsperoInput.cpp's), whether it is connected, its player
				const int pad = s - S_PAD_FIRST;
				static const char* const kLight[emu::kPads] = {"blue", "red", "green", "pink"};
				const bool connected = ps5input::Snapshot(pad).connected;
				Row r;
				r.label = Fmt(T(connected ? "Controller %d (%s light), connected" : "Controller %d (%s light)"), pad + 1,
					T(kLight[pad]));
				const int p = emu::Controls().players[pad];
				r.value = p == emu::kNoPlayer ? "No player" : Fmt(T("Player %d"), p + 1);
				// in a game with fewer players: shown dimmed (that controller plays nobody in this game)
				if (p == emu::kNoPlayer || (emu::GamePlayers() > 0 && p >= emu::GamePlayers()))
					r.value_color = kDim;
				return r;
			}
			return {"", ""};
	}
}

// The players of the four controllers as they were when the cursor came onto a controller's row: each Left / Right on
// that row is one swap from them, so stepping through the players moves one other controller at most, and stepping
// back to where it started puts every controller back.
struct PadSnapshot
{
	int pad = -1; // the row's controller; -1: none taken yet
	int players[emu::kPads] = {};
};
PadSnapshot g_pad_snap;

int Cycle(int v, int dir, int n)
{
	return ((v + dir) % n + n) % n;
}

void ChangeSetting(int s, int dir)
{
	Settings& c = Config();
	switch (s)
	{
		case S_SHADER: c.shader = Cycle(c.shader, dir, int(ps5crt::Shader::Count)); break;
		case S_SCALE: c.scale = Cycle(c.scale, dir, int(ps5video::Scale::Count)); break;
		case S_ASPECT: c.aspect = Cycle(c.aspect, dir, emu::kAspectCount); break;
		case S_TATE: c.tate = Cycle(c.tate, dir, emu::kTateCount); break;
		case S_BORDER: c.border = Cycle(c.border, dir, 3); break;
		case S_SMOOTH: c.smooth = !c.smooth; break;
		case S_SCANLINES: c.scanlines = !c.scanlines; break;
		case S_FPS: c.show_fps = !c.show_fps; break;
		case S_AUDIO: c.audio = !c.audio; break;
		case S_VOLUME: c.volume = std::max(0, std::min(100, c.volume + dir * 10)); break;
		case S_HISCORES: c.hiscores = !c.hiscores; break;
		case S_LAYOUT:
		{
			emu::ButtonLayout l = emu::Controls();
			l.layout = emu::NextLayout(l.layout, dir);
			emu::SetControls(l); // in a game, for that game only
			break;
		}
		case S_VIEW: c.shelf_view = c.shelf_view == 1 ? 0 : 1; break;
		case S_COVERS: c.covers_download = !c.covers_download; break;
		case S_CLONES: c.show_clones = !c.show_clones; break;
		case S_INCOMPLETE: c.show_incomplete = !c.show_incomplete; break;
		case S_LANGUAGE: c.language = Cycle(c.language, dir, int(Language::Count)); break;
		case S_DEBUGLOGS:
			c.debug_logs = !c.debug_logs;
			OrbisLogSetEnabled(c.debug_logs); // at once: the line saying so is the last (or first) one written
			break;
		case S_BTN_DEFAULT:
			// in a game: back to the general layout and players; else the general ones back to Auto and Player N
			emu::DefaultControls();
			break;
		default:
			if (s >= S_BTN_FIRST && s <= S_BTN_LAST)
			{
				// changing one button makes the layout a custom one, starting from the layout shown
				emu::ButtonLayout l = emu::Controls();
				if (l.layout != emu::kCustomLayout)
				{
					for (int i = 0; i < emu::kArcadeButtonCount; i++)
						l.buttons[i] = l.Button(i, GameButtons());
					l.layout = emu::kCustomLayout;
				}
				int& b = l.buttons[emu::kArcadeButtonRows[s - S_BTN_FIRST]];
				b = emu::NextPs5Button(b, dir);
				emu::SetControls(l);
			}
			else if (s >= S_PAD_FIRST && s <= S_PAD_LAST)
			{
				// another player for this controller: the controller that had it (when the cursor came here) gets this
				// one's player from then (a swap)
				emu::ButtonLayout l = emu::Controls();
				const int pad = s - S_PAD_FIRST;
				if (g_pad_snap.pad != pad)
				{
					g_pad_snap.pad = pad;
					std::copy(l.players, l.players + emu::kPads, g_pad_snap.players);
				}
				const int next = emu::NextPlayer(l.players[pad], dir);
				std::copy(g_pad_snap.players, g_pad_snap.players + emu::kPads, l.players);
				emu::ChoosePlayer(l.players, pad, next);
				emu::SetPlayers(l.players); // in a game, for that game only (its buttons stay as they are)
			}
			break;
	}
	emu::ApplySettings();
}

std::vector<Row> SettingRows()
{
	std::vector<Row> rows;
	for (int s = 0; s < S_COUNT; s++)
	{
		rows.push_back(SettingRowFor(s));
		if (s == S_NETWORK && emu::GameLoaded())
			rows.back().enabled = false; // changing the shares reconnects them: not while a game may be reading from one
	}
	rows.push_back({"Back", ""});
	return rows;
}

// 2.7 (fbneo-ps5#10): the menus over a game turn with its picture when TATE mode turns it (unless Triangle in the
// pause menu made them upright: menu_tate)
int MenuTurns()
{
	return Config().menu_tate ? emu::TateTurns() : 0;
}

void Background(bool over_game)
{
	ps5video::BeginTurned(0); // (a canvas a screen left without Present is dropped: the background goes on the screen)
	if (over_game)
	{
		// the paused game, darkened, under the box
		ps5video::FillRect(0, 0, W(), H(), Rgb(0, 0, 0));
		emu::RedrawLastFrame();
		ps5video::DarkenRect(0, 0, W(), H());
		ps5video::DarkenRect(0, 0, W(), H());
		// the box and its texts upright on the portrait canvas, turned onto the screen by Present
		ps5video::BeginTurned(MenuTurns());
	}
	else
		Header("Settings");
}

void BiosScreen(bool over_game);
bool ChoosePlayersScreen(bool over_game);

namespace
{
// 2.2 (Snes9x PS5 2.10): the helper's reason for an update that can't be installed, in the interface's language when it
// is one of ProsperoPlaceText.h's (the folder taken out of the English text and put into the translation); any other as
// it came.
std::string UpdateErrorText(const std::string& e)
{
	for (const char* t : placetext::kAll)
	{
		const std::string tmpl = t;
		const size_t at = tmpl.find("%s");
		const std::string head = tmpl.substr(0, at), tail = tmpl.substr(at + 2);
		if (e.size() > head.size() + tail.size() && e.compare(0, head.size(), head) == 0 &&
			e.compare(e.size() - tail.size(), tail.size(), tail) == 0)
		{
			char buf[1024];
			snprintf(buf, sizeof(buf), T(t), e.substr(head.size(), e.size() - head.size() - tail.size()).c_str());
			return buf;
		}
	}
	return e;
}

// The text in at most `lines` lines of max_px, cut between words; what doesn't fit ends the last line with "...".
std::vector<std::string> WrapText(const std::string& text, int scale, int max_px, int lines)
{
	std::vector<std::string> out;
	size_t at = 0;
	while (at < text.size() && int(out.size()) < lines)
	{
		while (at < text.size() && text[at] == ' ')
			at++;
		if (int(out.size()) == lines - 1)
		{
			out.push_back(FitText(text.substr(at), scale, max_px));
			break;
		}
		size_t end = at, best = std::string::npos;
		while (end <= text.size())
		{
			const size_t sp = text.find(' ', end);
			const size_t stop = sp == std::string::npos ? text.size() : sp;
			if (TextWidth(text.substr(at, stop - at).c_str(), scale) > max_px)
				break;
			best = stop;
			if (sp == std::string::npos)
				break;
			end = sp + 1;
		}
		if (best == std::string::npos) // one word longer than the line
		{
			out.push_back(FitText(text.substr(at), scale, max_px));
			break;
		}
		out.push_back(text.substr(at, best - at));
		at = best;
	}
	return out;
}

// A note under the settings box: two lines at the bottom of the screen (2.7, fbneo-ps5#10: four on the narrower portrait
// canvas of the turned menus, which has the room below the box)
void BottomNote(const std::string& text, uint32_t color)
{
	const int max_lines = W() < ps5video::kWidth ? 4 : 2;
	const std::vector<std::string> lines = WrapText(text, 2, W() - 160, max_lines);
	const int top = H() - 148 - (max_lines - 2) * 30;
	ps5video::FillRect(0, top, W(), 68 + (max_lines - 2) * 30, kBg); // over the box's bottom edge, which two lines would cross
	for (size_t i = 0; i < lines.size(); i++)
		DrawText(80, top + 6 + int(i) * 30, lines[i].c_str(), 2, color);
}
} // namespace

void SettingsScreen(bool over_game)
{
	NavReader nav;
	int sel = S_SHADER;
	g_pad_snap.pad = -1;
	for (;;)
	{
		PollUpdate(false);
		const std::vector<Row> rows = SettingRows();
		Background(over_game);
		DrawOptionBox("Settings", rows, sel, over_game);
		if (sel == S_UPDATES && g_upd.st.phase == update::Phase::Failed && !g_upd.st.error.empty())
		{
			// two lines (2.2, Snes9x PS5 2.10's: the folder-place reasons are about 1950 px at this size; the advice at
			// their end was cut off on one line)
			BottomNote(UpdateErrorText(g_upd.st.error), kAccent);
		}
		else if (sel == S_UPDATES && !g_upd.helper)
		{
			const char* note = T("Updates are downloaded by the helper: send the payload, then open Settings again.");
			if (W() < ps5video::kWidth)
				BottomNote(note, kDim); // (2.7: the turned menus' narrower canvas)
			else
				DrawText(80, H() - 130, note, 2, kDim);
		}
		else if (sel == S_BORDER || sel == S_BORDERS_ALL)
		{
			// 2.6: where the borders come from (two lines at most, as the TATE note below)
			BottomNote(T(sel == S_BORDER
				? "Auto: the game's own border in /data/fbneo/borders, else The Bezel Project's, downloaded the first time you "
				  "play it; until then, or for a game it has none for, the default frame. Off while TATE mode turns the picture."
				: "The Bezel Project's borders for every game in the library, downloaded by the helper in the background."),
				kDim);
		}
		else if (sel == S_TATE)
		{
			// 2.5: what the choices mean (two lines at most, as the update's reason above); 2.7 (fbneo-ps5#10): the menus
			BottomNote(T("For a TV or monitor turned on its side: right is clockwise (its top edge on the right). Over a "
				"game the menus turn with the picture (Triangle in the pause menu keeps them upright)."), kDim);
		}
		if (!over_game)
			Footer(std::string(icon::Cross) + " " + T("Change") + "     " + icon::DpadLeftRight + " " + T("Adjust") + "     " + icon::Circle + " " + T("Back"));
		Present();
		const Nav n = nav.Read();
		if (n.up || n.down)
		{
			sel = Step(sel, n.up ? -1 : 1, rows);
			if (sel == S_NETWORK && !rows[size_t(sel)].enabled)
				sel = Step(sel, n.up ? -1 : 1, rows); // over a game the Network shares row is passed over
			g_pad_snap.pad = -1; // another row: the next controller row takes the players as they are then
		}
		if (sel == S_UPDATES)
		{
			if (n.ok)
				UpdateAction();
		}
		else if (sel == S_BIOS)
		{
			if (n.ok)
				BiosScreen(over_game);
		}
		else if (sel == S_BORDERS_ALL)
		{
			if (n.ok)
			{
				g_border_ask.queued = DownloadBorders();
				g_border_ask.at = Now();
			}
		}
		else if (sel == S_PAD_CHOOSE)
		{
			if (n.ok)
			{
				ChoosePlayersScreen(over_game);
				nav = NavReader();
			}
		}
		else if (sel == S_NETWORK)
		{
			if (n.ok && rows[size_t(sel)].enabled)
			{
				NetworkMenu();
				nav = NavReader();
			}
		}
		else if (sel < S_COUNT && (n.left || n.right || n.ok))
			ChangeSetting(sel, n.left ? -1 : 1);
		if (n.back || n.options || n.menu || (n.ok && sel == S_COUNT))
		{
			Config().Save();
			return;
		}
	}
}

// ---- Choose players (2.1): "Player 1: press Cross on your controller", then Player 2... -------------------------------
// Whichever connected controller presses Cross gets the player asked for; one that joined already is passed over. It
// ends by itself once every player of the game has a controller or every connected controller has joined; on
// controller 1, OPTIONS ends it now (the players left get no controller, the controllers that didn't join no player),
// Square starts again and Circle leaves with nothing changed. Only controller 1 can end it or leave. Returns whether
// the players were changed (saved as the CONTROLLERS rows save them: in a game for that game, else the general setting).
//
// Who joined is kept by user, not by slot: a user signing out moves the later users' pads up a slot (ProsperoInput), and
// their players go with them. "Connected" is the slots' state once it has held for half a second, so a read that fails
// for a moment doesn't end the screen before that controller has joined. The controllers that aren't connected when it
// ends get the players left over, in order (a user signing in later plays one), the connected ones that didn't press
// Cross none.
bool ChoosePlayersScreen(bool over_game)
{
	static const char* const kLight[emu::kPads] = {"blue", "red", "green", "pink"};
	int players = emu::GameLoaded() ? emu::GamePlayers() : emu::kPads;
	if (players <= 0 || players > emu::kPads)
		players = emu::kPads;
	int32_t holder[emu::kPads]; // player -> the user who has it (-1: nobody yet)
	int next = 0;               // the player asked for
	auto restart = [&] {
		for (int i = 0; i < emu::kPads; i++)
			holder[i] = -1;
		next = 0;
	};
	restart();
	auto player_of = [&](int32_t user) {
		for (int p = 0; p < emu::kPads; p++)
			if (user != -1 && holder[p] == user)
				return p;
		return -1;
	};
	uint32_t prev[emu::kPads];
	int32_t user[emu::kPads];
	ps5input::Poll();
	unsigned connected = 0; // (debounced)
	for (int c = 0; c < emu::kPads; c++)
	{
		prev[c] = ps5input::Pad(c).raw_buttons; // buttons held from before don't count
		user[c] = ps5input::User(c);
		connected |= ps5input::Pad(c).connected ? 1u << c : 0;
	}
	unsigned seen = connected;
	int stable = 0;
	OrbisLog("[players] choose players: %d player(s)", players);
	int done_frames = -1; // counting down once it is over (the list shown a moment)
	for (;;)
	{
		ps5input::Poll();
		unsigned now_conn = 0;
		uint32_t down[emu::kPads];
		for (int c = 0; c < emu::kPads; c++)
		{
			const ps5input::PadState& st = ps5input::Pad(c);
			const int32_t u = ps5input::User(c);
			now_conn |= st.connected ? 1u << c : 0;
			// another user's pad in this slot now: its buttons held from before don't count either
			down[c] = u == user[c] ? st.raw_buttons & ~prev[c] : 0;
			prev[c] = st.raw_buttons;
			user[c] = u;
		}
		if (now_conn != seen)
		{
			seen = now_conn;
			stable = 0;
		}
		else if (seen != connected && ++stable >= 30)
			connected = seen;
		if (done_frames < 0)
		{
			if (down[0] & SCE_PAD_BUTTON_CIRCLE)
			{
				OrbisLog("[players] cancelled: nothing changed");
				return false;
			}
			if (down[0] & SCE_PAD_BUTTON_SQUARE)
			{
				OrbisLog("[players] start again");
				restart();
				continue;
			}
			for (int c = 0; c < emu::kPads && next < players; c++)
				if ((now_conn & (1u << c)) && (down[c] & SCE_PAD_BUTTON_CROSS) && user[c] != -1 && player_of(user[c]) < 0)
				{
					holder[next] = user[c];
					OrbisLog("[players] player %d: controller %d (user %x)", next + 1, c + 1, unsigned(user[c]));
					next++;
				}
			bool all_in = next > 0;
			for (int c = 0; c < emu::kPads; c++)
				all_in = all_in && (!(connected & (1u << c)) || player_of(user[c]) >= 0);
			const bool now = (down[0] & SCE_PAD_BUTTON_OPTIONS) != 0;
			if (now && next == 0)
			{
				OrbisLog("[players] OPTIONS with nobody in: cancelled, nothing changed");
				return false;
			}
			if (next == players || all_in || now)
			{
				OrbisLog("[players] done (%s)", next == players ? "every player has a controller"
						: all_in ? "every connected controller joined" : "OPTIONS");
				done_frames = 45;
			}
		}
		else if (--done_frames <= 0)
			break;

		// the screen
		std::vector<Row> rows;
		Row prompt{done_frames >= 0 ? std::string(T("Players chosen.")) :
			Fmt(T("Player %d: press %s on your controller"), next + 1, icon::Cross), ""};
		prompt.action = true;
		rows.push_back(prompt);
		rows.push_back({"PLAYERS", "", true, true});
		for (int p = 0; p < players; p++)
		{
			int slot = -1;
			for (int c = 0; c < emu::kPads; c++)
				if (holder[p] != -1 && user[c] == holder[p])
					slot = c;
			Row r{Fmt(T("Player %d"), p + 1), slot >= 0 ? Fmt(T("Controller %d (%s light)"), slot + 1, T(kLight[slot]))
												 : std::string(p == next && done_frames < 0 ? "Waiting..." : "-")};
			r.action = true;
			r.value_color = slot >= 0 ? Rgb(120, 220, 140) : kDim;
			rows.push_back(r);
		}
		rows.push_back({"CONTROLLERS", "", true, true});
		for (int c = 0; c < emu::kPads; c++)
		{
			const bool on = now_conn & (1u << c);
			const int p = on ? player_of(user[c]) : -1;
			Row r{Fmt(T("Controller %d (%s light)"), c + 1, T(kLight[c])),
				p >= 0 ? Fmt(T("Player %d"), p + 1) : on ? "Free" : "Not connected", on};
			r.action = true;
			r.value_color = p >= 0 ? Rgb(120, 220, 140) : on ? kAccent : kDim;
			rows.push_back(r);
		}
		Background(over_game);
		const int bottom = DrawOptionBox("Choose players", rows, 0, over_game);
		const std::string help = Fmt(T("Controller 1:  %s Done     %s Start again     %s Cancel"), icon::Options, icon::Square,
			icon::Circle);
		DrawText((W() - TextWidth(help.c_str(), 3)) / 2, std::min(H() - 60, bottom + 20), help.c_str(), 3, kText);
		Present();
	}
	// each connected controller: the player its user joined as, or none; the others: the players left over, in order
	int result[emu::kPads];
	bool taken[emu::kPads] = {};
	for (int c = 0; c < emu::kPads; c++)
	{
		const int p = (connected & (1u << c)) ? player_of(user[c]) : -1;
		result[c] = p >= 0 ? p : emu::kNoPlayer;
		if (p >= 0)
			taken[p] = true;
	}
	for (int c = 0, p = 0; c < emu::kPads; c++)
		if (!(connected & (1u << c)))
		{
			while (p < emu::kPads && taken[p])
				p++;
			if (p < emu::kPads)
				taken[p] = true;
			result[c] = p < emu::kPads ? p : emu::kNoPlayer;
		}
	OrbisLog("[players] chosen: controller 1=%d controller 2=%d controller 3=%d controller 4=%d (0: none)", result[0] + 1,
		result[1] + 1, result[2] + 1, result[3] + 1);
	emu::SetPlayers(result);
	if (!emu::GameLoaded())
		Config().Save();
	return true;
}

// The game's DIP switches: Left / Right change one (kept per game), the last rows put the defaults back.
void DipScreen()
{
	NavReader nav;
	int sel = 0;
	for (;;)
	{
		const std::vector<burn::DipGroup> dips = emu::Dips();
		std::vector<Row> rows;
		for (const burn::DipGroup& d : dips)
		{
			std::string v = d.current >= 0 && size_t(d.current) < d.options.size() ? d.options[size_t(d.current)] : "?";
			if (d.current != d.def)
				v += " *";
			rows.push_back({d.name, v});
		}
		const int n_dips = int(rows.size());
		rows.push_back({"Default DIP switches", ""});
		rows.push_back({"Back", ""});
		sel = std::min(sel, int(rows.size()) - 1);
		Background(true);
		DrawOptionBox("DIP switches  (most take effect after Reset)", rows, sel, true);
		Present();
		const Nav n = nav.Read();
		if (n.up)
			sel = Step(sel, -1, rows);
		if (n.down)
			sel = Step(sel, 1, rows);
		if (sel < n_dips && (n.left || n.right || n.ok))
		{
			const burn::DipGroup& d = dips[size_t(sel)];
			const int count = int(d.options.size());
			emu::SetDip(sel, ((d.current + (n.left ? -1 : 1)) % count + count) % count);
		}
		else if (n.ok && sel == n_dips)
			emu::ResetDips();
		if (n.back || n.options || n.menu || (n.ok && sel == n_dips + 1))
			return;
	}
}

// Word wrap into lines that fit max_px at `scale`.
std::vector<std::string> Wrap(const std::string& text, int scale, int max_px)
{
	std::vector<std::string> lines;
	std::string cur;
	size_t pos = 0;
	while (pos <= text.size())
	{
		size_t sp = text.find(' ', pos);
		if (sp == std::string::npos)
			sp = text.size();
		const std::string word = text.substr(pos, sp - pos);
		const std::string tryline = cur.empty() ? word : cur + " " + word;
		if (!cur.empty() && TextWidth(tryline.c_str(), scale) > max_px)
		{
			lines.push_back(cur);
			cur = word;
		}
		else
			cur = tryline;
		pos = sp + 1;
	}
	if (!cur.empty())
		lines.push_back(cur);
	return lines;
}
// Settings, BIOS sets: each BIOS set FBNeo's games use (the last library scan's check), those your games need
// first; the selected one's details under the list.
void BiosScreen(bool over_game)
{
	const std::vector<BiosStatus> report = BiosReport();
	std::vector<Row> rows;
	std::vector<int> index; // row -> report entry (-1: a header or Back)
	bool other_header = false;
	if (!report.empty() && report[0].games > 0)
	{
		rows.push_back({"NEEDED BY YOUR GAMES", "", true, true});
		index.push_back(-1);
	}
	for (size_t i = 0; i < report.size(); i++)
	{
		const BiosStatus& b = report[i];
		if (b.games == 0 && !other_header)
		{
			rows.push_back({"OTHER BIOS SETS (none of your games needs them)", "", true, true});
			index.push_back(-1);
			other_header = true;
		}
		std::string v = b.path.empty() ? (b.games > 0 ? "Missing" : "Not found")
			: b.pending ? "Not checked yet"
			: b.missing.empty() ? "OK"
			: Fmt(T(b.missing.size() == 1 ? "%zu ROM missing" : "%zu ROMs missing"), b.missing.size());
		const std::string file = b.path.empty() ? b.set + ".zip" : b.path.substr(b.path.find_last_of('/') + 1);
		Row r{file + "  -  " + b.title, v, b.games > 0 || !b.path.empty()};
		r.action = true;
		r.value_color = b.ok() ? Rgb(120, 220, 140) : b.pending ? kDim : b.games > 0 ? Rgb(255, 120, 120) : kDim;
		rows.push_back(r);
		index.push_back(int(i));
	}
	rows.push_back({"Back", ""});
	index.push_back(-1);
	OrbisLog("[bios] screen: %zu BIOS set(s)", report.size());

	NavReader nav;
	int sel = Step(int(rows.size()) - 1, 1, rows); // the first row that isn't a header
	for (;;)
	{
		Background(over_game);
		const int bottom = DrawOptionBox("BIOS sets", rows, sel, over_game, 12);
		// the selected set's details
		std::string detail;
		const int e = index[size_t(sel)];
		if (e >= 0)
		{
			const BiosStatus& b = report[size_t(e)];
			const std::string need = b.games > 0
				? Fmt(T("Needed by %d of your games (%d in FBNeo)."), b.games, b.drivers)
				: Fmt(T("Needed by %d of FBNeo's games, none of them in your library."), b.drivers);
			if (b.path.empty())
				detail = need + " " +
					Fmt(T("Not found: put %s.zip (FBNeo %s's set) in /data/fbneo/roms or fbneo/roms on a USB drive."),
						b.set.c_str(), FBNEO_CORE_VERSION);
			else if (b.pending)
				detail = need + " " + Fmt(T("Found on a network share: %s. It is checked in the background while the game list is open."),
					b.path.c_str());
			else if (!b.missing.empty())
			{
				std::string list;
				for (size_t m = 0; m < b.missing.size() && m < 8; m++)
					list += (m ? ", " : "") + b.missing[m];
				if (b.missing.size() > 8)
					list = Fmt(T("%s and %zu more"), list.c_str(), b.missing.size() - 8);
				detail = need + " " + Fmt(T("%s lacks: %s."), b.path.c_str(), list.c_str());
			}
			else
			{
				detail = need + " " + Fmt(T("Found: %s."), b.path.c_str());
				if (b.optional > 0)
					detail += " " + Fmt(T(b.set == "neogeo" ? "Optional versions found: %d of %d (the BIOS DIP switch picks one)."
															: "Optional versions found: %d of %d."),
										 b.optional_found, b.optional);
			}
		}
		else if (report.empty())
			detail = T("No game in FBNeo's list needs a BIOS set.");
		else
			detail = T("The list is from the last time the game list was read (the shelf reads it each time it opens).");
		int y = bottom + 14;
		for (const std::string& line : Wrap(detail, 2, W() - 200))
		{
			if (y > H() - (over_game ? 40 : 110))
				break;
			DrawText(100, y, line.c_str(), 2, kText);
			y += 34;
		}
		if (!over_game)
			Footer(std::string(icon::DpadUpDown) + " " + T("Browse") + "     " + icon::Circle + " " + T("Back"));
		Present();
		const Nav n = nav.Read();
		if (n.up)
			sel = Step(sel, -1, rows);
		if (n.down)
			sel = Step(sel, 1, rows);
		if (n.back || n.options || n.menu || (n.ok && sel == int(rows.size()) - 1))
			return;
	}
}
// 2.7 (fbneo-ps5#11): the game's cheats, from FBNeo's cheat files in /data/fbneo/cheats (<set>.ini or its parent's,
// cheat.dat, MAME's <set>.xml): Left / Right (or Cross) change one, kept per game; a cheat with no options is a heading.
void CheatsScreen()
{
	NavReader nav;
	int sel = -1;
	for (;;)
	{
		const std::vector<burn::Cheat> cheats = emu::Cheats();
		std::vector<Row> rows;
		for (const burn::Cheat& c : cheats)
		{
			Row r{c.name, c.options.empty() ? "" : c.options[size_t(c.current)]};
			r.raw = true;
			if (c.options.empty())
			{
				r.header = true;
				r.note = true; // a heading: the file's text as it is
			}
			rows.push_back(r);
		}
		const bool blocked = emu::CheatsBlocked();
		if (cheats.empty())
		{
			Row r{T(blocked ? "This game's cheat files were not read." : "No cheats found for this game."), "", true, true};
			r.note = true;
			rows.push_back(r);
		}
		const int again = blocked ? int(rows.size()) : -1; // "Read them again"
		if (blocked)
			rows.push_back({"Read them again", ""});
		rows.push_back({"Back", ""});
		const int back = int(rows.size()) - 1;
		if (sel < 0 || sel > back || rows[size_t(sel)].header)
			sel = Step(sel < 0 ? back : sel, 1, rows); // the first row that isn't a heading
		Background(true);
		DrawOptionBox("Cheats", rows, sel, true);
		if (cheats.empty() && blocked)
			BottomNote(T("FBNeo PS5 stopped while it read or ran them last time, so they are left unread until they change: "
				"fix or remove the game's files in /data/fbneo/cheats, or read them again."), kAccent);
		else if (cheats.empty())
			BottomNote(T("FBNeo's cheat files go in /data/fbneo/cheats: the game's own <set>.ini (or its parent's), MAME's "
				"cheat.dat, or <set>.xml from MAME's cheat.7z."), kDim);
		else if (sel < int(cheats.size()) && !cheats[size_t(sel)].comment.empty())
			BottomNote(cheats[size_t(sel)].comment, kDim);
		Present();
		const Nav n = nav.Read();
		if (n.up)
			sel = Step(sel, -1, rows);
		if (n.down)
			sel = Step(sel, 1, rows);
		if (sel < int(cheats.size()) && (n.left || n.right || n.ok))
		{
			const burn::Cheat& c = cheats[size_t(sel)];
			const int count = int(c.options.size());
			if (count > 0)
				emu::SetCheat(sel, ((c.current + (n.left ? -1 : 1)) % count + count) % count);
		}
		if (n.ok && sel == again)
		{
			emu::ReadCheatsAgain();
			sel = -1;
		}
		if (n.back || n.options || n.menu || (n.ok && sel == back))
			return;
	}
}
} // namespace

void SettingsMenu()
{
	SettingsScreen(false);
}

void NetplayMenu()
{
	NavReader nav;
	auto& cfg = Config();
	int selection = 0;
	std::string notice;
	for (;;)
	{
		const auto& status = emu::NetplayStatus();
		const bool active = emu::NetplayActive();
		std::string phase;
		switch (status.phase)
		{
			case netplay::Phase::Listening: phase = "Waiting for player 2"; break;
			case netplay::Phase::Connecting: phase = "Connecting"; break;
			case netplay::Phase::Synchronizing: phase = "Synchronizing game state"; break;
			case netplay::Phase::Playing: phase = status.host ? "Connected: Player 1" : "Connected: Player 2"; break;
			default: phase = "Offline"; break;
		}
		std::vector<Row> rows = {
			{"Status", phase},
			{"Host IPv4 address", cfg.netplay_address.empty() ? "Enter host IP" : cfg.netplay_address, !active},
			{"TCP port", std::to_string(cfg.netplay_port), !active},
			{"Host a game (Player 1)", "", !active && emu::GameLoaded()},
			{"Join a game (Player 2)", "", !active && emu::GameLoaded()},
			{"Disconnect", "", active},
			{"Back", ""}
		};
		Background(emu::GameLoaded());
		DrawOptionBox("Netplay", rows, selection, emu::GameLoaded());
		std::string message = !status.error.empty() ? status.error : notice;
		if (message.empty()) message = "Load the same game on both consoles. Both players must resume to play.";
		auto lines = Wrap(T(message.c_str()), 2, W() - 180);
		int y = H() - 110;
		for (const auto& line : lines) { if (y < H() - 35) DrawText(90, y, line.c_str(), 2, kAccent); y += 30; }
		Present();
		const auto input = nav.Read();
		if (input.up || input.down) selection = Step(selection, input.up ? -1 : 1, rows);
		if (input.back || input.options || input.menu || (input.ok && selection == 6)) { cfg.Save(); return; }
		if (!input.ok || !rows[size_t(selection)].enabled) continue;
		if (selection == 1)
		{ EditText("Host IPv4 address", cfg.netplay_address, false, 15); nav = NavReader(); }
		else if (selection == 2)
		{
			std::string value = std::to_string(cfg.netplay_port);
			if (EditText("TCP port (1-65535)", value, false, 5))
			{
				char* end = nullptr; long port = strtol(value.c_str(), &end, 10);
				if (!value.empty() && end && !*end && port > 0 && port <= 65535) cfg.netplay_port = int(port);
			}
			nav = NavReader();
		}
		else if (selection == 3 || selection == 4)
		{
			const bool ok = selection == 3 ? emu::NetplayHost(uint16_t(cfg.netplay_port)) :
				emu::NetplayJoin(cfg.netplay_address, uint16_t(cfg.netplay_port));
			notice = ok ? "Resume on both consoles after connecting. Controller 1 is your online controller." :
				!emu::NetplayStartError().empty() ? emu::NetplayStartError() // (2.7: the reason, as the message over the game)
				: "Could not start. Use the same build and a game with reversible states (no hard disk).";
			cfg.Save();
		}
		else if (selection == 5) { emu::NetplayStop(); notice = "Disconnected. Your offline game state was restored."; }
	}
}

PauseAction PauseMenu()
{
	Settings& cfg = Config();
	NavReader nav;
	enum Item
	{
		I_RESUME,
		I_SAVE,
		I_LOAD,
		I_SLOT,
		I_DIPS,
		I_PLAYERS,
		I_SERVICE,
		I_TEST,
		I_NETPLAY,
		I_SETTINGS,
		I_CHEATS, // 2.7 (fbneo-ps5#11)
		I_RESET,
		I_POWER,
		I_LIST,
		I_QUIT,
		I_COUNT
	};
	int sel = I_RESUME;
	std::string toast;
	double toast_until = 0;

	for (;;)
	{
		char buf[128];
		std::vector<Row> rows(I_COUNT);
		rows[I_RESUME] = {"Resume", ""};
		snprintf(buf, sizeof(buf), T("Save state (slot %d)"), cfg.state_slot);
		rows[I_SAVE] = {buf, ""};
		snprintf(buf, sizeof(buf), T("Load state (slot %d)"), cfg.state_slot);
		rows[I_LOAD] = {buf, "", emu::StateExists(cfg.state_slot)};
		snprintf(buf, sizeof(buf), T(emu::StateExists(cfg.state_slot) ? "%d (used)" : "%d (empty)"), cfg.state_slot);
		rows[I_SLOT] = {"State slot", buf};
		rows[I_DIPS] = {"DIP switches", "", !emu::Dips().empty()};
		rows[I_PLAYERS] = {"Choose players", ""};
		rows[I_SERVICE] = {"Service button", ""};
		rows[I_TEST] = {"Test switch (the machine's own menu)", ""};
		rows[I_NETPLAY] = {"Netplay", emu::NetplayActive() ? "Session / Disconnect" : "Host / Join"};
		rows[I_SETTINGS] = {"Settings", ""};
		{
			int cheats = 0, on = 0;
			for (const burn::Cheat& c : emu::Cheats())
				if (!c.options.empty())
				{
					cheats++;
					on += c.current > 0;
				}
			rows[I_CHEATS] = {"Cheats", emu::CheatsBlocked() ? "Not read" : cheats == 0 ? "No cheat file" : on ? Fmt(T("%d on"), on) : ""};
			rows[I_CHEATS].action = true;
			rows[I_CHEATS].value_color = on ? Rgb(120, 220, 140) : 0;
		}
		rows[I_RESET] = {"Reset", ""};
		rows[I_POWER] = {"Power cycle", ""};
		rows[I_LIST] = {"Back to the game list", ""};
		rows[I_QUIT] = {"Quit FBNeo PS5", ""};
		if (emu::NetplayActive())
			for (int item : {I_SAVE, I_LOAD, I_SLOT, I_DIPS, I_PLAYERS, I_SERVICE, I_TEST, I_SETTINGS, I_CHEATS, I_RESET, I_POWER}) rows[size_t(item)].enabled = false;

		Background(true);
		const std::string sys = emu::SystemName();
		const int bottom = DrawOptionBox(emu::GameTitle(), rows, sel, true);
		if (!sys.empty())
			DrawText((W() + BoxWidth()) / 2 - 30 - TextWidth(sys.c_str(), 2) - 40, (H() - (120 + I_COUNT * 46 + 30)) / 2 + 40,
				sys.c_str(), 2, kDim);
		// 2.7 (fbneo-ps5#10): while TATE mode turns the picture, Triangle turns the menus with it or keeps them upright
		if (emu::TateTurns())
		{
			const std::string hint = Fmt(T(cfg.menu_tate ? "%s Menus upright" : "%s Menus turned with the picture"),
				icon::Triangle);
			DrawText((W() - TextWidth(hint.c_str(), 2)) / 2, std::min(H() - 50, bottom + 16), hint.c_str(), 2, kDim);
		}
		if (!toast.empty() && Now() < toast_until)
		{
			const char* tt = T(toast.c_str());
			const int tw = TextWidth(tt, 3);
			ps5video::FillRect((W() - tw) / 2 - 30, H() - 110, tw + 60, 70, kSel);
			DrawText((W() - tw) / 2, H() - 90, tt, 3, kText);
		}
		Present();

		const Nav n = nav.Read();
		if (n.up)
			sel = Step(sel, -1, rows);
		if (n.down)
			sel = Step(sel, 1, rows);
		if (n.back || n.options || n.menu)
			return PauseAction::Resume;
		if (n.triangle && emu::TateTurns())
		{
			cfg.menu_tate = !cfg.menu_tate;
			cfg.Save();
			OrbisLog("[menu] the menus over a TATE picture: %s", cfg.menu_tate ? "turned with it" : "upright");
		}

		if (sel == I_SLOT && rows[I_SLOT].enabled && (n.left || n.right || n.ok))
		{
			cfg.state_slot = n.left ? (cfg.state_slot + 8) % 10 + 1 : cfg.state_slot % 10 + 1;
			cfg.Save();
		}
		else if (n.ok && rows[size_t(sel)].enabled)
		{
			switch (sel)
			{
				case I_RESUME: return PauseAction::Resume;
				case I_SAVE:
					toast = emu::SaveState(cfg.state_slot) ? "State saved." : "Could not save the state.";
					toast_until = Now() + 2.0;
					cfg.Save();
					break;
				case I_LOAD:
					if (emu::LoadState(cfg.state_slot))
						return PauseAction::Resume;
					toast = "This slot is empty.";
					toast_until = Now() + 2.0;
					break;
				case I_DIPS:
					if (!emu::Dips().empty())
					{
						DipScreen();
						nav = NavReader();
					}
					break;
				case I_PLAYERS:
					if (ChoosePlayersScreen(true))
						return PauseAction::Resume; // (the buttons still held don't reach the game: emu::Resume)
					nav = NavReader();
					break;
				case I_SERVICE:
					emu::PressService();
					return PauseAction::Resume;
				case I_TEST:
					emu::PressTest();
					return PauseAction::Resume;
				case I_NETPLAY:
					NetplayMenu(); nav = NavReader(); break;
				case I_SETTINGS:
					SettingsScreen(true);
					nav = NavReader();
					break;
				case I_CHEATS:
					CheatsScreen();
					nav = NavReader();
					break;
				case I_RESET:
					emu::Reset();
					return PauseAction::Resume;
				case I_POWER:
					emu::PowerCycle();
					return PauseAction::Resume;
				case I_LIST: return PauseAction::BackToList;
				case I_QUIT: return PauseAction::Quit;
				default: break;
			}
		}
	}
}

void MessageBox(const std::string& title, const std::string& text)
{
	NavReader nav;
	const int bw = 1400;
	const std::vector<std::string> lines = Wrap(T(text.c_str()), 3, bw - 80);
	const int bh = 220 + int(lines.size()) * 44;
	for (;;)
	{
		Header("");
		const int bx = (W() - bw) / 2, by = (H() - bh) / 2;
		ps5video::FillRect(bx - 4, by - 4, bw + 8, bh + 8, kAccent);
		ps5video::FillRect(bx, by, bw, bh, kPanel);
		DrawText(bx + 40, by + 30, FitText(T(title.c_str()), 5, bw - 80).c_str(), 5, kAccent);
		int y = by + 120;
		for (const std::string& l : lines)
		{
			DrawText(bx + 40, y, l.c_str(), 3, kText);
			y += 44;
		}
		DrawText(bx + 40, by + bh - 70, (std::string(icon::Cross) + " " + T("OK")).c_str(), 3, kDim);
		Present();
		const Nav n = nav.Read();
		if (n.ok || n.back || n.options)
			return;
	}
}
} // namespace fe
