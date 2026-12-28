// FBNeo PS5: the core and fe_burn.cpp on the host, without the PS5 layer (tests and checks).
//
//   fbneo_headless list [arcade|all]            the drivers: name, parent, board, hardware, flags, title
//   fbneo_headless roms <set>                   the set's ROMs: index, name, length, CRC, type
//   fbneo_headless dat <out.dat> <commit> <date> [<last> <date> [<mame> <date>]]  the ROM DAT of every driver built
//       in, by FBNeo's own DAT writer (host/fbneo_dat.cpp); <commit> and <date>: the FBNeo commit the core is built
//       from, <last>: the last upstream commit taken since, <mame>: the MAME commit of the port's own drivers
//       (tools/make_dat.sh, from core-base.txt)
//   fbneo_headless nvram <rom dir> <set>          fills the set's NVRAM areas with 0x5a, unloads (fe_burn writes
//       <saves>/<set>.nvram), loads the set again and checks that the areas hold 0x5a
//   fbneo_headless dips <rom dir> <set>           moves the DIP switches off their defaults (a group named like an earlier
//       one stays as it is), saves them (SaveDips), loads the set again, reads them back (LoadDips) and checks that each
//       group has its setting back
//   fbneo_headless palette <rom dir> <set>        fills the set's RAM (palette and video RAM too) with 0x5a and draws a
//       frame: "lit N" counts the pixels that aren't black (0 when the driver never made its palette)
//   fbneo_headless dipstart <rom dir> <set>       loads the set and checks that its DIP switch inputs already hold their
//       defaults as the driver starts (FBNeo's frontends set them before BurnDrvInit)
//   fbneo_headless check <rom dir> <set> [--cancelled]   the shelf's ROM check (burn::CheckRoms) of the set's archives
//       (.zip, else .7z) in <rom dir>: "missing N read_error 0|1 stamps <set><stamp>;..."; --cancelled: with its cancel
//       flag already set (NetCheck stopping), which must end as a read error, not as ROMs missing
//   fbneo_headless bench <rom dir> <set> <frames> the time a frame takes (drawn), and a save state's: its time and size
//   fbneo_headless run <rom dir> <set> <frames> [out.ppm] [--state] [--dips] [--drive] [--wav out.wav]
//           [--shots <prefix> <every>] [--input k=v,...] [--inputs]
//       runs the set for N frames (no input but coin+start pressed at frames 60 and 90 and fire 1 every 8 frames
//       after 120), writes the last picture as a PPM, prints the picture size, the sound's level and a picture
//       checksum; --state also saves a state halfway, runs on, loads it back and checks that the same frames
//       follow (the same picture checksum); --dips lists the DIP switches. --drive: a driving game's inputs instead
//       (coin at 400, start at 500, 800, 1000 and 1200, fire 1 held from 1300 as a trigger half then fully pressed,
//       the stick swinging left and right from 1500, fire 3 (shift up) at 1700); --wav writes the sound (48 kHz stereo);
//       --shots writes every <every>th picture as <prefix><frame>.ppm; --input: player 1's input held from the first
//       frame to the last instead (keys stick_x, stick_y, pressure1..8, fire1..8, coin, start, test, service, and
//       from=N, until=M: held only from frame N to M; --input again for another one; e.g. stick_x=-128,pressure1=255);
//       --inputs prints the analog inputs' values after the last frame.
//   fbneo_headless cheats <rom dir> <set> [<cheat>=<option>...] [--peek <hex address>]... [--off]   (2.7,
//       fbneo-ps5#11) the set's cheats from the folder in FBNEO_HEADLESS_CHEATS: switches the ones given on
//       (burn::SetCheat; saved in <scratch>/<set>.cheats), runs 10 frames (--off: then every cheat off, as netplay does,
//       burn::CheatsOff) and prints each cheat ("cheat <n> <name> | <option> | <options>"), each --peek's byte of the
//       main CPU, read as the cheat engine reads it ("peek <address> <value>"), and "cheats used" when one was switched
//       on in this run (netplay is refused then); first "mark kept" when the guard's mark stays for the game's first
//       frames (a kept cheat was switched back on)
//
// SPDX-License-Identifier: MIT

#include "fe_burn.h"

#include <sys/stat.h>

#include <cinttypes>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "burnint.h"

int FbneoPs5WriteDat(const char* path, const char* commit, const char* date, const std::vector<std::string>& leave_out,
	const char* last, const char* last_date, const char* mame, const char* mame_date); // fbneo_dat.cpp

namespace
{
void Log(const char* line)
{
	fprintf(stderr, "%s\n", line);
}

uint64_t Hash(const uint32_t* p, size_t n)
{
	uint64_t h = 1469598103934665603ull;
	for (size_t i = 0; i < n; i++)
		h = (h ^ p[i]) * 1099511628211ull;
	return h;
}

bool WritePpm(const char* path, const uint32_t* px, int w, int h)
{
	FILE* f = fopen(path, "wb");
	if (!f)
		return false;
	fprintf(f, "P6\n%d %d\n255\n", w, h);
	for (int i = 0; i < w * h; i++)
	{
		const uint8_t rgb[3] = {uint8_t(px[i] >> 16), uint8_t(px[i] >> 8), uint8_t(px[i])};
		fwrite(rgb, 1, 3, f);
	}
	return fclose(f) == 0;
}

burn::Input InputFor(uint64_t frame)
{
	burn::Input in;
	burn::PlayerInput& p = in.player[0];
	p.coin = frame >= 60 && frame < 64;
	p.start = frame >= 90 && frame < 94;
	p.button[0] = frame >= 120 && (frame / 8) % 2 == 0;
	p.right = frame >= 150 && (frame / 30) % 2 == 0;
	return in;
}

burn::Input DriveInputFor(uint64_t frame)
{
	burn::Input in;
	burn::PlayerInput& p = in.player[0];
	p.coin = frame >= 400 && frame < 406;
	p.start = (frame >= 500 && frame < 506) || (frame >= 800 && frame < 806) || (frame >= 1000 && frame < 1006) ||
		(frame >= 1200 && frame < 1206);
	if (frame >= 1300)
	{
		p.pressure[0] = frame < 1450 ? 128 : 255;
		p.button[0] = true;
	}
	if (frame >= 1500)
	{
		const int phase = int(frame % 240);
		p.stick_x = int8_t(phase < 120 ? (phase - 60) : (180 - phase)); // -60..60
	}
	p.button[2] = frame >= 1700 && frame < 1706;
	return in;
}

long g_hold_from = 0, g_hold_until = -1; // --input's from= / until= (frames), for the one being read
bool ParseInput(const std::string& spec, burn::Input* out)
{
	g_hold_from = 0;
	g_hold_until = -1;
	burn::PlayerInput& p = out->player[0];
	size_t at = 0;
	while (at < spec.size())
	{
		size_t end = spec.find(',', at);
		if (end == std::string::npos)
			end = spec.size();
		const std::string kv = spec.substr(at, end - at);
		at = end + 1;
		const size_t eq = kv.find('=');
		if (eq == std::string::npos)
			return false;
		const std::string k = kv.substr(0, eq);
		const int v = atoi(kv.c_str() + eq + 1);
		if (k == "stick_x") p.stick_x = int8_t(std::max(-128, std::min(127, v)));
		else if (k == "stick_y") p.stick_y = int8_t(std::max(-128, std::min(127, v)));
		else if (k == "coin") p.coin = v != 0;
		else if (k == "start") p.start = v != 0;
		else if (k == "test") out->test = v != 0;
		else if (k == "from") g_hold_from = v;
		else if (k == "until") g_hold_until = v;
		else if (k == "service") out->service = v != 0;
		else if (k.compare(0, 8, "pressure") == 0 && k.size() == 9 && k[8] >= '1' && k[8] <= '8')
			p.pressure[k[8] - '1'] = uint8_t(std::max(0, std::min(255, v)));
		else if (k.compare(0, 4, "fire") == 0 && k.size() == 5 && k[4] >= '1' && k[4] <= '8')
			p.button[k[4] - '1'] = v != 0;
		else
			return false;
	}
	return true;
}

bool WriteWav(const char* path, const std::vector<int16_t>& pcm)
{
	FILE* f = fopen(path, "wb");
	if (!f)
		return false;
	const uint32_t data = uint32_t(pcm.size() * 2), rate = 48000;
	auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
	auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
	fwrite("RIFF", 1, 4, f);
	u32(36 + data);
	fwrite("WAVEfmt ", 1, 8, f);
	u32(16);
	u16(1);
	u16(2);
	u32(rate);
	u32(rate * 4);
	u16(4);
	u16(16);
	fwrite("data", 1, 4, f);
	u32(data);
	fwrite(pcm.data(), 2, pcm.size(), f);
	return fclose(f) == 0;
}
} // namespace

// the cheat engine's read of the running game's memory (src/burn/cheat.cpp), for the cheats command
unsigned int ReadValueAtHardwareAddress(uint32_t address, unsigned int size, int isLittleEndian);

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		fprintf(stderr, "usage: see the comment at the top of fbneo_headless.cpp\n");
		return 2;
	}
	burn::SetLog(Log);
	const char* tmp = getenv("TMPDIR");
	const std::string scratch = std::string(tmp && *tmp ? tmp : "/tmp") + "/fbneo-headless";
	mkdir(scratch.c_str(), 0755);
	burn::Paths paths;
	paths.saves = paths.samples = paths.hiscore = paths.blend = paths.config = scratch;
	const char* cheats = getenv("FBNEO_HEADLESS_CHEATS"); // 2.7: the cheat files' folder (none: no cheats)
	paths.cheats = cheats ? cheats : "";
	if (!burn::Init(paths))
		return 1;
	const std::string cmd = argv[1];
	if (cmd == "list")
	{
		const bool all = argc > 2 && std::string(argv[2]) == "all";
		int shown = 0;
		for (int i = 0; i < burn::DriverCount(); i++)
		{
			burn::Driver d;
			if (!burn::GetDriver(i, &d) || (!all && !d.arcade))
				continue;
			printf("%s\t%s\t%s\t%08x\t%08x\t%s\t%s\t%s\t%s\n", d.name.c_str(), d.parent.c_str(), d.board.c_str(), d.hardware,
				d.flags, d.system.c_str(), d.maker.c_str(), d.year.c_str(), d.title.c_str());
			shown++;
		}
		fprintf(stderr, "%d drivers\n", shown);
		return 0;
	}
	if (cmd == "dat" && argc > 4)
	{
		// the DAT has the sets the shelf can list: not those of the drivers it leaves out (the Neo Geo CDZ's BIOS)
		std::vector<std::string> leave_out;
		for (int i = 0; i < burn::DriverCount(); i++)
		{
			burn::Driver d;
			if (burn::GetDriver(i, &d) && !d.arcade)
				leave_out.push_back(d.name);
		}
		// (2.2) argv[5], argv[6]: the last upstream commit taken since the base, and its date (core-base.txt); (2.3)
		// argv[7], argv[8]: the MAME commit the port's own drivers come from, and its date
		return FbneoPs5WriteDat(argv[2], argv[3], argv[4], leave_out, argc > 6 ? argv[5] : "", argc > 6 ? argv[6] : "",
			argc > 8 ? argv[7] : "", argc > 8 ? argv[8] : "");
	}
	if (cmd == "roms" && argc > 2)
	{
		const int drv = burn::FindDriver(argv[2]);
		if (drv < 0)
			return 1;
		nBurnDrvActive = UINT32(drv);
		for (UINT32 i = 0; i < 1024; i++)
		{
			struct BurnRomInfo ri = {};
			if (BurnDrvGetRomInfo(&ri, i) != 0)
				break;
			char* name = nullptr;
			BurnDrvGetRomName(&name, i, 0);
			printf("%u\t%s\t%u\t%08x\t%08x\n", i, name ? name : "", ri.nLen, ri.nCrc, ri.nType);
		}
		for (UINT32 j = 0; j < 8; j++)
		{
			char* z = nullptr;
			if (BurnDrvGetZipName(&z, j) != 0 || !z)
				break;
			printf("zip\t%s\n", z);
		}
		if (const char* b = BurnDrvGetTextA(DRV_BOARDROM))
			printf("board\t%s\n", b);
		return 0;
	}
	if (cmd == "check" && argc > 3)
	{
		const std::string dir = argv[2];
		const int drv = burn::FindDriver(argv[3]);
		if (drv < 0)
			return 1;
		std::atomic<bool> cancel{argc > 4 && std::string(argv[4]) == "--cancelled"};
		auto find = [&](const std::string& set) {
			for (const char* ext : {".zip", ".7z"})
			{
				const std::string p = dir + "/" + set + ext;
				if (access(p.c_str(), R_OK) == 0)
					return p;
			}
			return std::string();
		};
		const burn::RomCheck rc = burn::CheckRoms(drv, find, &cancel);
		std::string stamps;
		for (const auto& st : rc.stamps)
			stamps += st.first + st.second + ";";
		printf("missing %zu read_error %d stamps %s\n", rc.missing.size(), rc.read_error ? 1 : 0, stamps.c_str());
		return 0;
	}
	if (cmd == "nvram" && argc > 3)
	{
		const std::string dir = argv[2];
		const int drv = burn::FindDriver(argv[3]);
		auto find = [&](const std::string& set) {
			const std::string p = dir + "/" + set + ".zip";
			struct stat st = {};
			return stat(p.c_str(), &st) == 0 ? p : std::string();
		};
		std::string error;
		if (drv < 0 || !burn::Load(drv, find, &error))
			return 3;
		static size_t bytes = 0;
		static bool all = true;
		bytes = 0;
		BurnAcb = [](struct BurnArea* ba) -> INT32 {
			if (ba->Data && ba->nLen)
				memset(ba->Data, 0x5a, ba->nLen);
			bytes += ba->nLen;
			return 0;
		};
		BurnAreaScan(ACB_NVRAM | ACB_WRITE, nullptr);
		printf("nvram %zu bytes filled\n", bytes);
		burn::Unload();
		if (!burn::Load(drv, find, &error))
			return 3;
		bytes = 0;
		all = true;
		BurnAcb = [](struct BurnArea* ba) -> INT32 {
			const UINT8* p = static_cast<const UINT8*>(ba->Data);
			for (UINT32 i = 0; p && i < ba->nLen; i++)
				all = all && p[i] == 0x5a;
			bytes += ba->nLen;
			return 0;
		};
		BurnAreaScan(ACB_NVRAM | ACB_READ, nullptr);
		printf("nvram %zu bytes read back: %s\n", bytes, all && bytes ? "same" : "DIFFERENT");
		burn::Unload();
		burn::Exit();
		return all && bytes ? 0 : 6;
	}
	if (cmd == "palette" && argc > 3)
	{
		const std::string dir = argv[2];
		const int drv = burn::FindDriver(argv[3]);
		auto find = [&](const std::string& set) {
			const std::string p = dir + "/" + set + ".zip";
			struct stat st = {};
			return stat(p.c_str(), &st) == 0 ? p : std::string();
		};
		std::string error;
		if (drv < 0 || !burn::Load(drv, find, &error))
			return 3;
		BurnAcb = [](struct BurnArea* ba) -> INT32 {
			if (ba->Data && ba->nLen)
				memset(ba->Data, 0x5a, ba->nLen);
			return 0;
		};
		BurnAreaScan(ACB_MEMORY_RAM | ACB_WRITE, nullptr);
		burn::RunFrame(burn::Input(), true);
		int w = 0, h = 0;
		const uint32_t* px = burn::Picture(&w, &h);
		long lit = 0;
		for (long i = 0; px && i < long(w) * h; i++)
			lit += (px[i] & 0xffffff) ? 1 : 0;
		printf("picture %dx%d lit %ld\n", w, h, lit);
		burn::Unload();
		burn::Exit();
		return 0;
	}
	if (cmd == "dipstart" && argc > 3)
	{
		const std::string dir = argv[2];
		const int drv = burn::FindDriver(argv[3]);
		auto find = [&](const std::string& set) {
			const std::string p = dir + "/" + set + ".zip";
			struct stat st = {};
			return stat(p.c_str(), &st) == 0 ? p : std::string();
		};
		if (drv < 0)
			return 3;
		// the defaults, as inpdipsw.cpp makes them: each DIP input's value, then the driver's 0xFF entries
		nBurnDrvActive = UINT32(drv);
		std::vector<UINT8*> vals;
		std::vector<UINT8> want;
		for (UINT32 i = 0;; i++)
		{
			struct BurnInputInfo bii = {};
			if (BurnDrvGetInputInfo(&bii, i) != 0)
				break;
			vals.push_back(bii.nType == BIT_DIPSWITCH ? bii.pVal : nullptr);
			want.push_back(bii.nType == BIT_DIPSWITCH && bii.pVal ? *bii.pVal : 0);
		}
		struct BurnDIPInfo bdi = {};
		int offset = 0;
		for (UINT32 i = 0; BurnDrvGetDIPInfo(&bdi, i) == 0; i++)
			if (bdi.nFlags == 0xF0)
			{
				offset = bdi.nInput;
				break;
			}
		for (UINT32 i = 0; BurnDrvGetDIPInfo(&bdi, i) == 0; i++)
			if (bdi.nFlags == 0xFF && size_t(bdi.nInput + offset) < want.size())
			{
				UINT8& w = want[size_t(bdi.nInput + offset)];
				w = UINT8((w & ~bdi.nMask) | (bdi.nSetting & bdi.nMask));
			}
		// the driver's own start (BurnDrvInit) sees them: a probe at the first ROM it loads
		static std::vector<UINT8*>* s_vals;
		static std::vector<UINT8>* s_want;
		static int s_seen = -1;
		s_vals = &vals;
		s_want = &want;
		s_seen = -1;
		std::string error;
		struct Probe
		{
			static void Check()
			{
				if (s_seen >= 0)
					return;
				s_seen = 1;
				for (size_t i = 0; i < s_vals->size(); i++)
					if ((*s_vals)[i] && *(*s_vals)[i] != (*s_want)[i])
						s_seen = 0;
			}
		};
		static INT32 (*s_load)(UINT8*, INT32*, INT32) = nullptr;
		s_load = BurnExtLoadRom; // fe_burn's loader: the probe runs first
		BurnExtLoadRom = [](UINT8* d, INT32* n, INT32 i) -> INT32 {
			Probe::Check();
			return s_load(d, n, i);
		};
		const bool loaded = burn::Load(drv, find, &error);
		BurnExtLoadRom = s_load;
		if (!loaded)
			return 3;
		int ndips = 0;
		for (UINT8* v : vals)
			ndips += v ? 1 : 0;
		printf("dips at start: %s (%d DIP input(s))\n", s_seen == 1 ? "defaults" : s_seen == 0 ? "NOT SET" : "no ROM loaded", ndips);
		burn::Unload();
		burn::Exit();
		return s_seen == 1 ? 0 : 6;
	}
	if (cmd == "bench" && argc > 4)
	{
		const std::string dir = argv[2];
		const int drv = burn::FindDriver(argv[3]);
		const long frames = atol(argv[4]);
		auto find = [&](const std::string& set) {
			const std::string p = dir + "/" + set + ".zip";
			struct stat st = {};
			return stat(p.c_str(), &st) == 0 ? p : std::string();
		};
		std::string error;
		if (drv < 0 || !burn::Load(drv, find, &error))
			return 3;
		auto now = [] {
			timespec ts;
			clock_gettime(CLOCK_MONOTONIC, &ts);
			return ts.tv_sec + ts.tv_nsec / 1e9;
		};
		double t0 = now();
		for (long f = 0; f < frames; f++)
			burn::RunFrame(InputFor(uint64_t(f)), true);
		const double frame_ms = (now() - t0) * 1000.0 / double(frames);
		std::vector<uint8_t> st;
		t0 = now();
		const int snaps = 10;
		for (int i = 0; i < snaps; i++)
			burn::StateToMemory(&st);
		const double snap_ms = (now() - t0) * 1000.0 / snaps;
		const unsigned raw_kb = st.size() >= 12
			? unsigned((uint32_t(st[8]) | uint32_t(st[9]) << 8 | uint32_t(st[10]) << 16 | uint32_t(st[11]) << 24) >> 10)
			: 0u;
		printf("frame %.2f ms, save state %.2f ms, %zu KB compressed (%u KB raw)\n", frame_ms, snap_ms, st.size() >> 10,
			raw_kb);
		burn::Unload();
		burn::Exit();
		return 0;
	}
	if (cmd == "cheats" && argc > 3)
	{
		const std::string dir = argv[2];
		const int drv = burn::FindDriver(argv[3]);
		auto find = [&](const std::string& set) {
			const std::string p = dir + "/" + set + ".zip";
			struct stat st = {};
			return stat(p.c_str(), &st) == 0 ? p : std::string();
		};
		std::string error;
		if (drv < 0 || !burn::Load(drv, find, &error))
			return 3;
		const char* tmp = getenv("TMPDIR");
		const std::string mark = std::string(tmp && *tmp ? tmp : "/tmp") + "/fbneo-headless/" + argv[3] + ".cheats-reading";
		struct stat ms = {};
		if (stat(mark.c_str(), &ms) == 0)
			printf("mark kept\n");
		std::vector<uint32_t> peeks;
		bool off = false;
		for (int i = 4; i < argc; i++)
		{
			const std::string a = argv[i];
			if (a == "--off")
			{
				off = true;
				continue;
			}
			if (a == "--peek" && i + 1 < argc)
			{
				peeks.push_back(uint32_t(strtoul(argv[++i], nullptr, 16)));
				continue;
			}
			const size_t eq = a.find('=');
			if (eq == std::string::npos)
				return 2;
			const int n = atoi(a.substr(0, eq).c_str()), o = atoi(a.substr(eq + 1).c_str());
			printf("set %d %d %s\n", n, o, burn::SetCheat(n, o) ? "ok" : "FAILED");
		}
		for (int f = 0; f < 10; f++)
			burn::RunFrame(burn::Input(), false);
		if (off)
			burn::CheatsOff();
		int n = 0;
		for (const burn::Cheat& c : burn::Cheats())
		{
			std::string opts;
			for (const std::string& o : c.options)
				opts += (opts.empty() ? "" : ",") + o;
			printf("cheat %d %s | %s | %s\n", n++, c.name.c_str(), c.options.empty() ? "-" : c.options[size_t(c.current)].c_str(),
				opts.c_str());
		}
		for (uint32_t a : peeks)
			printf("peek %04x %02x\n", a, ReadValueAtHardwareAddress(a, 1, 1));
		if (burn::CheatsBlocked())
			printf("cheat files not read\n");
		if (burn::CheatsUsed())
			printf("cheats used\n");
		burn::Unload();
		return 0;
	}
	if (cmd == "dips" && argc > 3)
	{
		const std::string dir = argv[2];
		const int drv = burn::FindDriver(argv[3]);
		auto find = [&](const std::string& set) {
			const std::string p = dir + "/" + set + ".zip";
			struct stat st = {};
			return stat(p.c_str(), &st) == 0 ? p : std::string();
		};
		std::string error;
		if (drv < 0 || !burn::Load(drv, find, &error))
			return 3;
		const std::string path = scratch + "/" + argv[3] + ".dip";
		std::vector<int> want;
		int changed = 0, repeated = 0;
		std::vector<burn::DipGroup> dips = burn::Dips();
		for (size_t i = 0; i < dips.size(); i++)
		{
			bool again = false;
			for (size_t j = 0; j < i && !again; j++)
				again = dips[j].name == dips[i].name;
			repeated += again ? 1 : 0;
			// a group whose name came before keeps its default: the first one's setting mustn't spill onto it
			if (!again && dips[i].options.size() > 1)
			{
				burn::SetDip(int(i), (dips[i].def + 1) % int(dips[i].options.size()));
				changed++;
			}
		}
		for (const burn::DipGroup& d : burn::Dips())
			want.push_back(d.current);
		const bool saved = burn::SaveDips(path);
		burn::Unload();
		if (!burn::Load(drv, find, &error))
			return 3;
		bool same = burn::LoadDips(path);
		dips = burn::Dips();
		for (size_t i = 0; i < dips.size() && i < want.size(); i++)
			if (dips[i].current != want[i])
			{
				printf("group %zu (%s): %d, saved %d\n", i, dips[i].name.c_str(), dips[i].current, want[i]);
				same = false;
			}
		printf("dips %zu group(s), %d repeated name(s), %d changed, saved %s, read back: %s\n", dips.size(), repeated, changed,
			saved ? "ok" : "FAILED", same && saved && dips.size() == want.size() ? "same" : "DIFFERENT");
		burn::Unload();
		burn::Exit();
		return same && saved ? 0 : 6;
	}
	if (cmd == "run" && argc > 4)
	{
		const std::string dir = argv[2];
		const int drv = burn::FindDriver(argv[3]);
		const long frames = atol(argv[4]);
		const char* ppm = argc > 5 && argv[5][0] != '-' ? argv[5] : nullptr;
		bool state = false, dips = false, drive = false, show_inputs = false;
		const char* wav = nullptr;
		const char* shots = nullptr;
		long shot_every = 0;
		for (int i = 5; i < argc; i++)
		{
			const std::string a = argv[i];
			state = state || a == "--state";
			dips = dips || a == "--dips";
			drive = drive || a == "--drive";
			show_inputs = show_inputs || a == "--inputs";
			if (a == "--wav" && i + 1 < argc)
				wav = argv[++i];
			if (a == "--shots" && i + 2 < argc)
			{
				shots = argv[++i];
				shot_every = atol(argv[++i]);
			}
		}
		struct Hold
		{
			burn::Input in;
			long from, until;
		};
		std::vector<Hold> holds;
		for (int i = 5; i + 1 < argc; i++)
			if (std::string(argv[i]) == "--input")
			{
				Hold h;
				if (!ParseInput(argv[i + 1], &h.in))
				{
					fprintf(stderr, "bad --input %s\n", argv[i + 1]);
					return 2;
				}
				h.from = g_hold_from;
				h.until = g_hold_until;
				holds.push_back(h);
			}
		auto input = [&](long f) {
			if (!holds.empty())
			{
				for (const Hold& h : holds) // the first one in its frames (they should not overlap)
					if (f >= h.from && (h.until < 0 || f < h.until))
						return h.in;
				return burn::Input();
			}
			return drive ? DriveInputFor(uint64_t(f)) : InputFor(uint64_t(f));
		};
		std::vector<int16_t> pcm;
		if (drv < 0)
		{
			fprintf(stderr, "no driver %s\n", argv[3]);
			return 1;
		}
		std::string error;
		auto find = [&](const std::string& set) {
			const std::string p = dir + "/" + set + ".zip";
			struct stat st = {};
			return stat(p.c_str(), &st) == 0 ? p : std::string();
		};
		if (!burn::Load(drv, find, &error))
		{
			printf("LOAD FAILED: %s\n", error.c_str());
			return 3;
		}
		if (dips)
			for (const burn::DipGroup& d : burn::Dips())
			{
				printf("dip\t%s\t%d/%zu\t", d.name.c_str(), d.current, d.options.size());
				for (size_t o = 0; o < d.options.size(); o++)
					printf("%s%s%s", o ? " | " : "", int(o) == d.def ? "*" : "", d.options[o].c_str());
				printf("\n");
			}
		double sum2 = 0;
		long samples = 0;
		std::vector<uint8_t> saved;
		uint64_t check_hash = 0, replay_hash = 0;
		const long half = frames / 2;
		for (long f = 0; f < frames; f++)
		{
			if (state && f == half && !burn::StateToMemory(&saved))
			{
				printf("STATE SAVE FAILED\n");
				return 4;
			}
			burn::RunFrame(input(f), true);
			int n = 0;
			const int16_t* s = burn::Sound(&n);
			for (int i = 0; i < n * 2; i++)
				sum2 += double(s[i]) * s[i];
			samples += n;
			if (wav)
				pcm.insert(pcm.end(), s, s + n * 2);
			if (shots && shot_every > 0 && (f + 1) % shot_every == 0)
			{
				int sw = 0, sh = 0;
				const uint32_t* spx = burn::Picture(&sw, &sh);
				if (spx && !WritePpm((std::string(shots) + std::to_string(f + 1) + ".ppm").c_str(), spx, sw, sh))
					return 5;
			}
		}
		if (wav && !WriteWav(wav, pcm))
			return 5;
		int w = 0, h = 0;
		const uint32_t* px = burn::Picture(&w, &h);
		const uint64_t hash = px ? Hash(px, size_t(w) * h) : 0;
		check_hash = hash;
		if (state)
		{
			if (!burn::StateFromMemory(saved))
			{
				printf("STATE LOAD FAILED\n");
				return 4;
			}
			for (long f = half; f < frames; f++)
				burn::RunFrame(input(f), true);
			px = burn::Picture(&w, &h);
			replay_hash = px ? Hash(px, size_t(w) * h) : 0;
		}
		printf("picture %dx%d hash %016" PRIx64 " fps %.2f aspect %.4f buttons %d sound %ld frames rms %.1f\n", w, h, hash,
			burn::Fps(), burn::Aspect(), burn::ButtonCount(), samples, samples ? std::sqrt(sum2 / (samples * 2.0)) : 0.0);
		if (state)
			printf("state replay %s (%016" PRIx64 ")\n", replay_hash == check_hash ? "same" : "DIFFERENT", replay_hash);
		if (show_inputs) // (2.3) the analog inputs' values the last frame gave the driver
			for (UINT32 i = 0; i < 1024; i++)
			{
				struct BurnInputInfo bii = {};
				if (BurnDrvGetInputInfo(&bii, i) != 0)
					break;
				if ((bii.nType & BIT_GROUP_ANALOG) && bii.pShortVal)
					printf("input\t%s\t%s\t%04x\n", bii.szName ? bii.szName : "", bii.szInfo ? bii.szInfo : "",
						unsigned(*bii.pShortVal) & 0xffff);
			}
		if (ppm && px && !WritePpm(ppm, px, w, h))
			return 5;
		burn::Unload();
		burn::Exit();
		return 0;
	}
	fprintf(stderr, "unknown command\n");
	return 2;
}
