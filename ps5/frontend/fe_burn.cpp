// FBNeo PS5: FBNeo's core behind a small API (fe_burn.h).
//
// What it does for the core is what FBNeo's frontends do (src/burner: bzip.cpp for the ROMs, gami.cpp and
// inpdipsw.cpp for the inputs and DIP switches, state.cpp for the saves), written again for this port.
//
// SPDX-License-Identifier: MIT

#include "fe_burn.h"
#include "fe_7z.h"

#include "burnint.h"
#include "burn_hdd.h"
#include "burn_parallel.h"
#include "unzip.h"
#include "version.h"

extern int bDrvOkay; // core/burn_frontend.cpp (cheat.cpp reads it)

#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <memory>
#include <mutex>
#include <new>
#include <thread>

namespace
{
std::string Lower(std::string s)
{
	for (char& c : s)
		c = char(tolower(uint8_t(c)));
	return s;
}

// ---- the ROM-set archives of the game being started (.zip, or .7z) ------------------------------------------------
struct ZipEntry
{
	std::string name; // as in the archive
	std::string lower; // without any folder part, lower case
	uint32_t crc = 0, size = 0;
	size_t index = 0; // a .7z's entry number
};
struct Zip
{
	std::string set, path;
	unzFile uf = nullptr;
	std::unique_ptr<fe::sevenzip::Archive> sz; // a .7z
	std::vector<ZipEntry> entries;
	std::string File() const { return path.substr(path.find_last_of('/') + 1); } // "sf2ce.zip"
};
struct RomLoc
{
	int zip = -1, entry = -1;
};

// One input of the driver (BurnDrvGetInputInfo) and what the pad gives it.
enum class Kind
{
	None, Up, Down, Left, Right, Button, Coin, Start, AxisX, AxisY, AxisZ, Up2, Down2, Left2, Right2,
	Service, Test, Reset, Tilt, Dip
};
struct In
{
	uint8_t type = 0; // BIT_*
	uint8_t* val = nullptr;
	uint16_t* sval = nullptr;
	Kind kind = Kind::None;
	int player = 0; // 0..3
	int button = 0; // 0..7 for Kind::Button
	std::string name, info;
};

struct DipOption
{
	int index; // in BurnDrvGetDIPInfo
	std::string name;
};
struct DipGroupInt
{
	std::string name;
	std::vector<DipOption> options;
	int def = 0;
};

struct G
{
	bool inited = false, loaded = false;
	burn::Paths paths;
	burn::Driver cur;
	void (*log)(const char*) = nullptr;
	std::vector<Zip> zips;
	std::vector<RomLoc> roms;
	std::vector<std::string> rom_hash;
	bool netplay = false;
	// why a .7z's ROM could not be read while the driver started (an English sentence, "" if none): Load says it
	std::string sevenz_why;
	// while the driver starts: the ROMs read once, and for each archive how many of its ROMs are still to be read
	std::vector<bool> rom_read;
	std::vector<int> zip_left;

	// video: what the driver draws (pBurnDraw, nBurnBpp bytes a pixel), and the picture turned the right way up
	int bpp = 4;
	std::vector<uint8_t> draw;
	int draw_w = 0, draw_h = 0;
	std::vector<uint32_t> pic;
	int pic_w = 0, pic_h = 0;
	bool drawing = false; // inside a frame that is drawn (pBurnDraw set)
	int tate = 0; // 2.5 (fbneo-ps5#7): the TATE setting (SetTate)

	// sound: 48 kHz stereo, a frame of it
	std::vector<int16_t> snd;
	int snd_frames = 0;

	// inputs and DIP switches (dip_value: what each DIP input holds, written before every frame)
	std::vector<In> inputs;
	std::vector<uint8_t> dip_value;
	int dip_offset = 0;
	std::vector<DipGroupInt> dips;
	int buttons = 0;
	bool analog = false;
	// 2.3: the driver's analog buttons take a trigger's pressure (Sega Model 2's pedals only; every other game's
	// analog button inputs get the digital values they had in 2.2, wherever the layout puts them)
	bool pressure = false;
	int reset_frames = 0;
	// what each player's inputs got while the game ran (InputReport): bit Kind of the digital ones that were on,
	// and the fire buttons
	uint32_t seen[burn::kMaxPlayers] = {};
	uint32_t seen_fire[burn::kMaxPlayers] = {};

	// the NVRAM areas as last written (or read)
	std::vector<uint8_t> nvram_last;
	// the screen's texts in the interface's language (SetTranslate)
	const char* (*tr)(const char*) = nullptr;

	// 2.2, hard disks: the archives' finder while the driver starts (the image is looked for beside them), the other ROM
	// folders, the last lookup, and what happened to the saved disk changes at the last start
	const burn::ZipFinder* loading_find = nullptr;
	std::function<std::vector<std::string>()> rom_folders;
	fe::hdd::Lookup last_lookup;
	std::vector<burn::DiskReport> disks;
};
G g;

// printf into a std::string, from a format translated by SetTranslate's function (the error texts on the screen)
std::string TrFmt(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
std::string TrFmt(const char* fmt, ...)
{
	const char* f = g.tr ? g.tr(fmt) : fmt;
	char buf[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), f, ap);
	va_end(ap);
	return buf;
}

void Log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void Log(const char* fmt, ...)
{
	char buf[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	size_t n = strlen(buf);
	while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
		buf[--n] = 0;
	if (!n)
		return;
	if (g.log)
		g.log(buf);
	else
		fprintf(stderr, "%s\n", buf);
}

// ---- the core's callbacks -----------------------------------------------------------------------------------
INT32 __cdecl CoreLog(INT32 status, TCHAR* fmt, ...)
{
	char buf[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	// the core's messages are many and short (one per ROM, per chip): only the important ones, errors and warnings
	if (status == PRINT_NORMAL || status == PRINT_UI)
		return 0;
	Log("[core] %s", buf);
	return 0;
}

UINT32 __cdecl HighCol32(INT32 r, INT32 g_, INT32 b, INT32)
{
	return 0xff000000u | (UINT32(r & 0xff) << 16) | (UINT32(g_ & 0xff) << 8) | UINT32(b & 0xff);
}

UINT32 __cdecl HighCol16(INT32 r, INT32 g_, INT32 b, INT32)
{
	return (UINT32(r & 0xf8) << 8) | (UINT32(g_ & 0xfc) << 3) | UINT32((b & 0xf8) >> 3);
}

// The driver tables are read by setting nBurnDrvActive (the core's way): the shelf's background ROM check (fe_games.cpp)
// does it on its own thread, so every function that moves nBurnDrvActive while no game runs holds this lock.
std::recursive_mutex g_drv_mu;

// ---- 7z ---------------------------------------------------------------------------------------------------------
// .7z sets are read with FBNeo's own LZMA SDK (src/dep/libs/lib7z) through fe_7z.cpp (NES FCEUmm PS5's reader), not
// with FBNeo's src/burner/un7z.cpp: its _7z_file_decompress copies the length the caller asks for out of the decoded
// block without checking it against the file's size (a driver's ROM longer than the file in the archive reads past
// the block), allocates whatever block or PPMd model an archive asks for, keeps the decoded blocks of the last 8
// archives after they are closed, and its reads ignore a failed seek or a short read (a share that drops mid-read).
// fe_7z.cpp has a memory budget (fe::sevenzip::kMaxBlock), checks each read, and keeps one decoded block per archive,
// only while the driver starts.

// What went wrong with a .7z, for the player (English; the screen translates it).
const char* SevenZipWhy(fe::sevenzip::Status st)
{
	switch (st)
	{
		case fe::sevenzip::Status::Unsupported:
			return "It is packed with a method FBNeo PS5 can't unpack (LZMA, LZMA2 and PPMd work), or its names are encrypted.";
		case fe::sevenzip::Status::Encrypted: return "The archive is encrypted.";
		case fe::sevenzip::Status::TooBig:
			return "The solid block it is packed in is too big (512 MiB at most): pack the set as a .zip, or as a .7z with smaller solid blocks.";
		case fe::sevenzip::Status::ReadError: return "The file could not be read.";
		case fe::sevenzip::Status::NoMemory: return "There is not enough memory to unpack it.";
		default: return "The archive is damaged, or it is not a 7z archive.";
	}
}

bool Is7z(const std::string& path)
{
	return path.size() > 3 && strcasecmp(path.c_str() + path.size() - 3, ".7z") == 0;
}

// Reads up to `cap` bytes of entry e of archive z into dest (straight in from a zip: no copy of the file, and a zip that
// claims a huge size can't make it allocate anything; from a .7z, out of its decoded block). *got: the bytes read.
bool ReadEntry(std::vector<Zip>& zips, int z, int e, uint8_t* dest, size_t cap, size_t* got)
{
	*got = 0;
	Zip& zip = zips[size_t(z)];
	const ZipEntry& en = zip.entries[size_t(e)];
	if (zip.sz)
	{
		// Each archive keeps the block it decoded last (a driver asks for its ROMs in its own order, a clone's and its
		// parent's in turn: each block is then decoded once), until the ROMs the driver needs from it are all read
		// (LoadRom) or the driver has started (Load). The blocks kept by the set's archives together stay within
		// kMaxBlock: a block that would go over it makes the others let go of theirs first (decoded again if needed).
		if (!zip.sz->Kept(en.index))
		{
			uint64_t others = 0;
			for (const Zip& o : zips)
				if (&o != &zip && o.sz)
					others += o.sz->KeptBytes();
			if (others && others + zip.sz->BlockBytes(en.index) > fe::sevenzip::kMaxBlock)
				for (Zip& o : zips)
					if (&o != &zip && o.sz)
						o.sz->Release();
		}
		const fe::sevenzip::Status st = zip.sz->ExtractTo(en.index, dest, std::min(size_t(en.size), cap), got);
		if (st != fe::sevenzip::Status::Ok)
		{
			Log("[burn] %s: can't unpack %s (%s)", zip.path.c_str(), en.name.c_str(), fe::sevenzip::StatusName(st));
			if (g.sevenz_why.empty())
				g.sevenz_why = TrFmt("FBNeo PS5 could not unpack %s.", zip.File().c_str()) + " " + (g.tr ? g.tr(SevenZipWhy(st)) : SevenZipWhy(st));
			return false;
		}
		return true;
	}
	if (unzLocateFile(zip.uf, en.name.c_str(), 1) != UNZ_OK || unzOpenCurrentFile(zip.uf) != UNZ_OK)
	{
		Log("[burn] %s: can't open %s in it (a damaged zip?)", zip.path.c_str(), en.name.c_str());
		return false;
	}
	const size_t want = std::min(size_t(en.size), cap);
	bool ok = true;
	while (ok && *got < want)
	{
		const unsigned chunk = unsigned(std::min(want - *got, size_t(1) << 30));
		const int n = unzReadCurrentFile(zip.uf, dest + *got, chunk);
		ok = n > 0;
		if (ok)
			*got += size_t(n);
	}
	// the zip checks the CRC when the whole file was read: a damaged ROM shows up here
	const int rc = unzCloseCurrentFile(zip.uf);
	ok = ok && (rc == UNZ_OK || (rc == UNZ_CRCERROR && want < en.size));
	if (!ok)
		Log("[burn] %s: can't read %s (a damaged zip? %zu of %zu bytes, %d)", zip.path.c_str(), en.name.c_str(), *got,
			want, rc);
	return ok;
}

// The core asks for ROM i of the driver (load.cpp): Dest has room for the ROM's length (BurnDrvGetRomInfo).
INT32 __cdecl LoadRom(UINT8* dest, INT32* wrote, INT32 i)
{
	if (wrote)
		*wrote = 0;
	struct BurnRomInfo ri = {};
	if (i < 0 || size_t(i) >= g.roms.size() || BurnDrvGetRomInfo(&ri, i) != 0)
		return 1;
	const RomLoc loc = g.roms[size_t(i)];
	if (loc.zip < 0)
	{
		char* name = nullptr;
		BurnDrvGetRomName(&name, i, 0);
		Log("[burn] ROM %d (%s) asked for, but it is not in the zips", i, name ? name : "?");
		return 1;
	}
	size_t n = 0;
	if (!ReadEntry(g.zips, loc.zip, loc.entry, dest, size_t(ri.nLen), &n))
		return 1;
	if (size_t(i) >= g.rom_hash.size()) g.rom_hash.resize(size_t(i) + 1);
	char identity[64];
	snprintf(identity, sizeof(identity), "%d:%zu:%08lx", i, n, (unsigned long)crc32(0, dest, uInt(n)));
	g.rom_hash[size_t(i)] = identity;
	// a .7z whose essential ROMs have all been read once lets go of its block (an optional one a driver may never ask
	// for is not waited for: Load lets go of every block once the driver has started)
	if (size_t(i) < g.rom_read.size() && !g.rom_read[size_t(i)])
	{
		g.rom_read[size_t(i)] = true;
		Zip& z = g.zips[size_t(loc.zip)];
		if (z.sz && --g.zip_left[size_t(loc.zip)] == 0 && z.sz->KeptBytes())
		{
			Log("[burn] %s: every ROM read from it, its block (%zu KiB) let go", z.File().c_str(), z.sz->KeptBytes() >> 10);
			z.sz->Release();
		}
	}
	if (wrote)
		*wrote = INT32(n);
	return 0;
}

void CloseArchives(std::vector<Zip>& zips)
{
	for (Zip& z : zips)
		if (z.uf)
			unzClose(z.uf);
	zips.clear(); // a .7z closes with its object
}

void CloseZips()
{
	CloseArchives(g.zips);
	g.roms.clear();
}

// minizip's reads with a cancel flag (CheckRoms on NetCheck's thread): once it is set every read comes back short, so
// a directory being read from a share that hangs stops at its next read instead of holding the thread. The other
// functions are minizip's own stdio ones (they ignore the opaque pointer).
zlib_filefunc64_def BaseFileFuncs()
{
	zlib_filefunc64_def ff;
	fill_fopen64_filefunc(&ff);
	return ff;
}

uLong ZCALLBACK CancelRead(voidpf opaque, voidpf stream, void* buf, uLong size)
{
	static const zlib_filefunc64_def base = BaseFileFuncs();
	const std::atomic<bool>* cancel = static_cast<const std::atomic<bool>*>(opaque);
	if (cancel && cancel->load())
		return 0;
	return base.zread_file(base.opaque, stream, buf, size);
}

// Opens a set's .zip or .7z and lists what is in it. *why: a .7z's problem for the player ("" for none); *read_error:
// it could not be read whole (not a fault of the file's: a share that dropped, a cancel). A zip's directory must be read
// to its end: a walk that stops on an I/O error is a read error, not a zip with fewer files.
bool OpenZip(Zip* z, std::string* why, bool* read_error, const std::atomic<bool>* cancel = nullptr)
{
	if (cancel && cancel->load())
	{
		*read_error = true;
		return false;
	}
	if (Is7z(z->path))
	{
		z->sz.reset(new fe::sevenzip::Archive);
		const fe::sevenzip::Status st = z->sz->Open(z->path, cancel);
		if (st != fe::sevenzip::Status::Ok)
		{
			Log("[burn] can't open %s (%s)", z->path.c_str(), fe::sevenzip::StatusName(st));
			*why = SevenZipWhy(st);
			*read_error = st == fe::sevenzip::Status::ReadError || st == fe::sevenzip::Status::NotFound;
			z->sz.reset();
			return false;
		}
		const std::vector<fe::sevenzip::Entry>& list = z->sz->Entries();
		for (size_t i = 0; i < list.size(); i++)
		{
			const fe::sevenzip::Entry& en = list[i];
			if (en.is_dir || en.size > 0xffffffffu)
				continue;
			ZipEntry e;
			e.name = en.name;
			const size_t slash = en.name.find_last_of("/\\");
			e.lower = Lower(slash == std::string::npos ? en.name : en.name.substr(slash + 1));
			e.crc = en.has_crc ? en.crc : 0;
			e.size = uint32_t(en.size);
			e.index = i;
			if (!e.lower.empty())
				z->entries.push_back(e);
		}
		return true;
	}
	if (cancel)
	{
		zlib_filefunc64_def ff = BaseFileFuncs();
		ff.zread_file = CancelRead;
		ff.opaque = const_cast<std::atomic<bool>*>(cancel);
		z->uf = unzOpen2_64(z->path.c_str(), &ff);
	}
	else
		z->uf = unzOpen(z->path.c_str());
	if (!z->uf)
	{
		Log("[burn] can't open %s as a zip", z->path.c_str());
		*read_error = true; // or not a zip at all: the same answer
		return false;
	}
	int rc = unzGoToFirstFile(z->uf);
	for (; rc == UNZ_OK; rc = unzGoToNextFile(z->uf))
	{
		unz_file_info info = {};
		char name[512] = "";
		if (unzGetCurrentFileInfo(z->uf, &info, name, sizeof(name) - 1, nullptr, 0, nullptr, 0) != UNZ_OK)
		{
			rc = UNZ_ERRNO;
			break;
		}
		name[sizeof(name) - 1] = 0;
		ZipEntry e;
		e.name = name;
		const char* base = strrchr(name, '/');
		e.lower = Lower(base ? base + 1 : name);
		e.crc = uint32_t(info.crc);
		e.size = uint32_t(info.uncompressed_size);
		if (!e.lower.empty())
			z->entries.push_back(e);
	}
	if (rc != UNZ_END_OF_LIST_OF_FILE)
	{
		Log("[burn] %s: its directory could not be read to the end (%d, %zu file(s) listed)", z->path.c_str(), rc,
			z->entries.size());
		unzClose(z->uf);
		z->uf = nullptr;
		z->entries.clear();
		*read_error = true;
		return false;
	}
	return true;
}

// The directories of the archives CheckRoms read last (by path, size and time): a clone kept in its parent's archive is
// checked against that archive's directory without reading it again -- dozens of clones for one parent, and on a share
// each new read of an archive's directory is a block fetched over the network. At most kDirCache, the oldest out first.
struct DirCacheEntry
{
	std::string path;
	long long size = 0, mtime = 0;
	std::vector<ZipEntry> entries;
};
constexpr size_t kDirCache = 64;
std::mutex g_dir_mu;
std::vector<DirCacheEntry> g_dirs; // the newest last

// The archive's directory only (no handle kept): from the cache while the file is unchanged, else read and kept.
bool ListZip(Zip* z, const struct stat& st, std::string* why, bool* read_error, const std::atomic<bool>* cancel)
{
	{
		std::lock_guard<std::mutex> lk(g_dir_mu);
		for (size_t i = 0; i < g_dirs.size(); i++)
			if (g_dirs[i].path == z->path && g_dirs[i].size == (long long)st.st_size && g_dirs[i].mtime == (long long)st.st_mtime)
			{
				z->entries = g_dirs[i].entries;
				DirCacheEntry e = std::move(g_dirs[i]);
				g_dirs.erase(g_dirs.begin() + long(i));
				g_dirs.push_back(std::move(e));
				return true;
			}
	}
	if (!OpenZip(z, why, read_error, cancel))
		return false; // (nothing kept: an archive that couldn't be read is read again next time)
	if (z->uf)
		unzClose(z->uf);
	z->uf = nullptr;
	z->sz.reset();
	std::lock_guard<std::mutex> lk(g_dir_mu);
	if (g_dirs.size() >= kDirCache)
		g_dirs.erase(g_dirs.begin());
	g_dirs.push_back(DirCacheEntry{z->path, (long long)st.st_size, (long long)st.st_mtime, z->entries});
	return true;
}

// What a driver needs, read from the core's tables (under g_drv_mu): the sets it loads from, in the core's order (the
// set, then its BIOS/board set, then its parents: BurnDrvGetZipName), and each ROM's type, length, CRC and names.
struct RomWant
{
	UINT32 type = 0, len = 0, crc = 0;
	std::vector<std::string> names; // its name, then the other names it is known by
};
struct DriverWant
{
	std::vector<std::string> sets;
	std::vector<RomWant> roms;
};

DriverWant Wants() // nBurnDrvActive set by the caller
{
	DriverWant w;
	for (UINT32 j = 0; j < 8; j++)
	{
		char* name = nullptr;
		if (BurnDrvGetZipName(&name, j) != 0 || !name || !*name)
			break;
		w.sets.push_back(name);
	}
	for (UINT32 i = 0; i < 1024; i++)
	{
		struct BurnRomInfo ri = {};
		if (BurnDrvGetRomInfo(&ri, i) != 0)
			break;
		RomWant r;
		r.type = ri.nType;
		r.len = ri.nLen;
		r.crc = ri.nCrc;
		for (INT32 aka = 0; aka < 16; aka++)
		{
			char* name = nullptr;
			if (BurnDrvGetRomName(&name, i, aka) != 0 || !name || !*name)
				break;
			r.names.push_back(name);
		}
		w.roms.push_back(r);
	}
	return w;
}

// The driver's archives, found by `find` and opened (the core's tables aren't touched: no lock needed). list_only: their
// directories only, no handle kept (CheckRoms), through the directory cache; each archive's size and date go into
// check->stamps (the caller compares them with what it expected).
std::vector<Zip> OpenArchives(const DriverWant& w, const burn::ZipFinder& find, burn::RomCheck* check, bool list_only = false,
	const std::atomic<bool>* cancel = nullptr)
{
	std::vector<Zip> zips;
	for (const std::string& set : w.sets)
	{
		Zip z;
		z.set = set;
		check->sets.push_back(z.set);
		z.path = find(z.set);
		if (z.path.empty())
		{
			check->stamps.push_back({set, ":-"});
			continue;
		}
		std::string why;
		bool read_error = false;
		struct stat st = {};
		bool ok = false;
		if (list_only && stat(z.path.c_str(), &st) != 0)
		{
			read_error = true; // found by the scan, gone now (a share that dropped)
			check->stamps.push_back({set, "?"});
		}
		else
		{
			if (list_only)
				check->stamps.push_back({set, std::string(Is7z(z.path) ? ".7z:" : ":") + std::to_string((long long)st.st_size) +
					":" + std::to_string((long long)st.st_mtime)});
			ok = list_only ? ListZip(&z, st, &why, &read_error, cancel) : OpenZip(&z, &why, &read_error);
		}
		if (!ok)
		{
			check->unreadable.push_back(z.File());
			if (read_error)
				check->read_error = true;
			if (check->why.empty() && !why.empty())
				check->why = why;
			continue;
		}
		check->files.push_back(z.File());
		zips.push_back(std::move(z));
	}
	return zips;
}

// Where each ROM of the driver is: by CRC (any name), then by any of its names (CRC differs: used anyway).
std::vector<RomLoc> FindRoms(const DriverWant& w, const std::vector<Zip>& zips, burn::RomCheck* check)
{
	check->missing.clear();
	check->bad_crc.clear();
	check->optional = check->optional_found = 0;
	std::vector<RomLoc> roms;
	for (const RomWant& ri : w.roms)
	{
		RomLoc loc;
		if (ri.type != 0 && ri.len != 0)
		{
			if (ri.crc != 0)
				for (size_t z = 0; z < zips.size() && loc.zip < 0; z++)
					for (size_t e = 0; e < zips[z].entries.size(); e++)
						if (zips[z].entries[e].crc == ri.crc)
						{
							loc = RomLoc{int(z), int(e)};
							break;
						}
			for (size_t aka = 0; aka < ri.names.size() && loc.zip < 0; aka++)
			{
				const std::string want = Lower(ri.names[aka]);
				for (size_t z = 0; z < zips.size() && loc.zip < 0; z++)
					for (size_t e = 0; e < zips[z].entries.size(); e++)
						if (zips[z].entries[e].lower == want)
						{
							loc = RomLoc{int(z), int(e)};
							if (!(ri.type & BRF_NODUMP) && ri.crc != 0)
								check->bad_crc.push_back(zips[z].File() + ": " + ri.names[aka]);
							break;
						}
			}
			const bool needed = !(ri.type & (BRF_OPT | BRF_NODUMP));
			if (loc.zip < 0 && needed)
				check->missing.push_back(ri.names.empty() ? std::string("?") : ri.names[0]);
			if (ri.type & BRF_OPT)
			{
				check->optional++;
				check->optional_found += loc.zip >= 0 ? 1 : 0;
			}
		}
		roms.push_back(loc);
	}
	check->ok = check->missing.empty();
	return roms;
}

// ---- inputs --------------------------------------------------------------------------------------------------
Kind KindOf(const std::string& info, int* player, int* button)
{
	*player = 0;
	*button = 0;
	std::string s = info;
	if (s.size() > 3 && s[0] == 'p' && s[1] >= '1' && s[1] <= '4' && s[2] == ' ')
	{
		*player = s[1] - '1';
		s = s.substr(3);
	}
	else if (s.compare(0, 6, "mouse ") == 0)
		s = s.substr(6);
	if (s == "up" || s == "up_alt") return Kind::Up;
	if (s == "down" || s == "down_alt") return Kind::Down;
	if (s == "left") return Kind::Left;
	if (s == "right") return Kind::Right;
	if (s == "up 2") return Kind::Up2;
	if (s == "down 2") return Kind::Down2;
	if (s == "left 2") return Kind::Left2;
	if (s == "right 2") return Kind::Right2;
	if (s == "coin" || s == "coin 2") return Kind::Coin;
	if (s == "start") return Kind::Start;
	if (s.compare(0, 5, "fire ") == 0)
	{
		const int n = atoi(s.c_str() + 5);
		if (n >= 1 && n <= burn::kButtons)
		{
			*button = n - 1;
			return Kind::Button;
		}
		return Kind::None;
	}
	if (s.compare(0, 7, "button ") == 0) // "mouse button 1"
	{
		const int n = atoi(s.c_str() + 7);
		if (n >= 1 && n <= burn::kButtons)
		{
			*button = n - 1;
			return Kind::Button;
		}
		return Kind::None;
	}
	if (s == "x-axis") return Kind::AxisX;
	if (s == "y-axis") return Kind::AxisY;
	if (s == "z-axis") return Kind::AxisZ;
	if (s == "service" || s == "service1" || s == "service 1") return Kind::Service;
	if (s == "diag" || s == "test") return Kind::Test;
	if (s == "reset") return Kind::Reset;
	if (s == "tilt") return Kind::Tilt;
	return Kind::None;
}

void ScanInputs()
{
	g.inputs.clear();
	g.buttons = 0;
	g.analog = false;
	// Sega Model 2: Daytona USA's pedals
	g.pressure = (BurnDrvGetHardwareCode() & HARDWARE_PUBLIC_MASK) == HARDWARE_SEGA_MODEL2;
	for (int p = 0; p < burn::kMaxPlayers; p++)
		g.seen[p] = g.seen_fire[p] = 0;
	for (UINT32 i = 0; i < 1024; i++)
	{
		struct BurnInputInfo bii = {};
		if (BurnDrvGetInputInfo(&bii, i) != 0)
			break;
		In in;
		in.type = bii.nType;
		in.val = bii.pVal;
		in.sval = bii.pShortVal;
		in.name = bii.szName ? bii.szName : "";
		in.info = Lower(bii.szInfo ? bii.szInfo : "");
		if (bii.nType == BIT_DIPSWITCH)
			in.kind = Kind::Dip;
		else
			in.kind = KindOf(in.info, &in.player, &in.button);
		if (in.kind == Kind::Button && in.player == 0)
			g.buttons = std::max(g.buttons, in.button + 1);
		if ((in.type & BIT_GROUP_ANALOG) && (in.kind == Kind::AxisX || in.kind == Kind::AxisY || in.kind == Kind::AxisZ))
			g.analog = true;
		g.inputs.push_back(in);
	}
	g.dip_value.assign(g.inputs.size(), 0);
	for (size_t i = 0; i < g.inputs.size(); i++)
		if (g.inputs[i].kind == Kind::Dip && g.inputs[i].val)
			g.dip_value[i] = *g.inputs[i].val;
}

int16_t Clamp16(int v)
{
	return int16_t(std::max(-32768, std::min(32767, v)));
}

void ApplyInputs(const burn::Input& in)
{
	for (size_t i = 0; i < g.inputs.size(); i++)
	{
		const In& x = g.inputs[i];
		if (x.kind == Kind::Dip)
		{
			if (x.val)
				*x.val = g.dip_value[i];
			continue;
		}
		if (x.type == BIT_CONSTANT || !x.val)
			continue;
		const burn::PlayerInput& p = in.player[x.player];
		bool on = false;
		int axis = 0; // -128..127
		switch (x.kind)
		{
			case Kind::Up: on = p.up; break;
			case Kind::Down: on = p.down; break;
			case Kind::Left: on = p.left; break;
			case Kind::Right: on = p.right; break;
			case Kind::Up2: on = p.stick2_y < -64; break;
			case Kind::Down2: on = p.stick2_y > 64; break;
			case Kind::Left2: on = p.stick2_x < -64; break;
			case Kind::Right2: on = p.stick2_x > 64; break;
			case Kind::Button: on = p.button[x.button]; break;
			case Kind::Coin: on = p.coin; break;
			case Kind::Start: on = p.start; break;
			case Kind::Service: on = in.service; break;
			case Kind::Test: on = in.test; break;
			case Kind::Reset: on = in.reset || g.reset_frames > 0; break;
			case Kind::Tilt: on = in.tilt; break;
			case Kind::AxisX: axis = p.stick_x; break;
			case Kind::AxisY: axis = p.stick_y; break;
			case Kind::AxisZ: axis = p.stick2_y; break;
			default: break;
		}
		if (x.type & BIT_GROUP_ANALOG)
		{
			if (!x.sval)
				continue;
			if (x.kind == Kind::AxisX || x.kind == Kind::AxisY || x.kind == Kind::AxisZ)
			{
				// as FBNeo's frontends give a pad's stick: relative (trackball, dial) about +-0x3ff a frame at full
				// tilt, absolute (wheel, gun) as ProcessAnalog() reads it, +-0x800 from the centre
				if (axis > -12 && axis < 12)
					axis = 0; // the stick's dead zone
				*x.sval = uint16_t(Clamp16(x.type == BIT_ANALOG_REL ? axis * 8 : axis * 16));
			}
			else if (g.pressure && x.kind == Kind::Button && p.pressure[x.button])
				*x.sval = uint16_t(p.pressure[x.button] * 0x3ff / 255); // a pedal on a trigger: how far it is pressed
			else
				*x.sval = on ? 0xffff : 0x0001; // a digital button on an analog input (FBNeo's frontends do the same)
		}
		else
			*x.val = on ? 1 : 0;
		if (on)
		{
			g.seen[x.player] |= 1u << int(x.kind);
			if (x.kind == Kind::Button)
				g.seen_fire[x.player] |= 1u << x.button;
		}
	}
}

// ---- DIP switches (inpdipsw.cpp's rules) ---------------------------------------------------------------------
void WriteDips()
{
	for (size_t i = 0; i < g.inputs.size(); i++)
		if (g.inputs[i].kind == Kind::Dip && g.inputs[i].val)
			*g.inputs[i].val = g.dip_value[i];
}

void DipOffset()
{
	g.dip_offset = 0;
	struct BurnDIPInfo bdi = {};
	for (UINT32 i = 0; BurnDrvGetDIPInfo(&bdi, i) == 0; i++)
		if (bdi.nFlags == 0xF0)
		{
			g.dip_offset = bdi.nInput;
			break;
		}
}

uint8_t* DipSlot(int input)
{
	const int k = input + g.dip_offset;
	return k >= 0 && size_t(k) < g.dip_value.size() ? &g.dip_value[size_t(k)] : nullptr;
}

bool DipIsSet(UINT32 i)
{
	struct BurnDIPInfo bdi = {};
	if (BurnDrvGetDIPInfo(&bdi, i) != 0)
		return false;
	const uint8_t* v = DipSlot(bdi.nInput);
	if (!v || (*v & bdi.nMask) != bdi.nSetting)
		return false;
	const UINT8 flags = bdi.nFlags;
	for (UINT32 j = 1; j < UINT32(flags & 0x0f); j++)
	{
		if (BurnDrvGetDIPInfo(&bdi, i + j) != 0)
			return false;
		const uint8_t* w = DipSlot(bdi.nInput);
		if (!w)
			return false;
		const bool eq = (*w & bdi.nMask) == bdi.nSetting;
		if ((flags & 0x80) ? eq : !eq)
			return false;
	}
	return true;
}

void ScanDips()
{
	g.dips.clear();
	DipOffset();
	struct BurnDIPInfo bdi = {};
	for (UINT32 i = 0; BurnDrvGetDIPInfo(&bdi, i) == 0; i++)
	{
		if (bdi.nFlags >= 0xFF || !bdi.szText)
			continue;
		if (bdi.nFlags & 0x40)
		{
			DipGroupInt d;
			d.name = bdi.szText;
			g.dips.push_back(d);
		}
		else if (!g.dips.empty() && g.dips.back().options.size() < 64)
			g.dips.back().options.push_back(DipOption{int(i), bdi.szText});
	}
	g.dips.erase(std::remove_if(g.dips.begin(), g.dips.end(), [](const DipGroupInt& d) { return d.options.empty(); }),
		g.dips.end());
}

void DefaultDips()
{
	DipOffset();
	struct BurnDIPInfo bdi = {};
	for (UINT32 i = 0; BurnDrvGetDIPInfo(&bdi, i) == 0; i++)
		if (bdi.nFlags == 0xFF)
			if (uint8_t* v = DipSlot(bdi.nInput))
				*v = uint8_t((*v & ~bdi.nMask) | (bdi.nSetting & bdi.nMask));
	for (DipGroupInt& d : g.dips)
	{
		d.def = 0;
		for (size_t o = 0; o < d.options.size(); o++)
			if (DipIsSet(UINT32(d.options[o].index)))
			{
				d.def = int(o);
				break;
			}
	}
}

// ---- video ---------------------------------------------------------------------------------------------------
void SizeDrawBuffer()
{
	INT32 w = 0, h = 0;
	BurnDrvGetFullSize(&w, &h);
	if (w <= 0 || h <= 0 || w > 4096 || h > 4096)
		w = h = 0;
	if (w != g.draw_w || h != g.draw_h)
	{
		g.draw_w = w;
		g.draw_h = h;
		// room to spare (two rows, and never under 1024x1024): a few drivers write a pixel past their last line,
		// and one that changes its size in the middle of a frame draws the rest of it before we can follow
		g.draw.assign(std::max(size_t(w) * (h + 2), size_t(1024) * 1024) * size_t(g.bpp), 0);
	}
	pBurnDraw = g.draw.empty() || !g.drawing ? nullptr : g.draw.data();
	nBurnPitch = g.draw_w * g.bpp;
	nBurnBpp = g.bpp;
}

inline uint32_t Px(int x, int y)
{
	if (g.bpp == 4)
		return reinterpret_cast<const uint32_t*>(g.draw.data())[size_t(y) * g.draw_w + x] | 0xff000000u;
	const uint16_t c = reinterpret_cast<const uint16_t*>(g.draw.data())[size_t(y) * g.draw_w + x];
	const uint32_t r = (c >> 11) & 31, gg = (c >> 5) & 63, b = c & 31;
	return 0xff000000u | (((r << 3) | (r >> 2)) << 16) | (((gg << 2) | (gg >> 4)) << 8) | ((b << 3) | (b >> 2));
}

// 2.5 (fbneo-ps5#7): the quarter turns (counter-clockwise) the TATE setting adds to this game's upright picture: 1 for a
// screen turned right (clockwise: what is drawn turns with it, so the picture is turned back the other way), 3 for a
// screen turned left; 0 when the setting is off, or is for the vertical games and this one isn't.
int TateTurns()
{
	if (g.tate <= 0 || g.tate >= burn::kTateChoices)
		return 0;
	const bool all = g.tate >= 3, right = g.tate == 1 || g.tate == 3;
	if (!all && !(g.cur.flags & BDF_ORIENTATION_VERTICAL))
		return 0;
	return right ? 1 : 3;
}

// The counter-clockwise quarter turns from the driver's picture to the one shown: upright, then TATE's.
int PictureTurns()
{
	const uint32_t flags = g.cur.flags;
	const bool vertical = flags & BDF_ORIENTATION_VERTICAL;
	const bool flipped = flags & BDF_ORIENTATION_FLIPPED;
	const int upright = vertical ? (flipped ? 3 : 1) : (flipped ? 2 : 0);
	return (upright + TateTurns()) % 4;
}

// The driver's picture, turned as FBNeo's SDL frontend shows it: vertical games 90 degrees counter-clockwise
// (clockwise when also flipped), flipped horizontal games 180 degrees; then (2.5) the TATE setting's quarter turn.
void MakePicture()
{
	const int w = g.draw_w, h = g.draw_h;
	if (!w || !h)
		return;
	const int turns = PictureTurns();
	const bool across = turns % 2 != 0;
	g.pic_w = across ? h : w;
	g.pic_h = across ? w : h;
	g.pic.resize(size_t(w) * h);
	uint32_t* out = g.pic.data();
	if (turns == 0)
	{
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
				out[size_t(y) * w + x] = Px(x, y);
	}
	else if (turns == 2)
	{
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
				out[size_t(h - 1 - y) * w + (w - 1 - x)] = Px(x, y);
	}
	else if (turns == 1)
	{
		// counter-clockwise: (x, y) -> (y, w - 1 - x) in an h-wide picture
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
				out[size_t(w - 1 - x) * h + y] = Px(x, y);
	}
	else
	{
		// clockwise: (x, y) -> (h - 1 - y, x)
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
				out[size_t(x) * h + (h - 1 - y)] = Px(x, y);
	}
}

// ---- sound ---------------------------------------------------------------------------------------------------
constexpr int kRate = 48000;

void SizeSound()
{
	const int fps = nBurnFPS > 100 ? nBurnFPS : 6000;
	nBurnSoundRate = kRate;
	nBurnSoundLen = (kRate * 100 + fps / 2) / fps;
	const size_t need = size_t(nBurnSoundLen + 16) * 2;
	if (g.snd.size() < need)
		g.snd.assign(need, 0);
	pBurnSoundOut = g.snd.data();
}

// ---- saves ---------------------------------------------------------------------------------------------------
// The areas of a scan: their lengths (the layout) and their bytes, in the scan's order.
struct Scan
{
	std::vector<uint32_t> lens;
	std::vector<uint8_t> data;
	const uint8_t* src = nullptr; // writing back: the next bytes to give
	size_t left = 0;
	bool short_data = false;
};
Scan* s_scan = nullptr;

INT32 __cdecl ReadAcb(struct BurnArea* pba)
{
	s_scan->lens.push_back(pba->nLen);
	const uint8_t* p = static_cast<const uint8_t*>(pba->Data);
	if (pba->nLen && p)
		s_scan->data.insert(s_scan->data.end(), p, p + pba->nLen);
	else if (pba->nLen)
		s_scan->data.insert(s_scan->data.end(), pba->nLen, 0);
	return 0;
}

INT32 __cdecl LenAcb(struct BurnArea* pba)
{
	s_scan->lens.push_back(pba->nLen);
	return 0;
}

INT32 __cdecl WriteAcb(struct BurnArea* pba)
{
	if (pba->nLen > s_scan->left)
	{
		s_scan->short_data = true;
		return 0;
	}
	if (pba->Data && pba->nLen)
		memcpy(pba->Data, s_scan->src, pba->nLen);
	s_scan->src += pba->nLen;
	s_scan->left -= pba->nLen;
	return 0;
}

void DoScan(INT32 action, INT32 (__cdecl* acb)(struct BurnArea*), Scan* s)
{
	s_scan = s;
	BurnAcb = acb;
	INT32 min = 0;
	BurnAreaScan(action, &min);
	s_scan = nullptr;
}

// File: "FBNPS5" + kind ('S' state / 'N' NVRAM) + version '1', the set's name (32 bytes), the frame number, the
// number of areas, their lengths, then their bytes; all of it but the 8-byte magic zlib-compressed.
constexpr char kMagicState[8] = {'F', 'B', 'N', 'P', 'S', '5', 'S', '1'};
constexpr char kMagicNvram[8] = {'F', 'B', 'N', 'P', 'S', '5', 'N', '1'};

void Put32(std::vector<uint8_t>* v, uint32_t x)
{
	for (int i = 0; i < 4; i++)
		v->push_back(uint8_t(x >> (8 * i)));
}

uint32_t Get32(const uint8_t* p)
{
	return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

// The bytes Pack compresses: the set, the frame, the areas' lengths, then the areas.
void PackRaw(const Scan& s, std::vector<uint8_t>* raw)
{
	raw->clear();
	raw->reserve(32 + 8 + 4 * s.lens.size() + s.data.size());
	char set[32] = {};
	strncpy(set, g.cur.name.c_str(), sizeof(set) - 1);
	raw->insert(raw->end(), set, set + sizeof(set));
	Put32(raw, nCurrentFrame);
	Put32(raw, uint32_t(s.lens.size()));
	for (uint32_t l : s.lens)
		Put32(raw, l);
	raw->insert(raw->end(), s.data.begin(), s.data.end());
}

// magic + raw length + zlib(raw). Touches nothing global: any thread.
bool Compress(const char* magic, const std::vector<uint8_t>& raw, std::vector<uint8_t>* out)
{
	uLongf zlen = compressBound(uLong(raw.size()));
	out->assign(8 + 4 + zlen, 0);
	memcpy(out->data(), magic, 8);
	const uint32_t rawlen = uint32_t(raw.size());
	for (int i = 0; i < 4; i++)
		(*out)[8 + size_t(i)] = uint8_t(rawlen >> (8 * i));
	if (compress2(out->data() + 12, &zlen, raw.data(), uLong(raw.size()), 3) != Z_OK)
		return false;
	out->resize(12 + zlen);
	return true;
}

bool Pack(const char* magic, const Scan& s, std::vector<uint8_t>* out)
{
	std::vector<uint8_t> raw;
	PackRaw(s, &raw);
	return Compress(magic, raw, out);
}

// What Pack made -> the frame number, the layout and the bytes (checked against the set and the running layout).
bool UnpackRaw(const std::vector<uint8_t>& raw, const Scan& now, uint32_t* frame,
	std::vector<uint8_t>* data, std::string* error)
{
	if (raw.size() < 40) { *error = "a damaged save"; return false; }
	char set[33] = {};
	memcpy(set, raw.data(), 32);
	if (g.cur.name != set)
	{
		*error = std::string("a save of another game (") + set + ")";
		return false;
	}
	*frame = Get32(raw.data() + 32);
	const uint32_t count = Get32(raw.data() + 36);
	if (count != now.lens.size() || 40 + size_t(count) * 4 > raw.size())
	{
		*error = "made by another version of the game's driver";
		return false;
	}
	size_t total = 0;
	for (uint32_t i = 0; i < count; i++)
	{
		const uint32_t l = Get32(raw.data() + 40 + size_t(i) * 4);
		if (l != now.lens[i])
		{
			*error = "made by another version of the game's driver";
			return false;
		}
		total += l;
	}
	const size_t off = 40 + size_t(count) * 4;
	if (raw.size() - off != total)
	{
		*error = "a damaged save";
		return false;
	}
	data->assign(raw.begin() + long(off), raw.end());
	return true;
}

bool Unpack(const char* magic, const std::vector<uint8_t>& in, const Scan& now, uint32_t* frame, std::vector<uint8_t>* data,
	std::string* error)
{
	if (in.size() < 12 || memcmp(in.data(), magic, 8) != 0)
	{
		*error = "not a FBNeo PS5 save of this kind";
		return false;
	}
	const uint32_t rawlen = Get32(in.data() + 8);
	if (rawlen < 40 || rawlen > 512u * 1024 * 1024)
	{
		*error = "a damaged save";
		return false;
	}
	std::vector<uint8_t> raw(rawlen);
	uLongf got = rawlen;
	if (uncompress(raw.data(), &got, in.data() + 12, uLong(in.size() - 12)) != Z_OK || got != rawlen)
	{
		*error = "a damaged save";
		return false;
	}
	return UnpackRaw(raw, now, frame, data, error);
}

bool ReadAll(const std::string& path, std::vector<uint8_t>* out)
{
	// a state or NVRAM file: never more than this (a stray big file in states/ must not take all the memory)
	constexpr long kMax = 256L * 1024 * 1024;
	struct stat st = {};
	if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > kMax)
		return false;
	FILE* f = fopen(path.c_str(), "rb");
	if (!f)
		return false;
	out->clear();
	uint8_t buf[65536];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		out->insert(out->end(), buf, buf + n);
	const bool ok = !ferror(f);
	fclose(f);
	return ok;
}

// path.part, flushed and closed without error, then renamed over path
bool WriteAtomic(const std::string& path, const std::vector<uint8_t>& data)
{
	const std::string tmp = path + ".part";
	FILE* f = fopen(tmp.c_str(), "wb");
	if (!f)
		return false;
	bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
	ok = fflush(f) == 0 && ok;
	ok = fsync(fileno(f)) == 0 && ok;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp.c_str(), path.c_str()) != 0)
	{
		unlink(tmp.c_str());
		return false;
	}
	return true;
}

std::string NvramPath()
{
	return g.paths.saves + "/" + g.cur.name + ".nvram";
}

void LoadNvram()
{
	Scan now;
	DoScan(ACB_NVRAM | ACB_READ, ReadAcb, &now);
	g.nvram_last = now.data;
	if (now.lens.empty())
		return;
	std::vector<uint8_t> file, data;
	if (!ReadAll(NvramPath(), &file))
		return;
	uint32_t frame = 0;
	std::string error;
	if (!Unpack(kMagicNvram, file, now, &frame, &data, &error))
	{
		Log("[burn] NVRAM %s not used: %s", NvramPath().c_str(), error.c_str());
		return;
	}
	Scan w;
	w.src = data.data();
	w.left = data.size();
	DoScan(ACB_NVRAM | ACB_WRITE, WriteAcb, &w);
	g.nvram_last = data;
	Log("[burn] NVRAM loaded: %s (%zu bytes)", NvramPath().c_str(), data.size());
}
} // namespace

// ---- a driver changed its picture's size (burn_frontend.cpp's ReinitialiseVideo): follow it at once ----------
void FeBurnReinitialiseVideo()
{
	if (g.loaded || bDrvOkay)
	{
		SizeDrawBuffer();
		BurnRecalcPal(); // as FBNeo's VidReinit does (SetBurnHighCol)
	}
}

// ---- the core's ZipLoadOneFile (samples.cpp): one file of <arcName>.zip, by name; *Dest malloc'd when NULL ------
INT32 __cdecl ZipLoadOneFile(char* arcName, const char* fileName, void** Dest, INT32* pnWrote)
{
	if (pnWrote)
		*pnWrote = 0;
	const std::string path = std::string(arcName) + ".zip";
	unzFile uf = unzOpen(path.c_str());
	if (!uf)
		return 1;
	bool found = false;
	unz_file_info info = {};
	if (fileName)
	{
		if (unzGoToFirstFile(uf) == UNZ_OK)
			do
			{
				char name[512] = "";
				if (unzGetCurrentFileInfo(uf, &info, name, sizeof(name) - 1, nullptr, 0, nullptr, 0) != UNZ_OK)
					continue;
				found = strcasecmp(name, fileName) == 0;
			} while (!found && unzGoToNextFile(uf) == UNZ_OK);
	}
	else
		found = unzGoToFirstFile(uf) == UNZ_OK && unzGetCurrentFileInfo(uf, &info, nullptr, 0, nullptr, 0, nullptr, 0) == UNZ_OK;
	if (!found || info.uncompressed_size > 256u * 1024 * 1024 || unzOpenCurrentFile(uf) != UNZ_OK)
	{
		unzClose(uf);
		return 1;
	}
	const bool own = *Dest == nullptr;
	if (own)
		*Dest = malloc(info.uncompressed_size ? info.uncompressed_size : 1);
	if (!*Dest)
	{
		unzCloseCurrentFile(uf);
		unzClose(uf);
		return 1;
	}
	const int n = info.uncompressed_size ? unzReadCurrentFile(uf, *Dest, unsigned(info.uncompressed_size)) : 0;
	const bool ok = unzCloseCurrentFile(uf) == UNZ_OK && n == int(info.uncompressed_size);
	unzClose(uf);
	if (!ok)
	{
		if (own)
		{
			free(*Dest);
			*Dest = nullptr;
		}
		return 1;
	}
	if (pnWrote)
		*pnWrote = n;
	return 0;
}

// ---- 2.2: the hard disk image (Killer Instinct), MAME's layout (fe_hdd.h) ----------------------------------------
namespace
{
std::vector<std::string> DiskFolders(const std::string& set, const std::string& parent, const burn::ZipFinder& find)
{
	const std::string sz = find(set), pz = parent.empty() ? std::string() : find(parent);
	return fe::hdd::Folders(sz, pz, g.rom_folders ? g.rom_folders() : std::vector<std::string>());
}

// BurnHDDFindImageHook: called by the core while the driver starts (burn_hdd.cpp)
INT32 FindImageHook(INT32 nIndex, const char* szName, char* szPath, INT32 nPathLen)
{
#ifndef __PROSPERO__
	// the host tests: an allocation that fails while a Killer Instinct starts (FBNEO_HOST_OOM_START=disk)
	if (const char* e = getenv("FBNEO_HOST_OOM_START"); e && strcmp(e, "disk") == 0)
		throw std::bad_alloc();
#endif
	const std::vector<std::string> folders = g.loading_find ? DiskFolders(g.cur.name, g.cur.parent, *g.loading_find)
		: fe::hdd::Folders("", "", g.rom_folders ? g.rom_folders() : std::vector<std::string>());
	g.last_lookup = fe::hdd::FindImage(g.cur.name, g.cur.parent, szName ? szName : "", folders);
	const fe::hdd::Lookup& l = g.last_lookup;
	Log("[burn] hard disk %d (%s): %s", nIndex, szName ? szName : "?",
		l.result == fe::hdd::Find::Found ? (l.path + (l.on_network ? " (on a network share)" : "")).c_str()
		: l.result == fe::hdd::Find::TooLong ? "its path is too long" : ("not found, expected in " + l.folder).c_str());
	if (l.result == fe::hdd::Find::TooLong)
		return 2;
	if (l.result != fe::hdd::Find::Found)
		return 1;
	if (l.path.size() + 1 > size_t(nPathLen))
		return 2;
	snprintf(szPath, size_t(nPathLen), "%s", l.path.c_str());
	return 0;
}

void TakeDiskReports()
{
	g.disks.clear();
	for (INT32 i = 0; i < BurnHDDReportCount(); i++)
	{
		const BurnHDDReport* r = BurnHDDGetReport(i);
		burn::DiskReport d;
		d.disk = r->szDisk;
		d.image = r->szImage;
		d.diff = r->szDiff;
		d.set_aside_as = r->szSetAside;
		d.put_back_from = r->szPutBack;
		d.why = r->szWhy;
		d.put_back = r->bPutBack;
		d.set_aside = r->bSetAside;
		d.set_aside_failed = r->bSetAsideFailed;
		d.put_back_failed = r->bPutBackFailed;
		d.saving_off = r->bSavingOff;
		d.sha_mismatch = r->bShaMismatch;
		d.set_asides = r->nSetAsideCount;
		g.disks.push_back(d);
	}
	BurnHDDReportClear();
}
} // namespace

namespace burn
{
void SetRomFolders(std::function<std::vector<std::string>()> folders)
{
	g.rom_folders = std::move(folders);
}

fe::hdd::Lookup FindDisk(int driver, const ZipFinder& find)
{
	burn::Driver d;
	if (!GetDriver(driver, &d) || d.disk.empty())
		return fe::hdd::Lookup();
	return fe::hdd::FindImage(d.name, d.parent, d.disk, DiskFolders(d.name, d.parent, find));
}

std::vector<DiskReport> LastStartDisks()
{
	return g.disks;
}

fe::hdd::Lookup LastDiskLookup()
{
	return g.last_lookup;
}

bool HasDisk()
{
	return g.loaded && BurnHDDOpenCount() > 0;
}

bool HddDirty()
{
	// (a disk whose saving is off has nothing to write this session)
	for (INT32 i = 0; i < BurnHDDOpenCount(); i++)
		if (BurnHDDIsDirty(BurnHDDGetOpen(i)) && !BurnHDDSavingOff(BurnHDDGetOpen(i)))
			return true;
	return false;
}

bool HddSavingOff()
{
	for (INT32 i = 0; i < BurnHDDOpenCount(); i++)
		if (BurnHDDSavingOff(BurnHDDGetOpen(i)))
			return true;
	return false;
}

uint32_t HddReadErrors()
{
	uint32_t n = 0;
	for (INT32 i = 0; i < BurnHDDOpenCount(); i++)
		n += BurnHDDReadErrors(BurnHDDGetOpen(i));
	return n;
}

bool HddOnNetwork()
{
	for (INT32 i = 0; i < BurnHDDOpenCount(); i++)
	{
		const std::string p = BurnHDDImagePath(BurnHDDGetOpen(i));
		if (p.compare(0, 5, "/smb/") == 0 || p.compare(0, 5, "/nfs/") == 0)
			return true;
	}
	return false;
}

bool HddFlush()
{
	const bool dirty = HddDirty();
	const bool ok = BurnHDDFlushAll() == 0;
	if (dirty)
		Log("[burn] hard disk changes written: %s", ok ? "ok" : "FAILED");
	return ok;
}

struct HddJob::Impl
{
	std::vector<BurnHDDSnapshot> snaps;
	std::vector<bool> ok;
};

HddJob::HddJob() : m(new Impl) {}
HddJob::~HddJob() = default;

bool HddJob::Take()
{
	m->snaps.clear();
	m->ok.clear();
#ifndef __PROSPERO__
	// the host tests: an allocation that fails while the changes are taken (FBNEO_HOST_HDD_OOM=take)
	if (const char* e = getenv("FBNEO_HOST_HDD_OOM"); e && strcmp(e, "take") == 0)
		throw std::bad_alloc();
#endif
	for (INT32 i = 0; i < BurnHDDOpenCount(); i++)
	{
		BurnHDDSnapshot s;
		if (BurnHDDTakeSnapshot(BurnHDDGetOpen(i), &s))
			m->snaps.push_back(std::move(s));
	}
	m->ok.assign(m->snaps.size(), false);
	return !m->snaps.empty();
}

bool HddJob::Write()
{
#ifndef __PROSPERO__
	// the host tests: a slow write (the game must go on meanwhile), an allocation that fails in the writer
	if (const char* e = getenv("FBNEO_HOST_HDD_WRITE_DELAY_MS"); e && atoi(e) > 0)
		std::this_thread::sleep_for(std::chrono::milliseconds(atoi(e)));
	if (const char* e = getenv("FBNEO_HOST_HDD_OOM"); e && strcmp(e, "write") == 0)
		throw std::bad_alloc();
#endif
	bool all = true;
	for (size_t i = 0; i < m->snaps.size(); i++)
	{
		const BurnHDDSnapshot& s = m->snaps[i];
		m->ok[i] = BurnHDDWriteDiffData(s.szPath, s.data.empty() ? nullptr : &s.data[0], s.data.size()) == 0;
		all = all && m->ok[i];
	}
	return all;
}

void HddJob::Done(bool ok)
{
	for (size_t i = 0; i < m->snaps.size(); i++)
		BurnHDDSnapshotDone(&m->snaps[i], ok && i < m->ok.size() && m->ok[i]);
	m->snaps.clear();
	m->ok.clear();
}

bool HddJob::Empty() const
{
	return m->snaps.empty();
}

size_t HddJob::Bytes() const
{
	size_t n = 0;
	for (const BurnHDDSnapshot& s : m->snaps)
		n += s.data.size();
	return n;
}

#ifndef __PROSPERO__
void HddTestWrite(uint32_t lba, uint32_t count, uint8_t fill)
{
	if (BurnHDDOpenCount() == 0)
		return;
	BurnHDD* d = BurnHDDGetOpen(0);
	std::vector<uint8_t> buf(size_t(BurnHDDGetSectorSize(d)) * count, fill);
	BurnHDDWrite(d, lba, count, buf.data());
}

void HddTestRead(uint32_t lba, uint32_t count)
{
	if (BurnHDDOpenCount() == 0)
		return;
	BurnHDD* d = BurnHDDGetOpen(0);
	std::vector<uint8_t> buf(size_t(BurnHDDGetSectorSize(d)) * count);
	BurnHDDRead(d, lba, count, buf.data());
}
#endif

void SetLog(void (*log)(const char* line))
{
	g.log = log;
}

static void (*g_parallel_run)(ParallelJob job, void* ctx, int parts) = nullptr;
static void ParallelHook(BurnParallelJob job, void* ctx, INT32 parts)
{
	g_parallel_run(job, ctx, parts);
}

void SetParallel(void (*run)(ParallelJob job, void* ctx, int parts), int threads)
{
	g_parallel_run = run;
	BurnParallelRunHook = run && threads > 1 ? ParallelHook : NULL;
	nBurnParallelThreads = run && threads > 1 ? threads : 1;
}

void SetTranslate(const char* (*tr)(const char* english))
{
	g.tr = tr;
}

void SetHiscores(bool on)
{
	EnableHiscores = on ? 1 : 0;
}

std::string CoreVersion()
{
	char buf[32];
	snprintf(buf, sizeof(buf), "%d.%d.%d.%d", VER_MAJOR, VER_MINOR, VER_BETA, VER_ALPHA);
	return buf;
}

static void SetPath(TCHAR* dst, const std::string& dir)
{
	std::string d = dir.empty() ? "." : dir;
	if (d.back() != '/')
		d += '/';
	snprintf(dst, MAX_PATH, "%s", d.c_str());
}

bool Init(const Paths& paths)
{
	if (g.inited)
		return true;
	g.paths = paths;
	SetPath(szAppHiscorePath, paths.hiscore);
	SetPath(szAppSamplesPath, paths.samples);
	SetPath(szAppEEPROMPath, paths.saves);
	SetPath(szAppBlendPath, paths.blend);
	SetPath(szAppHDDPath, paths.saves);
	bprintf = CoreLog;
	BurnExtLoadRom = LoadRom;
	BurnHDDFindImageHook = FindImageHook; // 2.2: the hard disk image beside the ROM sets (fe_hdd.h)
	BurnHighCol = HighCol32;
	nBurnBpp = 4;
	nInterpolation = 3; // FBNeo's defaults for ADPCM/PCM (cubic) and FM (none)
	nFMInterpolation = 0;
	bBurnUseBlend = true;
	EnableHiscores = 1;
	if (BurnLibInit() != 0)
	{
		Log("[burn] BurnLibInit failed");
		return false;
	}
	g.inited = true;
	Log("[burn] FBNeo %s, %u drivers", CoreVersion().c_str(), nBurnDrvCount);
	return true;
}

void Exit()
{
	if (!g.inited)
		return;
	Unload();
	BurnLibExit();
	g.inited = false;
}

int DriverCount()
{
	return g.inited ? int(nBurnDrvCount) : 0;
}

static bool IsArcade(uint32_t hw, uint32_t genre)
{
	const uint32_t prefix = hw & 0x7f000000u;
	switch (prefix)
	{
		case HARDWARE_PREFIX_SEGA_MEGADRIVE:
		case HARDWARE_PREFIX_PCENGINE:
		case HARDWARE_PREFIX_SEGA_MASTER_SYSTEM:
		case HARDWARE_PREFIX_SEGA_SG1000:
		case HARDWARE_PREFIX_COLECO:
		case HARDWARE_PREFIX_SEGA_GAME_GEAR:
		case HARDWARE_PREFIX_MSX:
		case HARDWARE_PREFIX_SPECTRUM:
		case HARDWARE_PREFIX_NES:
		case HARDWARE_PREFIX_FDS:
		case HARDWARE_PREFIX_NGP:
		case HARDWARE_PREFIX_CHANNELF:
		case HARDWARE_PREFIX_SNES:
		case HARDWARE_PREFIX_ASTROHOME:
		case HARDWARE_PREFIX_GBA:
			return false;
		default:
			break;
	}
	// (the top bit, HARDWARE_PREFIX_CARTRIDGE, is set for the Neo Geo's cartridge games too: not a console mark)
	if ((hw & HARDWARE_PUBLIC_MASK) == uint32_t(HARDWARE_SNK_NEOCD))
		return false;
	(void)genre;
	return true;
}

bool GetDriver(int index, Driver* out)
{
	if (!g.inited || index < 0 || UINT32(index) >= nBurnDrvCount || g.loaded)
		return false;
	std::lock_guard<std::recursive_mutex> lk(g_drv_mu);
	const UINT32 old = nBurnDrvActive;
	nBurnDrvActive = UINT32(index);
	auto text = [](UINT32 i) {
		const char* s = BurnDrvGetTextA(i);
		return std::string(s ? s : "");
	};
	Driver d;
	d.index = index;
	d.name = text(DRV_NAME);
	d.parent = text(DRV_PARENT);
	d.board = text(DRV_BOARDROM);
	d.title = text(DRV_FULLNAME);
	d.year = text(DRV_DATE);
	d.maker = text(DRV_MANUFACTURER);
	d.system = text(DRV_SYSTEM);
	d.hardware = uint32_t(BurnDrvGetHardwareCode());
	d.flags = uint32_t(BurnDrvGetFlags());
	d.genre = uint32_t(BurnDrvGetGenreFlags());
	d.players = BurnDrvGetMaxPlayers();
	d.working = (d.flags & BDF_GAME_WORKING) != 0;
	d.clone = (d.flags & BDF_CLONE) != 0;
	d.vertical = (d.flags & BDF_ORIENTATION_VERTICAL) != 0;
	d.bios = (d.flags & BDF_BOARDROM) != 0 || (d.genre & GBF_BIOS) != 0;
	d.arcade = IsArcade(d.hardware, d.genre);
	char* disk = nullptr;
	if (BurnDrvGetHDDName(&disk, 0, 0) == 0 && disk && *disk)
		d.disk = disk;
	nBurnDrvActive = old;
	*out = d;
	return true;
}

int FindDriver(const std::string& name)
{
	if (!g.inited)
		return -1;
	const std::string want = Lower(name);
	std::lock_guard<std::recursive_mutex> lk(g_drv_mu);
	const UINT32 old = nBurnDrvActive;
	int found = -1;
	for (UINT32 i = 0; i < nBurnDrvCount && found < 0; i++)
	{
		nBurnDrvActive = i;
		const char* n = BurnDrvGetTextA(DRV_NAME);
		if (n && want == n)
			found = int(i);
	}
	nBurnDrvActive = old;
	return found;
}

RomCheck CheckRoms(int driver, const ZipFinder& find, const std::atomic<bool>* cancel)
{
	RomCheck check;
	if (!g.inited || g.loaded || driver < 0 || UINT32(driver) >= nBurnDrvCount)
		return check;
	DriverWant w;
	{
		std::lock_guard<std::recursive_mutex> lk(g_drv_mu);
		const UINT32 old = nBurnDrvActive;
		nBurnDrvActive = UINT32(driver);
		w = Wants();
		nBurnDrvActive = old;
	}
	// the archives are read without the lock (on a share that takes a while; the shelf's thread may want the tables)
	std::vector<Zip> zips = OpenArchives(w, find, &check, true, cancel);
	FindRoms(w, zips, &check);
	CloseArchives(zips);
	return check;
}

bool Load(int driver, const ZipFinder& find, std::string* error, const std::string& dips)
{
	if (!g.inited || driver < 0 || UINT32(driver) >= nBurnDrvCount)
		return false;
	Unload();
	std::lock_guard<std::recursive_mutex> lk(g_drv_mu);
	if (!GetDriver(driver, &g.cur))
		return false;
	nBurnDrvActive = UINT32(driver);
	RomCheck check;
	const DriverWant w = Wants();
	g.zips = OpenArchives(w, find, &check);
	g.roms = FindRoms(w, g.zips, &check);
	g.rom_hash.clear();
	g.sevenz_why.clear();
	g.rom_read.assign(g.roms.size(), true); // (true: not counted)
	g.zip_left.assign(g.zips.size(), 0);
	for (size_t i = 0; i < g.roms.size() && i < w.roms.size(); i++)
		if (g.roms[i].zip >= 0 && !(w.roms[i].type & (BRF_OPT | BRF_NODUMP)))
		{
			g.rom_read[i] = false;
			g.zip_left[size_t(g.roms[i].zip)]++;
		}
	for (const std::string& b : check.bad_crc)
		Log("[burn] %s: found by name, with another CRC (used anyway)", b.c_str());
	if (!check.ok && !check.why.empty() && !check.unreadable.empty())
	{
		// a .7z of the set that can't be opened (encrypted names, damaged...): that, rather than every ROM in it missing
		Log("[burn] %s: %s can't be read: %s", g.cur.name.c_str(), check.unreadable[0].c_str(), check.why.c_str());
		if (error)
			*error = TrFmt("FBNeo PS5 could not unpack %s.", check.unreadable[0].c_str()) + " " + (g.tr ? g.tr(check.why.c_str()) : check.why);
		CloseZips();
		return false;
	}
	if (!check.ok)
	{
		// the archives looked in: the ones found by their file names, the others as "<set>.zip"
		std::string sets, roms;
		for (const std::string& s : check.sets)
		{
			std::string shown = s + ".zip";
			for (const Zip& z : g.zips)
				if (z.set == s)
					shown = z.File();
			for (const std::string& u : check.unreadable)
				if (u.compare(0, s.size() + 1, s + ".") == 0)
					shown = u;
			sets += (sets.empty() ? "" : ", ") + shown;
		}
		for (size_t i = 0; i < check.missing.size() && i < 6; i++)
			roms += (roms.empty() ? "" : ", ") + check.missing[i];
		if (check.missing.size() > 6)
			roms += " and " + std::to_string(check.missing.size() - 6) + " more";
		Log("[burn] %s: %zu ROM(s) missing (%s), looked in %s (%zu found)", g.cur.name.c_str(), check.missing.size(),
			roms.c_str(), sets.c_str(), g.zips.size());
		if (error)
		{
			std::string shown = roms;
			if (check.missing.size() > 6)
				shown = TrFmt("%s and %zu more", roms.substr(0, roms.rfind(" and ")).c_str(), check.missing.size() - 6);
			*error = TrFmt("Missing ROMs for %s: %s. FBNeo PS5 looked in %s - the sets must match FBNeo's (%s).",
				g.cur.name.c_str(), shown.c_str(), sets.c_str(), CoreVersion().c_str());
		}
		CloseZips();
		return false;
	}
	// the colour format before Init (the palettes are made there): 32 bits, or 16 for the drivers that need it
	g.bpp = (g.cur.flags & BDF_16BIT_ONLY) ? 2 : 4;
	nBurnBpp = g.bpp;
	BurnHighCol = g.bpp == 4 ? HighCol32 : HighCol16;
	ScanInputs();
	ScanDips();
	DefaultDips();
	if (!dips.empty())
		LoadDips(dips);
	// the DIP switches go into the driver before it starts (FBNeo's frontends: InputMake before BurnDrvInit), not
	// only before the first frame: the Neo Geo loads the BIOS its switches name, other drivers read their region
	WriteDips();
	SizeSound();
	g.draw_w = g.draw_h = 0;
	g.draw.clear();
	pBurnDraw = nullptr;
	g.drawing = false;
	// 2.2: the hard disk (Killer Instinct): looked for beside the archives found here; what happened to its saved
	// changes is this start's only
	g.loading_find = &find;
	g.last_lookup = fe::hdd::Lookup();
	g.disks.clear();
	BurnHDDReportClear();
	INT32 rc = 0;
	try
	{
		rc = BurnDrvInit();
	}
	catch (const std::bad_alloc&)
	{
		// 2.2: an allocation that failed while the driver started (Killer Instinct's 8 MB of RAM, the disk's id...):
		// what a failed start does, with nothing left open
		g.loading_find = nullptr;
		Log("[burn] %s: out of memory while it started", g.cur.name.c_str());
		BurnDrvExit();
		BurnHDDCloseAll();
		TakeDiskReports();
		CloseZips();
		if (error)
			*error = TrFmt("Not enough memory to start the game.");
		return false;
	}
	g.loading_find = nullptr;
	// an image the lookup found but the core could not use (read before TakeDiskReports clears the record)
	const char* failed_path = nullptr;
	const INT32 open_failure = g.cur.disk.empty() ? 0 : BurnHDDOpenFailure(&failed_path);
	const std::string failed = failed_path ? failed_path : "";
	TakeDiskReports();
	// a .7z's decoded block is not kept while the game runs (a reset that loads a ROM again decodes it again)
	for (Zip& z : g.zips)
		if (z.sz)
			z.sz->Release();
	if (rc != 0)
	{
		Log("[burn] %s: BurnDrvInit failed (%d)", g.cur.name.c_str(), rc);
		BurnDrvExit();
		BurnHDDCloseAll();
		CloseZips();
		if (error)
		{
			const fe::hdd::Lookup& l = g.last_lookup;
			if (open_failure == 1)
				*error = TrFmt("The hard disk image couldn't be opened: %s.", failed.c_str());
			else if (open_failure == 2)
				*error = TrFmt("The hard disk image can't be used (not a hard disk CHD, or damaged): %s.", failed.c_str());
			else if (!g.cur.disk.empty() && l.result == fe::hdd::Find::TooLong)
				*error = TrFmt("The hard disk image's path is too long (more than %d characters): move the ROM folder "
							   "nearer the top of the drive.", int(fe::hdd::kMaxPath));
			else if (!g.cur.disk.empty() && !l.need.empty() && l.result == fe::hdd::Find::Missing)
				*error = TrFmt("Hard disk image missing: %s needs MAME's %s in %s.", g.cur.title.c_str(), l.file.c_str(),
					l.folder.c_str());
			else
				*error = !g.sevenz_why.empty() ? g.sevenz_why
					: TrFmt("FBNeo could not start %s (the ROMs may be from another version of the set).", g.cur.name.c_str());
		}
		return false;
	}
	bDrvOkay = 1;
	// FBNeo's own frontends ask every driver for its whole palette once the video is set up (SetBurnHighCol ->
	// VidRecalcPal); some build it only then (Cabal: black screen without it)
	BurnRecalcPal();
	g.loaded = true;
	g.reset_frames = 0;
	SizeSound();
	SizeDrawBuffer();
	LoadNvram();
	Log("[burn] running %s \"%s\" (%s, %s %s), %dx%d, %.2f fps, %d buttons%s%s", g.cur.name.c_str(), g.cur.title.c_str(),
		g.cur.system.c_str(), g.cur.maker.c_str(), g.cur.year.c_str(), g.draw_w, g.draw_h, Fps(), g.buttons,
		g.analog ? ", analog" : "", g.cur.vertical ? ", vertical" : "");
	return true;
}

void Unload()
{
	if (!g.loaded)
		return;
	SaveNvram(false);
	BurnDrvExit(); // a driver with a hard disk closes it (its changes written)
	BurnHDDCloseAll(); // (any it left open)
	CloseZips(); // kept open while the game runs: a few drivers load ROMs again at a reset (the Neo Geo's BIOS)
	bDrvOkay = 0;
	g.loaded = false;
	pBurnDraw = nullptr;
	g.draw.clear();
	g.pic.clear();
	g.draw_w = g.draw_h = g.pic_w = g.pic_h = 0;
	g.inputs.clear();
	g.dips.clear();
	g.dip_value.clear();
	g.nvram_last.clear();
}

bool Loaded()
{
	return g.loaded;
}

const Driver& Current()
{
	return g.cur;
}

double Fps()
{
	return nBurnFPS > 100 ? nBurnFPS / 100.0 : 60.0;
}

double Aspect()
{
	INT32 x = 4, y = 3;
	if (g.loaded)
		BurnDrvGetAspect(&x, &y);
	if (x <= 0 || y <= 0)
	{
		x = 4;
		y = 3;
	}
	// the monitor's shape as the picture is shown (turned the right way up): a vertical game's is taller than wide
	// (the drivers give 3:4 or 4:3 for it); 2.5: a quarter turn of the TATE setting swaps it
	const double a = double(x) / y;
	const double upright = g.cur.vertical && a > 1.0 ? 1.0 / a : a;
	return g.loaded && TateTurns() % 2 ? 1.0 / upright : upright;
}

bool SetTate(int tate)
{
	if (tate < 0 || tate >= kTateChoices)
		tate = 0;
	if (tate == g.tate)
		return false;
	g.tate = tate;
	return true;
}

bool PictureSize(int* w, int* h)
{
	*w = *h = 0;
	if (!g.loaded)
		return false;
	INT32 dw = 0, dh = 0;
	BurnDrvGetFullSize(&dw, &dh);
	if (dw <= 0 || dh <= 0 || dw > 4096 || dh > 4096)
		return false;
	const bool across = PictureTurns() % 2 != 0;
	*w = across ? dh : dw;
	*h = across ? dw : dh;
	return true;
}

int TateTurnsNow()
{
	return g.loaded ? TateTurns() : 0;
}

bool RemakePicture()
{
	if (!g.loaded || g.draw.empty() || !g.draw_w || !g.draw_h || g.pic.empty())
		return false;
	MakePicture();
	return true;
}

int ButtonCount()
{
	return g.buttons;
}

std::string ButtonName(int i)
{
	for (const In& x : g.inputs)
		if (x.kind == Kind::Button && x.player == 0 && x.button == i)
		{
			std::string n = x.name;
			if (n.size() > 3 && (n.compare(0, 3, "P1 ") == 0 || n.compare(0, 3, "p1 ") == 0))
				n = n.substr(3);
			return n;
		}
	return "";
}

bool HasAnalog()
{
	return g.analog;
}

bool AnalogButton(int i)
{
	for (const In& x : g.inputs)
		if (x.kind == Kind::Button && x.player == 0 && x.button == i)
			return (x.type & BIT_GROUP_ANALOG) != 0;
	return false;
}

std::string InputReport()
{
	int players = 0;
	for (const In& x : g.inputs)
		if (x.kind != Kind::Dip && x.kind != Kind::None)
			players = std::max(players, x.player + 1);
	std::string r;
	for (int p = 0; p < players; p++)
	{
		std::string got;
		static const struct
		{
			Kind kind;
			const char* name;
		} kNames[] = {{Kind::Up, "up"}, {Kind::Down, "down"}, {Kind::Left, "left"}, {Kind::Right, "right"},
			{Kind::Coin, "coin"}, {Kind::Start, "start"}};
		for (const auto& k : kNames)
			if (g.seen[p] & (1u << int(k.kind)))
				got += std::string(" ") + k.name;
		for (int b = 0; b < burn::kButtons; b++)
			if (g.seen_fire[p] & (1u << b))
				got += " fire" + std::to_string(b + 1);
		r += (r.empty() ? "" : ", ") + ("player " + std::to_string(p + 1)) + (got.empty() ? std::string(" nothing") : got);
	}
	return r.empty() ? "no inputs" : r;
}

std::vector<DipGroup> Dips()
{
	std::vector<DipGroup> out;
	for (const DipGroupInt& d : g.dips)
	{
		DipGroup o;
		o.name = d.name;
		o.def = d.def;
		o.current = d.def;
		for (size_t i = 0; i < d.options.size(); i++)
		{
			o.options.push_back(d.options[i].name);
			if (DipIsSet(UINT32(d.options[i].index)))
				o.current = int(i);
		}
		out.push_back(o);
	}
	return out;
}

void SetDip(int group, int option)
{
	if (group < 0 || size_t(group) >= g.dips.size())
		return;
	const DipGroupInt& d = g.dips[size_t(group)];
	if (option < 0 || size_t(option) >= d.options.size())
		return;
	struct BurnDIPInfo bdi = {};
	if (BurnDrvGetDIPInfo(&bdi, UINT32(d.options[size_t(option)].index)) != 0)
		return;
	if (uint8_t* v = DipSlot(bdi.nInput))
		*v = uint8_t((*v & ~bdi.nMask) | (bdi.nSetting & bdi.nMask));
}

void ResetDips()
{
	DefaultDips();
}

// A group's key in the .dip file: its name, and "#2", "#3"... for the next groups of the same name (884 drivers repeat
// one: "Unused", "Unknown"...), so that each one keeps its own setting.
static std::vector<std::string> DipKeys()
{
	std::vector<std::string> keys;
	for (size_t i = 0; i < g.dips.size(); i++)
	{
		int seen = 0;
		for (size_t j = 0; j < i; j++)
			seen += g.dips[j].name == g.dips[i].name ? 1 : 0;
		keys.push_back(seen ? g.dips[i].name + "#" + std::to_string(seen + 1) : g.dips[i].name);
	}
	return keys;
}

bool SaveDips(const std::string& path)
{
	const std::vector<std::string> keys = DipKeys();
	const std::vector<DipGroup> dips = Dips();
	std::vector<uint8_t> text;
	for (size_t i = 0; i < dips.size() && i < keys.size(); i++)
		if (dips[i].current != dips[i].def)
		{
			const std::string line = keys[i] + "=" + dips[i].options[size_t(dips[i].current)] + "\n";
			text.insert(text.end(), line.begin(), line.end());
		}
	if (text.empty())
	{
		unlink(path.c_str());
		return true;
	}
	return WriteAtomic(path, text);
}

bool LoadDips(const std::string& path)
{
	FILE* f = fopen(path.c_str(), "r");
	if (!f)
		return false;
	const std::vector<std::string> keys = DipKeys();
	char line[512];
	int applied = 0, unknown = 0;
	while (fgets(line, sizeof(line), f))
	{
		std::string s = line;
		while (!s.empty() && (s.back() == '\n' || s.back() == '\r'))
			s.pop_back();
		const size_t eq = s.find('=');
		if (eq == std::string::npos)
			continue;
		const std::string key = s.substr(0, eq), value = s.substr(eq + 1);
		bool done = false;
		for (size_t gi = 0; gi < keys.size() && !done; gi++)
			if (keys[gi] == key)
				for (size_t o = 0; o < g.dips[gi].options.size() && !done; o++)
					if (g.dips[gi].options[o].name == value)
					{
						SetDip(int(gi), int(o));
						applied++;
						done = true;
					}
		unknown += done ? 0 : 1;
	}
	fclose(f);
	Log("[burn] DIP switches from %s: %d set%s", path.c_str(), applied,
		unknown ? " (some lines don't match this driver's switches: left as they are)" : "");
	return true;
}

void RunFrame(const Input& in, bool draw)
{
	if (!g.loaded)
		return;
	ApplyInputs(in);
	if (g.reset_frames > 0)
		g.reset_frames--;
	SizeSound();
	g.drawing = draw;
	SizeDrawBuffer();
	BurnDrvFrame();
	g.snd_frames = nBurnSoundLen;
	if (draw && pBurnDraw)
		MakePicture();
	g.drawing = false;
	pBurnDraw = nullptr;
}

const uint32_t* Picture(int* w, int* h)
{
	*w = g.pic_w;
	*h = g.pic_h;
	return g.pic.empty() ? nullptr : g.pic.data();
}

const int16_t* Sound(int* frames)
{
	*frames = g.loaded ? g.snd_frames : 0;
	return g.snd.data();
}

void Reset()
{
	// the driver's reset input, held for two frames (the drivers that look at a change see one)
	if (g.loaded)
		g.reset_frames = 2;
}

bool StateToMemory(std::vector<uint8_t>* out)
{
	if (!g.loaded)
		return false;
	Scan s;
	DoScan(ACB_FULLSCAN | ACB_READ, ReadAcb, &s);
	return Pack(kMagicState, s, out);
}

bool StateFromMemory(const std::vector<uint8_t>& in)
{
	if (!g.loaded)
		return false;
	Scan now;
	DoScan(ACB_FULLSCAN | ACB_READ, LenAcb, &now);
	uint32_t frame = 0;
	std::vector<uint8_t> data;
	std::string error;
	if (!Unpack(kMagicState, in, now, &frame, &data, &error))
		return false;
	Scan w;
	w.src = data.data();
	w.left = data.size();
	DoScan(ACB_FULLSCAN | ACB_WRITE, WriteAcb, &w);
	nCurrentFrame = frame;
	BurnRecalcPal();
	return !w.short_data;
}

bool RollbackSave(std::vector<uint8_t>* out)
{
	if (!g.loaded || HasDisk()) return false;
	Scan layout;
	DoScan(ACB_FULLSCAN | ACB_READ, LenAcb, &layout);
	size_t bytes = 64 + layout.lens.size() * 4;
	for (uint32_t n : layout.lens) { if (n > 16u * 1024 * 1024 - std::min<size_t>(bytes, 16u * 1024 * 1024)) return false; bytes += n; }
	if (bytes > 16u * 1024 * 1024 || layout.lens.empty()) return false;
	Scan state; state.data.reserve(bytes);
	DoScan(ACB_FULLSCAN | ACB_READ, ReadAcb, &state);
	std::vector<uint8_t> raw; PackRaw(state, &raw);
	out->assign({'F','B','N','N','E','T','0','1'});
	Put32(out, uint32_t(g.reset_frames)); Put32(out, uint32_t(nBurnFPS));
	out->insert(out->end(), raw.begin(), raw.end());
	return out->size() <= 16u * 1024 * 1024;
}
bool RollbackLoad(const std::vector<uint8_t>& in)
{
	if (!g.loaded || in.size() < 56 || in.size() > 16u * 1024 * 1024 || memcmp(in.data(), "FBNNET01", 8)) return false;
	const uint32_t reset = Get32(in.data() + 8), fps = Get32(in.data() + 12);
	if (reset > 2 || fps < 100 || fps > 30000) return false;
	Scan now; DoScan(ACB_FULLSCAN | ACB_READ, LenAcb, &now);
	uint32_t frame = 0; std::vector<uint8_t> data; std::string error;
	if (!UnpackRaw(std::vector<uint8_t>(in.begin() + 16, in.end()), now, &frame, &data, &error)) return false;
	Scan state; state.src = data.data(); state.left = data.size();
	DoScan(ACB_FULLSCAN | ACB_WRITE, WriteAcb, &state);
	nCurrentFrame = frame; nBurnFPS = int(fps); g.reset_frames = int(reset);
	SizeSound(); BurnRecalcPal();
	return !state.short_data && !state.left;
}
std::string NetplayIdentity()
{
	if (!g.loaded) return {};
	std::string value = g.cur.name + "|" + CoreVersion();
	for (const auto& rom : g.rom_hash) value += "|" + rom;
	value += "|dips=";
	const char hex[] = "0123456789abcdef";
	for (uint8_t byte : g.dip_value) { value += hex[byte >> 4]; value += hex[byte & 15]; }
	return value;
}
void NetplayPersistence(bool online)
{
	g.netplay = online;
	EnableHiscores = online ? 0 : EnableHiscores;
}

bool SaveState(const std::string& path)
{
	std::vector<uint8_t> data;
	return StateToMemory(&data) && WriteAtomic(path, data);
}

bool LoadState(const std::string& path, std::string* error)
{
	std::string why;
	if (!g.loaded)
		why = "no game running";
	std::vector<uint8_t> file;
	if (why.empty() && !ReadAll(path, &file))
		why = "can't read it";
	if (why.empty())
	{
		Scan now;
		DoScan(ACB_FULLSCAN | ACB_READ, LenAcb, &now);
		uint32_t frame = 0;
		std::vector<uint8_t> data;
		if (Unpack(kMagicState, file, now, &frame, &data, &why))
		{
			Scan w;
			w.src = data.data();
			w.left = data.size();
			DoScan(ACB_FULLSCAN | ACB_WRITE, WriteAcb, &w);
			nCurrentFrame = frame;
			BurnRecalcPal();
			return true;
		}
	}
	Log("[burn] state %s not loaded: %s", path.c_str(), why.c_str());
	if (error)
		*error = why;
	return false;
}

bool SaveNvram(bool force)
{
	if (g.netplay) return true;
	if (!g.loaded)
		return false;
	Scan s;
	DoScan(ACB_NVRAM | ACB_READ, ReadAcb, &s);
	if (s.lens.empty() || (!force && s.data == g.nvram_last))
		return true;
	std::vector<uint8_t> file;
	const bool ok = Pack(kMagicNvram, s, &file) && WriteAtomic(NvramPath(), file);
	if (ok)
		g.nvram_last = s.data;
	Log("[burn] NVRAM -> %s (%zu bytes): %s", NvramPath().c_str(), s.data.size(), ok ? "ok" : "failed");
	return ok;
}

bool NvramTake(std::vector<uint8_t>* file, std::vector<uint8_t>* data, std::string* path)
{
	if (g.netplay) return false;
	if (!g.loaded)
		return false;
	Scan s;
	DoScan(ACB_NVRAM | ACB_READ, ReadAcb, &s);
	if (s.lens.empty() || s.data == g.nvram_last || !Pack(kMagicNvram, s, file))
		return false;
	*data = std::move(s.data);
	*path = NvramPath();
	return true;
}

#ifndef __PROSPERO__
void NvramTestFill(uint8_t fill)
{
	static uint8_t value;
	value = fill;
	BurnAcb = [](struct BurnArea* ba) -> INT32 {
		if (ba->Data && ba->nLen)
			memset(ba->Data, value, ba->nLen);
		return 0;
	};
	BurnAreaScan(ACB_NVRAM | ACB_WRITE, nullptr);
}
#endif

bool NvramWriteFile(const std::string& path, const std::vector<uint8_t>& file)
{
	return WriteAtomic(path, file);
}

void NvramDone(const std::string& path, const std::vector<uint8_t>& data, bool ok)
{
	if (ok)
		g.nvram_last = data; // (failed: written again at the next check, or by SaveNvram at the end)
	Log("[burn] NVRAM -> %s (%zu bytes): %s", path.c_str(), data.size(), ok ? "ok" : "failed");
}
} // namespace burn
