// FBNeo PS5 frontend: covers (fe_covers.h).
// SPDX-License-Identifier: MIT

#include "fe_covers.h"

#include "fe_coverworker.h"
#include "fe_text.h"

#include "OrbisPaths.h"
#include "ProsperoCrash.h"

#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <mutex>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
// a cover is a few hundred pixels: a bigger image (a broken or hostile file) is refused before stb_image
// allocates for it (its default limit, 2^24 pixels a side, would let one PNG ask for gigabytes)
#define STBI_MAX_DIMENSIONS 8192
#include "third_party/stb_image.h"

#define STB_IMAGE_RESIZE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_STATIC
#include "third_party/stb_image_resize2.h"

namespace fe
{
namespace
{
constexpr int kLoadRadius = 12; // textures kept around the selection
constexpr long kMissingRetrySeconds = 30L * 24 * 3600;

// the status line's counter: the worker counts down, Refetch (another thread) up
void DecrementToZero(std::atomic<int>& a)
{
	int v = a.load();
	while (v > 0 && !a.compare_exchange_weak(v, v - 1))
	{
	}
}

// ${kind}: Named_Boxarts (the flyers), then Named_Snaps (a picture of the game) when there is no flyer
const char* const kDefaultUrl =
	"https://raw.githubusercontent.com/libretro-thumbnails/${repo}/master/${kind}/${name}.png";

std::string CoverUrlTemplate()
{
	const char* env = getenv("FBNEO_COVER_URL"); // the host tests point this at a local server
	return env && *env ? env : kDefaultUrl;
}

bool ReadFile(const std::string& path, std::vector<uint8_t>& out)
{
	FILE* f = fopen(path.c_str(), "rb");
	if (!f)
		return false;
	out.clear();
	uint8_t buf[65536];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
	{
		out.insert(out.end(), buf, buf + n);
		if (out.size() > (32u << 20))
			break;
	}
	fclose(f);
	return !out.empty();
}

bool WriteFileAtomic(const std::string& path, const std::vector<uint8_t>& data)
{
	const std::string tmp = path + ".part";
	FILE* f = fopen(tmp.c_str(), "wb");
	if (!f)
		return false;
	bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size(); // (an empty file: no fwrite of a null pointer)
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

bool NonEmptyFile(const std::string& path)
{
	struct stat st = {};
	return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
}

std::string FindWithExts(const std::string& base)
{
	static const char* const exts[] = {".png", ".jpg", ".jpeg", ".PNG", ".JPG"};
	for (const char* e : exts)
		if (NonEmptyFile(base + e))
			return base + e;
	return "";
}

// Square on the shelf: "<cover>.refetch" asks for the cover again. The cover itself stays where it is until a new
// one is saved over it (atomically), so a refetch that fails (offline, 404, no restart) never loses it.
std::string RefetchMarker(const std::string& cover)
{
	return cover.substr(0, cover.size() - 4) + ".refetch";
}

bool Exists(const std::string& path)
{
	struct stat st = {};
	return stat(path.c_str(), &st) == 0;
}

bool RecentlyMissing(const std::string& marker)
{
	struct stat st = {};
	if (stat(marker.c_str(), &st) != 0)
		return false;
	return time(nullptr) - st.st_mtime < kMissingRetrySeconds;
}

uint32_t Pack(int r, int g, int b)
{
	return 0xff000000u | (uint32_t(std::clamp(b, 0, 255)) << 16) | (uint32_t(std::clamp(g, 0, 255)) << 8) |
		   uint32_t(std::clamp(r, 0, 255));
}

// Row-major RGBA (h rows of w) -> a CoverTex with 3 levels, column-major.
std::shared_ptr<CoverTex> MakeTex(const uint32_t* rgba, int w, int h)
{
	auto tex = std::make_shared<CoverTex>();
	std::vector<uint32_t> level(rgba, rgba + size_t(w) * h);
	int lw = w, lh = h;
	uint64_t sr = 0, sg = 0, sb = 0;
	for (int l = 0; l < CoverTex::kLevels; l++)
	{
		tex->w[l] = lw;
		tex->h[l] = lh;
		tex->px[l].resize(size_t(lw) * lh);
		for (int y = 0; y < lh; y++)
			for (int x = 0; x < lw; x++)
				tex->px[l][size_t(x) * lh + y] = level[size_t(y) * lw + x];
		if (l + 1 == CoverTex::kLevels)
		{
			for (uint32_t p : level)
			{
				sr += p & 0xff;
				sg += (p >> 8) & 0xff;
				sb += (p >> 16) & 0xff;
			}
			const uint64_t n = std::max<uint64_t>(1, level.size());
			tex->average = Pack(int(sr / n), int(sg / n), int(sb / n));
			break;
		}
		// 2x2 box down
		const int nw = std::max(1, lw / 2), nh = std::max(1, lh / 2);
		std::vector<uint32_t> next(size_t(nw) * nh);
		for (int y = 0; y < nh; y++)
			for (int x = 0; x < nw; x++)
			{
				const uint32_t* r0 = &level[size_t(std::min(2 * y, lh - 1)) * lw];
				const uint32_t* r1 = &level[size_t(std::min(2 * y + 1, lh - 1)) * lw];
				const int x0 = std::min(2 * x, lw - 1), x1 = std::min(2 * x + 1, lw - 1);
				const uint32_t a = r0[x0], b = r0[x1], c = r1[x0], d = r1[x1];
				uint32_t out = 0xff000000u;
				for (int sh = 0; sh < 24; sh += 8)
				{
					const uint32_t v = (((a >> sh) & 0xff) + ((b >> sh) & 0xff) + ((c >> sh) & 0xff) + ((d >> sh) & 0xff) + 2) / 4;
					out |= v << sh;
				}
				next[size_t(y) * nw + x] = out;
			}
		level.swap(next);
		lw = nw;
		lh = nh;
	}
	return tex;
}

std::shared_ptr<CoverTex> Decode(const std::vector<uint8_t>& file)
{
	int w = 0, h = 0, comp = 0;
	stbi_uc* img = stbi_load_from_memory(file.data(), int(file.size()), &w, &h, &comp, 4);
	if (!img || w < 8 || h < 8)
	{
		if (img)
			stbi_image_free(img);
		return nullptr;
	}
	// level 0: kCoverTexH tall, the art's own aspect (kept between 0.5:1 and 1.6:1)
	const float aspect = std::clamp(float(w) / float(h), 0.5f, 1.6f);
	const int th = kCoverTexH;
	const int tw = int(std::lround(th * aspect)) & ~3;
	std::vector<uint32_t> out(size_t(tw) * th);
	stbir_resize_uint8_srgb(img, w, h, 0, reinterpret_cast<unsigned char*>(out.data()), tw, th, 0, STBIR_RGBA);
	stbi_image_free(img);
	for (uint32_t& p : out)
		p |= 0xff000000u; // covers are opaque
	return MakeTex(out.data(), tw, th);
}

std::shared_ptr<CoverTex> Placeholder(const GameInfo& g)
{
	const int w = 720, h = kCoverTexH;
	std::vector<uint32_t> px(size_t(w) * h);
	for (int y = 0; y < h; y++)
	{
		const float t = float(y) / h;
		const uint32_t c = Pack(int(52 - 30 * t), int(42 - 24 * t), int(96 - 52 * t));
		std::fill(px.begin() + size_t(y) * w, px.begin() + size_t(y + 1) * w, c);
	}
	// frame
	const uint32_t edge = Pack(150, 125, 255);
	for (int i = 0; i < 6; i++)
		for (int x = 0; x < w; x++)
		{
			px[size_t(i) * w + x] = edge;
			px[size_t(h - 1 - i) * w + x] = edge;
		}
	for (int y = 0; y < h; y++)
		for (int i = 0; i < 6; i++)
		{
			px[size_t(y) * w + i] = edge;
			px[size_t(y) * w + w - 1 - i] = edge;
		}
	// top right, an arcade control panel in brief: a light grey plate with a stick (ball top on a shaft) and two rows
	// of round buttons (plain shapes, neutral colours, no logo)
	{
		const uint32_t plate = Pack(198, 198, 208), ring = Pack(120, 120, 132), shaft = Pack(60, 60, 72),
					   ball = Pack(36, 36, 44), button = Pack(52, 52, 64), shine = Pack(150, 150, 165);
		auto disc = [&](int cx, int cy, int rad, uint32_t c) {
			for (int y = -rad; y <= rad; y++)
				for (int x = -rad; x <= rad; x++)
					if (x * x + y * y <= rad * rad)
						px[size_t(cy + y) * w + cx + x] = c;
		};
		// a rectangle with rounded corners
		auto box = [&](int left, int top, int right, int bottom, int r, uint32_t c) {
			for (int y = top; y <= bottom; y++)
				for (int x = left; x <= right; x++)
				{
					const int dx = x < left + r ? left + r - x : x > right - r ? x - (right - r) : 0;
					const int dy = y < top + r ? top + r - y : y > bottom - r ? y - (bottom - r) : 0;
					if (dx * dx + dy * dy <= r * r)
						px[size_t(y) * w + x] = c;
				}
		};
		box(w - 240, 44, w - 30, 114, 10, plate);
		// the stick: its base, the shaft, the ball top
		const int sx = w - 205;
		disc(sx, 98, 11, ring);
		box(sx - 3, 66, sx + 3, 98, 0, shaft);
		disc(sx, 62, 14, ball);
		disc(sx - 5, 57, 4, shine);
		// six buttons, two rows of three
		for (int cy : {66, 96})
			for (int cx : {w - 150, w - 110, w - 70})
			{
				disc(cx, cy, 12, button);
				disc(cx - 4, cy - 4, 3, shine);
			}
	}

	Canvas canvas{px.data(), w, h, w};
	// the title, word-wrapped, up to 4 lines
	std::vector<std::string> lines;
	std::string cur;
	size_t pos = 0;
	const std::string& t = g.title;
	while (pos <= t.size())
	{
		size_t sp = t.find(' ', pos);
		if (sp == std::string::npos)
			sp = t.size();
		const std::string word = t.substr(pos, sp - pos);
		const std::string tryline = cur.empty() ? word : cur + " " + word;
		if (!cur.empty() && TextWidth(tryline.c_str(), 5) > w - 80)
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
	if (lines.size() > 4)
	{
		lines.resize(4);
		lines[3] = FitText(lines[3] + "...", 5, w - 80);
	}
	// y is each line's top: the first line stays below the panel (top right, down to y 114), so a title of two or
	// more lines is moved down rather than drawn over it
	int y = std::max(162, 190 - int(lines.size()) * 28);
	for (const std::string& l : lines)
	{
		const std::string fit = FitText(l, 5, w - 80);
		DrawTextOn(canvas, (w - TextWidth(fit.c_str(), 5)) / 2, y, fit.c_str(), 5, Pack(240, 240, 250));
		y += 58;
	}
	std::string sub = g.board.empty() ? Info(g.system).name : g.board;
	for (char& c : sub)
		c = char(toupper(uint8_t(c)));
	DrawTextOn(canvas, (w - TextWidth(sub.c_str(), 3)) / 2, h - 80, sub.c_str(), 3, Pack(170, 160, 210));
	auto tex = MakeTex(px.data(), w, h);
	tex->source = "placeholder";
	return tex;
}
} // namespace

// ---- 2.6 (fbneo-ps5#9): the picture each set's card shows (covers/art.txt) ---------------------------------------------
namespace
{
std::mutex g_art_lock;
bool g_art_loaded = false;
std::map<std::string, CoverArt> g_art; // the sets with a choice other than the flyer

std::string ArtListPath()
{
	return OrbisDir("covers") + "/art.txt";
}

const char* ArtWord(CoverArt a)
{
	return a == CoverArt::Title ? "title" : a == CoverArt::Snap ? "snap" : "flyer";
}

// A set's name as art.txt keeps it: one word (FBNeo's names are lowercase letters, digits and underscores)
bool ArtKey(const std::string& set)
{
	if (set.empty() || set.size() > 64)
		return false;
	for (char c : set)
		if (c <= ' ' || c == 0x7f)
			return false;
	return true;
}

void LoadArtLocked()
{
	if (g_art_loaded)
		return;
	g_art_loaded = true;
	FILE* f = fopen(ArtListPath().c_str(), "r");
	if (!f)
		return;
	char line[256];
	while (fgets(line, sizeof(line), f))
	{
		char set[128] = {}, word[16] = {};
		if (sscanf(line, "%127s %15s", set, word) != 2 || !ArtKey(set))
			continue;
		if (strcmp(word, "title") == 0)
			g_art[set] = CoverArt::Title;
		else if (strcmp(word, "snap") == 0)
			g_art[set] = CoverArt::Snap;
	}
	fclose(f);
	OrbisLog("[covers] %zu set(s) with a title screen or a screenshot for a cover (art.txt)", g_art.size());
}
} // namespace

const char* CoverArtName(CoverArt a)
{
	switch (a)
	{
		case CoverArt::Title: return "Title screen";
		case CoverArt::Snap: return "Screenshot";
		default: return "Flyer";
	}
}

CoverArt ArtFor(const std::string& set)
{
	std::lock_guard<std::mutex> lock(g_art_lock);
	LoadArtLocked();
	const auto it = g_art.find(set);
	return it == g_art.end() ? CoverArt::Flyer : it->second;
}

CoverArt NextArt(const std::string& set, bool* saved)
{
	std::lock_guard<std::mutex> lock(g_art_lock);
	LoadArtLocked();
	const auto it = g_art.find(set);
	const CoverArt now = it == g_art.end() ? CoverArt::Flyer : it->second;
	const CoverArt next = CoverArt((int(now) + 1) % int(CoverArt::Count));
	if (!ArtKey(set))
	{
		if (saved)
			*saved = false;
		return now;
	}
	if (next == CoverArt::Flyer)
		g_art.erase(set);
	else
		g_art[set] = next;
	// written whole on each change (a .part, then renamed over the old one), sorted, so it is easy to edit by hand
	std::string text = "# FBNeo PS5: the picture a game's card shows, when it isn't the flyer (Square on the shelf)\n";
	for (const auto& a : g_art)
		text += a.first + " " + ArtWord(a.second) + "\n";
	OrbisMkdirs(OrbisDir("covers"));
	const bool ok = WriteFileAtomic(ArtListPath(), std::vector<uint8_t>(text.begin(), text.end()));
	if (saved)
		*saved = ok;
	OrbisLog("[covers] %s: %s%s", set.c_str(), ArtWord(next), ok ? "" : " (art.txt could not be written)");
	return next;
}

std::string ThumbnailName(const std::string& nointro)
{
	std::string s = nointro;
	for (char& c : s)
		if (strchr("&*/:`<>?\\|\"", c))
			c = '_';
	return s;
}

namespace
{
std::atomic<bool> g_shelf_downloads{true};
}

void SetShelfDownloads(bool on)
{
	g_shelf_downloads = on;
}

bool ShelfDownloads()
{
	return g_shelf_downloads;
}

namespace
{
std::string OneUrl(const GameInfo& g, const char* kind, const std::string& name)
{
	std::string url = CoverUrlTemplate();
	size_t p = url.find("${repo}");
	if (p != std::string::npos)
		url.replace(p, 7, Info(g.system).thumbs);
	p = url.find("${kind}");
	if (p != std::string::npos)
		url.replace(p, 7, kind);
	p = url.find("${name}");
	if (p != std::string::npos)
		url.replace(p, 7, UrlEncode(ThumbnailName(name)));
	return url;
}
} // namespace

std::string CoverUrlFor(const GameInfo& g, CoverArt art)
{
	// libretro-thumbnails has flyers for most parent sets and few clones: the set's, its parent's, then a
	// screenshot of either (tab-separated: FetchCoverUrl tries them in order). 2.6: a title screen or a screenshot chosen
	// for the card: the set's, then its parent's.
	std::vector<std::string> urls;
	auto add = [&](const char* kind, const std::string& name) {
		if (name.empty())
			return;
		const std::string u = OneUrl(g, kind, name);
		if (std::find(urls.begin(), urls.end(), u) == urls.end())
			urls.push_back(u);
	};
	if (art == CoverArt::Title)
	{
		add("Named_Titles", g.nointro);
		add("Named_Titles", g.parent_title);
	}
	else if (art == CoverArt::Snap)
	{
		add("Named_Snaps", g.nointro);
		add("Named_Snaps", g.parent_title);
	}
	else
	{
		add("Named_Boxarts", g.nointro);
		add("Named_Boxarts", g.parent_title);
		add("Named_Snaps", g.nointro);
		add("Named_Snaps", g.parent_title);
	}
	std::string out;
	for (const std::string& u : urls)
		out += (out.empty() ? "" : "\t") + u;
	return out;
}

std::string OwnCover(const GameInfo& g)
{
	// your own: covers/<system folder>/<ROM name>.png|jpg, or covers/<ROM name>.png|jpg
	const std::string covers = OrbisDir("covers");
	std::string own = FindWithExts(covers + "/" + Info(g.system).folder + "/" + g.file_base);
	if (own.empty())
		own = FindWithExts(covers + "/" + g.file_base);
	return own;
}

std::string CoverFileFor(const GameInfo& g, CoverArt art)
{
	const char* folder = art == CoverArt::Title ? kTitleFolder : art == CoverArt::Snap ? kSnapFolder : Info(g.system).folder;
	return std::string(folder) + "/" + ThumbnailName(g.nointro) + ".png";
}

std::string WantedListPath()
{
	return OrbisDir("covers") + "/wanted.txt";
}

std::vector<WantedCover> MissingCovers(const std::vector<GameInfo>& games)
{
	std::vector<WantedCover> out;
	const std::string covers = OrbisDir("covers");
	for (const GameInfo& g : games)
	{
		if (g.nointro.empty())
			continue;
		const std::string file = CoverFileFor(g);
		const std::string cache = covers + "/" + file;
		if (!Exists(RefetchMarker(cache)) &&
			(NonEmptyFile(cache) || RecentlyMissing(cache.substr(0, cache.size() - 4) + ".missing")))
			continue;
		const std::string own = OwnCover(g);
		if (!own.empty() && own != cache)
			continue; // your own cover (a ROM named as its official name shares the downloaded cover's file)
		const std::string dir = g.path.substr(0, g.path.find_last_of('/'));
		if (!g.on_network && !FindWithExts(dir + "/" + g.file_base).empty())
			continue; // a cover beside the ROM (not looked for on a share: see Load)
		bool dup = false;
		for (const WantedCover& w : out)
			dup = dup || w.file == file;
		if (!dup)
			out.push_back({file, CoverUrlFor(g)});
	}
	// 2.6: the title screens and screenshots chosen for a card (the flyer above stays wanted: the card shows it meanwhile)
	for (const GameInfo& g : games)
	{
		const CoverArt art = g.nointro.empty() ? CoverArt::Flyer : ArtFor(g.file_base);
		if (art == CoverArt::Flyer)
			continue;
		const std::string file = CoverFileFor(g, art);
		const std::string path = covers + "/" + file;
		if (!Exists(RefetchMarker(path)) && (NonEmptyFile(path) || RecentlyMissing(path.substr(0, path.size() - 4) + ".missing")))
			continue;
		bool dup = false;
		for (const WantedCover& w : out)
			dup = dup || w.file == file;
		if (!dup)
			out.push_back({file, CoverUrlFor(g, art)});
	}
	return out;
}

void WriteWantedList(const std::vector<WantedCover>& wanted)
{
	std::string text;
	for (const WantedCover& w : wanted)
		text += w.file + "\t" + w.url + "\n";
	WriteFileAtomic(WantedListPath(), std::vector<uint8_t>(text.begin(), text.end()));
	OrbisLog("[covers] wanted list: %zu cover(s) for the next prefetch", wanted.size());
}

CoverArt CoverService::Art(int i) const
{
	return i >= 0 && size_t(i) < m_art_count ? CoverArt(m_art[size_t(i)].load()) : CoverArt::Flyer;
}

std::string CoverService::CachePath(int i) const
{
	return CachePathFor(i, Art(i));
}

std::string CoverService::CachePathFor(int i, CoverArt art) const
{
	const GameInfo& g = m_games[size_t(i)];
	if (g.nointro.empty())
		return "";
	return OrbisDir("covers") + "/" + CoverFileFor(g, art);
}

bool CoverService::ArtMissing(int i) const
{
	if (i < 0 || size_t(i) >= m_games.size() || Art(i) == CoverArt::Flyer)
		return false;
	const std::string cache = CachePath(i);
	return !cache.empty() && !NonEmptyFile(cache) && RecentlyMissing(cache.substr(0, cache.size() - 4) + ".missing");
}

bool CoverService::NeedsDownload(int i) const
{
	const GameInfo& g = m_games[size_t(i)];
	const std::string cache = CachePath(i);
	if (cache.empty())
		return false;
	if (Art(i) != CoverArt::Flyer)
	{
		// 2.6: a title screen or a screenshot chosen for the card: your own cover doesn't stand for it
		if (Exists(RefetchMarker(cache)))
			return true;
		return !NonEmptyFile(cache) && !RecentlyMissing(cache.substr(0, cache.size() - 4) + ".missing");
	}
	const std::string own = OwnCover(g);
	if (!own.empty() && own != cache)
		return false; // your own cover, named after the ROM (not the downloaded one, when the names are the same)
	const std::string dir = g.path.substr(0, g.path.find_last_of('/'));
	if (!g.on_network && !FindWithExts(dir + "/" + g.file_base).empty())
		return false; // a picture beside the ROM is used before a download (not looked for on a share: see Load)
	if (Exists(RefetchMarker(cache)))
		return true; // asked for again (Square)
	return !NonEmptyFile(cache) && !RecentlyMissing(cache.substr(0, cache.size() - 4) + ".missing");
}

void CoverService::Start(const std::vector<GameInfo>& games, bool allow_download, bool background)
{
	Stop();
	m_games = games;
	m_allow_download = allow_download;
	m_background = background && !allow_download;
	m_placeholder.assign(games.size(), 0);
	m_art.reset(new std::atomic<uint8_t>[games.size() ? games.size() : 1]);
	m_art_count = games.size();
	for (size_t i = 0; i < games.size(); i++)
		m_art[i] = uint8_t(games[i].nointro.empty() ? CoverArt::Flyer : ArtFor(games[i].file_base));
	m_refetching.clear();
	m_prio_focus = -1;
	m_last_prio.clear();
	m_bg_left = 0;
	m_bg_offline = false;
	m_quit = false;
	m_state.assign(games.size(), 0);
	m_fetched.assign(games.size(), 0);
	m_ready.clear();
	m_downloaded = 0;
	int need = 0;
	if (allow_download)
		for (size_t i = 0; i < games.size(); i++)
			need += NeedsDownload(int(i)) ? 1 : 0;
	m_to_download = need;
	OrbisLog("[covers] %zu game(s), %d cover(s) to download%s", games.size(), need,
		allow_download ? "" : m_background ? " (the helper downloads them in the background)" : " (downloads off)");
	m_thread = ps5::BigThread([this] { Run(); }, 8 * 1024 * 1024);
	if (!m_thread.joinable())
		OrbisLog("[covers] no thread for the covers (the system refused it): none are loaded this time"); // 2.2
}

void CoverService::Stop()
{
	if (!m_thread.joinable())
		return;
	m_quit = true;
	m_http.Abort();
	m_wake.notify_all();
	m_thread.join();
	m_http.Term();
}

void CoverService::Collect(std::vector<CoverPtr>& slots, int keep_radius)
{
	if (slots.size() != m_games.size())
		slots.assign(m_games.size(), nullptr);
	std::lock_guard<std::mutex> lock(m_lock);
	while (!m_ready.empty())
	{
		auto& r = m_ready.front();
		if (r.first >= 0 && size_t(r.first) < slots.size())
			slots[size_t(r.first)] = r.second;
		m_ready.pop_front();
	}
	const int focus = m_focus;
	for (size_t i = 0; i < slots.size(); i++)
		if (slots[i] && std::abs(int(i) - focus) > keep_radius)
		{
			slots[i] = nullptr;
			if (m_state[i] == 2)
				m_state[i] = 0;
		}
}

void CoverService::Refetch(int i)
{
	if (i < 0 || size_t(i) >= m_games.size())
		return;
	const std::string cache = CachePath(i);
	if (cache.empty())
		return;
	// the cover stays: the marker asks for it again (here, or through the prefetch at the next start)
	if (FILE* f = fopen(RefetchMarker(cache).c_str(), "w"))
		fclose(f);
	unlink((cache.substr(0, cache.size() - 4) + ".missing").c_str());
	if (NeedsDownload(i))
		m_to_download++;
	struct stat st = {};
	const long long mtime = stat(cache.c_str(), &st) == 0 ? (long long)st.st_mtime : -1;
	std::lock_guard<std::mutex> lock(m_lock);
	m_fetched[size_t(i)] = 0;
	if (m_state[size_t(i)] == 2)
		m_state[size_t(i)] = 0;
	if (m_background)
		m_refetching[i] = mtime; // the helper's new file replaces the card when it lands (PollBackground)
	m_wake.notify_one();
}

CoverArt CoverService::CycleArt(int i, bool* saved, bool* need_out)
{
	if (saved)
		*saved = true;
	if (need_out)
		*need_out = false;
	if (i < 0 || size_t(i) >= m_games.size() || size_t(i) >= m_art_count || m_games[size_t(i)].nointro.empty())
		return CoverArt::Flyer;
	const CoverArt art = NextArt(m_games[size_t(i)].file_base, saved);
	m_art[size_t(i)] = uint8_t(art);
	const std::string cache = CachePath(i);
	// a "not on the server" seen before is asked again (Square forced a new try before 2.6 too); a picture already there is
	// shown as it is
	unlink((cache.substr(0, cache.size() - 4) + ".missing").c_str());
	const bool need = NeedsDownload(i);
	if (need_out)
		*need_out = need;
	if (need && m_allow_download)
		m_to_download++;
	struct stat st = {};
	const long long mtime = stat(cache.c_str(), &st) == 0 ? (long long)st.st_mtime : -1;
	std::lock_guard<std::mutex> lock(m_lock);
	m_fetched[size_t(i)] = 0;
	// loaded again: the card changes to the picture chosen (or the flyer, meanwhile); a load under way (state 1) is for the
	// choice before, and Run drops its result
	if (m_state[size_t(i)] != 0)
		m_state[size_t(i)] = 0;
	if (m_background && need)
	{
		m_refetching[i] = mtime; // the helper's file replaces the card when it lands (PollBackground)
		m_prio_dirty = true; // and it goes first: covers/priority.txt now, not when the selection moves
	}
	m_wake.notify_one();
	return art;
}

bool CoverService::Download(int i, CoverArt art)
{
	const GameInfo& g = m_games[size_t(i)];
	const std::string cache = CachePathFor(i, art);
	if (cache.empty())
		return false;
	const std::string marker = cache.substr(0, cache.size() - 4) + ".missing";
	if (m_offline || RecentlyMissing(marker))
		return false;
	const std::string url = CoverUrlFor(g, art);
	std::vector<uint8_t> data;
	FBNEO_STAGE(Cover, "http get cover");
	const int status = FetchCoverUrl(m_http, url, ThumbnailName(g.nointro), data);
	if (status == 200)
	{
		OrbisMkdirs(cache.substr(0, cache.find_last_of('/')));
		if (WriteFileAtomic(cache, data))
		{
			unlink(RefetchMarker(cache).c_str()); // the new cover is in place
			m_downloaded++;
			return true;
		}
		OrbisLog("[covers] can't write %s", cache.c_str());
		return false;
	}
	if (status == 404)
	{
		unlink(RefetchMarker(cache).c_str()); // the server has none: the cover there (if any) stays
		FILE* f = fopen(marker.c_str(), "w");
		if (f)
		{
			fprintf(f, "%s\n", url.c_str());
			fclose(f);
		}
	}
	if (status == -1 && m_http.Offline())
		m_offline = true;
	return false;
}

CoverPtr CoverService::Load(int i, bool* downloaded)
{
	const GameInfo& g = m_games[size_t(i)];
	*downloaded = false;
	struct Cand
	{
		std::string path;
		const char* source;
		int art; // the CoverArt it is (0: the flyer's pictures)
	};
	std::vector<Cand> cands;
	const CoverArt art = Art(i);
	const int art_n = art == CoverArt::Flyer ? 0 : int(art);
	// the flyer's pictures: your own, beside the ROM, the download
	auto add_flyer = [&]() {
		const std::string manual = OwnCover(g);
		if (!manual.empty())
			cands.push_back({manual, "manual", 0});
		const std::string dir = g.path.substr(0, g.path.find_last_of('/'));
		// not beside a game on a share: this thread would make network calls while Settings may reload the shares (netfs
		// reloads only when no other call is running); the covers of network games are kept on the console
		const std::string beside = g.on_network ? std::string() : FindWithExts(dir + "/" + g.file_base);
		if (!beside.empty())
			cands.push_back({beside, "beside", 0});
		const std::string flyer = g.nointro.empty() ? std::string() : OrbisDir("covers") + "/" + CoverFileFor(g);
		if (!flyer.empty() && NonEmptyFile(flyer))
			cands.push_back({flyer, "cache", 0});
	};
	const std::string cache = CachePathFor(i, art); // the picture chosen (the flyer's file, unless a title screen or a screenshot)
	if (art == CoverArt::Flyer)
		add_flyer();
	else if (!cache.empty() && NonEmptyFile(cache))
		cands.push_back({cache, art == CoverArt::Title ? "title" : "snap", art_n});
	bool try_download = false;
	const bool want = art == CoverArt::Flyer ? (cands.empty() || (NonEmptyFile(cache) && NeedsDownload(i))) : NeedsDownload(i);
	if (want && m_allow_download)
	{
		std::lock_guard<std::mutex> lock(m_lock); // Refetch (the shelf's thread) writes m_fetched too
		try_download = !m_fetched[size_t(i)];
		m_fetched[size_t(i)] = 1;
	}
	if (try_download)
	{
		const bool counted = NeedsDownload(i);
		if (Download(i, art))
		{
			cands.insert(cands.begin(), {cache, "download", art_n});
			*downloaded = true;
		}
		if (counted)
			DecrementToZero(m_to_download);
	}
	if (art != CoverArt::Flyer)
		add_flyer(); // 2.6: the flyer while the picture chosen isn't there
	for (const Cand& c : cands)
	{
		std::vector<uint8_t> file;
		if (!ReadFile(c.path, file))
			continue;
		FBNEO_STAGE(Cover, "decode image");
		auto tex = Decode(file);
		if (tex)
		{
			tex->real = true;
			tex->source = c.source;
			tex->art = c.art;
			return tex;
		}
		OrbisLog("[covers] can't decode %s", c.path.c_str());
	}
	return Placeholder(g);
}

void CoverService::Run()
{
	auto last_poll = std::chrono::steady_clock::now() - std::chrono::seconds(1);
	std::unique_lock<std::mutex> lock(m_lock);
	while (!m_quit)
	{
		const int focus = m_focus;
		int best = -1;
		for (int i = std::max(0, focus - kLoadRadius); i <= std::min(int(m_games.size()) - 1, focus + kLoadRadius); i++)
			if (m_state[size_t(i)] == 0 && (best < 0 || std::abs(i - focus) < std::abs(best - focus)))
				best = i;
		if (best >= 0)
		{
			m_state[size_t(best)] = 1;
			lock.unlock();
			static char st[48]; // one cover worker: a lasting buffer the crash handler can read
			snprintf(st, sizeof(st), "load cover %d/%zu", best, m_games.size());
			FBNEO_STAGE(Cover, st);
			bool dl = false;
			CoverPtr tex = Load(best, &dl);
			FBNEO_STAGE(Cover, "idle");
			lock.lock();
			if (m_state[size_t(best)] == 1)
			{
				m_ready.emplace_back(best, tex);
				m_state[size_t(best)] = 2;
				// (2.6: a card showing the flyer in place of the picture chosen is loaded again when that lands, as a
				// placeholder is)
				m_placeholder[size_t(best)] =
					tex && (!tex->real || (Art(best) != CoverArt::Flyer && tex->art != int(Art(best)))) ? 1 : 0;
			}
			continue;
		}
		// Everything near the selection is loaded: fetch the rest of the library to disk, nearest first.
		int fetch = -1;
		if (m_allow_download && !m_offline)
			for (size_t d = 0; d < m_games.size() && fetch < 0; d++)
				for (int sgn = -1; sgn <= 1 && fetch < 0; sgn += 2)
				{
					const long i = long(focus) + sgn * long(d);
					if (i < 0 || size_t(i) >= m_games.size() || m_fetched[size_t(i)])
						continue;
					m_fetched[size_t(i)] = 1;
					fetch = int(i);
				}
		if (fetch >= 0)
		{
			// the disk is looked at with the lock released (the shelf's thread takes it every frame)
			lock.unlock();
			if (NeedsDownload(fetch))
			{
				Download(fetch, Art(fetch));
				DecrementToZero(m_to_download);
			}
			lock.lock();
			continue;
		}
		if (m_background)
		{
			const auto now = std::chrono::steady_clock::now();
			if (now - last_poll >= std::chrono::milliseconds(1000))
			{
				last_poll = now;
				lock.unlock();
				PollBackground(focus);
				lock.lock();
				continue;
			}
		}
		m_wake.wait_for(lock, std::chrono::milliseconds(250));
	}
}

void CoverService::PollBackground(int focus)
{
	const int lo = std::max(0, focus - kLoadRadius), hi = std::min(int(m_games.size()) - 1, focus + kLoadRadius);
	// 1. covers the helper saved since: their placeholder cards are loaded again
	std::vector<int> cards;
	std::map<int, long long> refetching;
	{
		std::lock_guard<std::mutex> lock(m_lock);
		for (int i = lo; i <= hi; i++)
			if (m_state[size_t(i)] == 2 && m_placeholder[size_t(i)])
				cards.push_back(i);
		refetching = m_refetching;
	}
	std::vector<int> landed;
	for (int i : cards)
	{
		const std::string cache = CachePath(i);
		if (!cache.empty() && NonEmptyFile(cache))
			landed.push_back(i);
	}
	for (const auto& r : refetching)
	{
		// Square: a new file (another mtime) once the helper has it
		struct stat st = {};
		const std::string cache = CachePath(r.first);
		if (!cache.empty() && stat(cache.c_str(), &st) == 0 && st.st_size > 0 && (long long)st.st_mtime != r.second &&
			!Exists(RefetchMarker(cache)))
			landed.push_back(r.first);
	}
	if (!landed.empty())
	{
		std::lock_guard<std::mutex> lock(m_lock);
		for (int i : landed)
		{
			m_refetching.erase(i);
			if (m_state[size_t(i)] == 2)
			{
				m_state[size_t(i)] = 0;
				m_placeholder[size_t(i)] = 0;
			}
		}
	}
	// 2. the covers around the selection go first: covers/priority.txt, nearest first (2.6: and again when a card's picture
	// changed)
	if (focus != m_prio_focus || m_prio_dirty.exchange(false))
	{
		m_prio_focus = focus;
		std::string text;
		for (int d = 0; d <= kLoadRadius; d++)
			for (int sgn = -1; sgn <= 1; sgn += 2)
			{
				const int i = focus + sgn * d;
				if ((d == 0 && sgn > 0) || i < lo || i > hi || !NeedsDownload(i))
					continue;
				text += CoverFileFor(m_games[size_t(i)], Art(i)) + "\t" + CoverUrlFor(m_games[size_t(i)], Art(i)) + "\n";
			}
		if (text != m_last_prio)
		{
			m_last_prio = text;
			WriteFileAtomic(PriorityListPath(), std::vector<uint8_t>(text.begin(), text.end()));
		}
	}
	// 3. how far the helper got
	const CoverProgress p = ReadCoverProgress();
	m_bg_left = p.valid ? p.left : 0;
	m_bg_offline = p.valid && p.state == "offline";
}
} // namespace fe
