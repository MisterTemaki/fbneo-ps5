// FBNeo PS5 frontend: covers, as PS5SX2's fe_covers does it for PS2 discs.
//
// A worker thread finds each game's cover, best first:
//   1. manual: /data/fbneo/covers/<ROM file name>.png/.jpg  (your own art always wins)
//   2. beside: <ROM file name>.png/.jpg next to the ROM
//   3. cache:  /data/fbneo/covers/<No-Intro name>.png        (a download from before)
//   4. download from libretro-thumbnails (Named_Boxarts/<No-Intro name>.png), saved to the cache; a 404 leaves
//      <name>.missing so it isn't asked again for 30 days
// decodes it (stb_image), scales it to the shelf's texture size with two smaller levels, and hands it to
// the shelf. Games near the selection come first; the rest of the library is downloaded afterwards in the
// background, so the second start is instant. A game with no cover gets a placeholder card with its title.
//
// SPDX-License-Identifier: MIT
#pragma once

#include "fe_coverfetch.h"
#include "fe_games.h"
#include "fe_http.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include "ProsperoThread.h"
#include <thread>
#include <vector>

namespace fe
{
// A cover ready to draw: three levels, each stored column by column (a column is contiguous), because
// the shelf draws covers as vertical spans.
struct CoverTex
{
	static constexpr int kLevels = 3;
	int w[kLevels] = {}, h[kLevels] = {};
	std::vector<uint32_t> px[kLevels]; // px[l][x * h[l] + y], A8B8G8R8
	uint32_t average = 0; // for the glow
	bool real = false; // false: a placeholder
	const char* source = ""; // "manual", "beside", "cache", "download", "placeholder"
	int art = 0; // 2.6: the CoverArt it shows (a title screen or a screenshot the player chose), else 0
};
using CoverPtr = std::shared_ptr<const CoverTex>;

constexpr int kCoverTexH = 512; // level 0 height

// 2.6 (fbneo-ps5#9): the picture a game's card shows, chosen per set with Square on the shelf (alternate covers):
//   Flyer   the flyer (Named_Boxarts, its own or its parent's), else a screenshot; your own cover first (as before 2.6)
//   Title   its title screen (Named_Titles), kept in covers/FBNeo-Titles/
//   Snap    a screenshot of the game (Named_Snaps), kept in covers/FBNeo-Snaps/
// A choice other than Flyer is kept in /data/fbneo/covers/art.txt ("<set> title" or "<set> snap" lines; a set not listed is
// Flyer). While the picture chosen isn't there (being downloaded, or not on the server), the card shows the flyer.
enum class CoverArt : int
{
	Flyer = 0,
	Title,
	Snap,
	Count
};
const char* CoverArtName(CoverArt a); // "Flyer", "Title screen", "Screenshot" (English: T() them)
CoverArt ArtFor(const std::string& set);
// The next choice for the set (Flyer, Title, Snap, Flyer...), saved; *saved false when art.txt could not be written.
CoverArt NextArt(const std::string& set, bool* saved);

// "Super Metroid (Japan, USA) (En,Ja)" -> its file name in libretro-thumbnails (&*/:`<>?\| become _).
std::string ThumbnailName(const std::string& nointro);

// The download address of a game's box art: libretro-thumbnails/<its system's repository>/Named_Boxarts/<name>.png
// (FBNEO_COVER_URL on the host, with ${repo} and ${name}).
std::string CoverUrlFor(const GameInfo& g, CoverArt art = CoverArt::Flyer);
// Its file in the cover cache, relative to /data/fbneo/covers: "<system folder>/<No-Intro name>.png"
// ("MegaDrive/Sonic The Hedgehog (USA, Europe).png"), so the same name on two systems doesn't collide.
std::string CoverFileFor(const GameInfo& g, CoverArt art = CoverArt::Flyer);
// Your own cover for a game, or "": covers/<system folder>/<ROM name>.png|jpg, else covers/<ROM name>.png|jpg.
std::string OwnCover(const GameInfo& g);
// The covers the library still needs (WantedCover, fe_coverfetch.h); covers/wanted.txt lists them for the helper,
// which downloads them in the background (fe_coverworker.h), or for the next start's prefetch (fe_prefetch.h).
std::vector<WantedCover> MissingCovers(const std::vector<GameInfo>& games);
void WriteWantedList(const std::vector<WantedCover>& wanted);
std::string WantedListPath();

// The shelf's own downloads. Off on the console, as PS5SX2's shelf (download_usb_only): there every cover
// comes from the prefetch, before the app asks for /data (main-boot.cpp). On by default for the host.
void SetShelfDownloads(bool on);
bool ShelfDownloads();

class CoverService
{
public:
	~CoverService() { Stop(); }
	// background: the helper downloads the covers (fe_coverworker.h): show each one as it lands, and tell the helper
	// which ones are around the selection
	void Start(const std::vector<GameInfo>& games, bool allow_download, bool background = false);
	void Stop();

	// The shelf, every frame: the selection (the worker loads around it) ...
	void SetFocus(int index) { m_focus = index; m_wake.notify_one(); }
	// ... and takes what is ready. Textures far from the focus are dropped to save memory and come back
	// from the disk cache when needed.
	void Collect(std::vector<CoverPtr>& slots, int keep_radius);
	// Forget game i's downloaded cover and fetch it again.
	void Refetch(int index);
	// 2.6: Square on the shelf: game i's card shows the next picture (NextArt), fetched when it isn't there (a "not on the
	// server" of before is asked again). Returns the choice now.
	// *need (optional): the picture chosen has to be downloaded.
	CoverArt CycleArt(int index, bool* saved, bool* need = nullptr);
	// The choice game i's card is for, and whether the server said it has none (the card shows the flyer then).
	CoverArt ArtOf(int index) const { return Art(index); }
	bool ArtMissing(int index) const;

	// For the status line.
	int Downloaded() const { return m_downloaded; }
	int ToDownload() const { return m_to_download; }
	bool Offline() const { return m_offline; }
	// The helper's downloads (background): covers left, and whether it is offline.
	int BackgroundLeft() const { return m_bg_left; }
	bool BackgroundOffline() const { return m_bg_offline; }

private:
	void Run();
	CoverPtr Load(int i, bool* downloaded);
	bool Download(int i, CoverArt art);
	std::string CachePath(int i) const;
	std::string CachePathFor(int i, CoverArt art) const; // (2.6: the choice read once, by Load)
	// No cover of its own, none beside the ROM, none downloaded, and no recent 404: a download is wanted.
	// Touches the disk: never called with m_lock held.
	bool NeedsDownload(int i) const;
	// Background mode, about once a second: reloads covers that landed, writes covers/priority.txt.
	void PollBackground(int focus);

	std::vector<GameInfo> m_games;
	bool m_allow_download = true;
	bool m_background = false;
	std::vector<uint8_t> m_placeholder; // the game's card is a placeholder (no picture yet), or not the picture chosen yet
	// 2.6: each game's CoverArt, read at Start (the worker stopped), changed by CycleArt (the shelf's thread) and read by the
	// worker: atomics, so no lock is needed around a path (CachePath)
	std::unique_ptr<std::atomic<uint8_t>[]> m_art;
	size_t m_art_count = 0;
	std::atomic<bool> m_prio_dirty{false}; // 2.6: a card's picture changed: covers/priority.txt is written again
	CoverArt Art(int i) const;
	std::map<int, long long> m_refetching; // Square in background mode: game -> its cover file's mtime then
	int m_prio_focus = -1;
	std::string m_last_prio;
	std::atomic<int> m_bg_left{0};
	std::atomic<bool> m_bg_offline{false};
	ps5::BigThread m_thread;
	std::mutex m_lock;
	std::condition_variable m_wake;
	std::atomic<bool> m_quit{false};
	std::atomic<int> m_focus{0};
	std::vector<uint8_t> m_state; // 0 to load, 1 loading, 2 loaded (resident on the shelf)
	std::vector<uint8_t> m_fetched; // download tried this session
	std::deque<std::pair<int, CoverPtr>> m_ready;
	std::atomic<int> m_downloaded{0}, m_to_download{0};
	std::atomic<bool> m_offline{false};
	Http m_http;
};
} // namespace fe
