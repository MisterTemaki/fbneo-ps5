// Border pack tests (2.6, fbneo-ps5#8): PNG decode, finding the window, the backdrop and the rim, the lookup order (the set's
// own file, its parent's, the defaults) and the Select / Reselect / Release calls (frontend/fe_border.cpp, fe_borderimg.cpp,
// fe_borderfetch.cpp), the index of The Bezel Project's arcade names and the downloads. Ported from Genesis Plus GX PS5 2.1's
// tests (tests/test_border_pack.cpp, itself ported from Snes9x PS5 2.7's, pull request #3 by thatboialex), with FBNeo's ROM set
// names and its one folder, FBNeo/, in place of the Sega systems' folders and the cover matcher. The renderer and the systems'
// table are stand-ins below. Pictures are generated PNGs; the set names are real FBNeo sets and real names of the index.
// SPDX-License-Identifier: MIT

#include "fe_border.h"
#include "fe_borderfetch.h"
#include "fe_borderimg.h"
#include "fe_coverfetch.h"
#include "fe_games.h"
#include "fe_settings.h"

#include "OrbisPaths.h"
#include "ProsperoVideo.h"

#include <zlib.h>

#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <set>
#include <string>
#include <utility>
#include <vector>

// ---- stand-ins for what the border code calls ----
// BigThread arms the crash handler per thread; the host test has none.
namespace crashlog
{
void* ArmThread()
{
	return nullptr;
}
void DisarmThread(void*) {}
} // namespace crashlog

// g_shown is set before g_set_calls goes up, so a test that has seen the count may read the border (the download watcher sets
// it from its own thread).
namespace ps5video
{
std::shared_ptr<const Border> g_shown;
std::atomic<int> g_set_calls{0};
void SetBorder(std::shared_ptr<const Border> border)
{
	g_shown = std::move(border);
	g_set_calls++;
}
} // namespace ps5video

namespace fe
{
// The systems' table (fe_games.cpp): FBNeo's one system, whose folder the pack uses.
const SystemInfo& Info(System)
{
	static const SystemInfo arcade = {"arcade", "Arcade", "FBNeo_-_Arcade_Games", Family::All, "FBNeo"};
	return arcade;
}

// fe_coverfetch.cpp follows libretro-thumbnails' git links with it (fe_http.cpp); nothing here downloads.
std::string UrlEncode(const std::string& s)
{
	return s;
}
} // namespace fe

namespace
{
int g_failed = 0;
int g_checked = 0;
#define CHECK(cond, what)                                                                          \
	do                                                                                             \
	{                                                                                              \
		g_checked++;                                                                               \
		if (!(cond))                                                                               \
		{                                                                                          \
			g_failed++;                                                                            \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, what);                                  \
		}                                                                                          \
	} while (0)

using ps5video::Rect;
using fe::border::Image;

// ---- a PNG writer: just enough for the tests (filter 0, one IDAT) ----
struct Px
{
	uint8_t r, g, b, a;
};

void Be32(std::vector<uint8_t>& o, uint32_t v)
{
	for (int s = 24; s >= 0; s -= 8)
		o.push_back(uint8_t(v >> s));
}

void Chunk(std::vector<uint8_t>& o, const char* type, const std::vector<uint8_t>& data)
{
	Be32(o, uint32_t(data.size()));
	std::vector<uint8_t> body(type, type + 4);
	body.insert(body.end(), data.begin(), data.end());
	o.insert(o.end(), body.begin(), body.end());
	Be32(o, uint32_t(crc32(0, body.data(), uInt(body.size()))));
}

std::vector<uint8_t> Png(int w, int h, int depth, int ctype, const std::vector<uint8_t>& scan, const std::vector<uint8_t>& plte = {},
	const std::vector<uint8_t>& trns = {})
{
	std::vector<uint8_t> o = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
	std::vector<uint8_t> ihdr;
	Be32(ihdr, uint32_t(w));
	Be32(ihdr, uint32_t(h));
	ihdr.insert(ihdr.end(), {uint8_t(depth), uint8_t(ctype), 0, 0, 0});
	Chunk(o, "IHDR", ihdr);
	if (!plte.empty())
		Chunk(o, "PLTE", plte);
	if (!trns.empty())
		Chunk(o, "tRNS", trns);
	uLongf n = compressBound(uLong(scan.size()));
	std::vector<uint8_t> z(n);
	compress2(z.data(), &n, scan.data(), uLong(scan.size()), 1);
	z.resize(n);
	Chunk(o, "IDAT", z);
	Chunk(o, "IEND", {});
	return o;
}

template <class F> std::vector<uint8_t> PngRgba(int w, int h, F px, int depth = 8)
{
	std::vector<uint8_t> scan;
	for (int y = 0; y < h; y++)
	{
		scan.push_back(0);
		for (int x = 0; x < w; x++)
		{
			const Px p = px(x, y);
			for (uint8_t c : {p.r, p.g, p.b, p.a})
			{
				scan.push_back(c);
				if (depth == 16)
					scan.push_back(c);
			}
		}
	}
	return Png(w, h, depth, 6, scan);
}

template <class F> std::vector<uint8_t> PngRgb(int w, int h, F px)
{
	std::vector<uint8_t> scan;
	for (int y = 0; y < h; y++)
	{
		scan.push_back(0);
		for (int x = 0; x < w; x++)
		{
			const Px p = px(x, y);
			scan.insert(scan.end(), {p.r, p.g, p.b});
		}
	}
	return Png(w, h, 8, 2, scan);
}

// ---- the art: a frame with a clear window, a soft 2 pixel edge inside it, a soft ring outside it, one opaque corner ----
const Rect kWinA = {261, 21, 1398, 1038};
const Rect kWinB = {200, 40, 1500, 1000};
const Rect kWinC = {300, 60, 1300, 960};
const Rect kWinD = {100, 100, 1000, 700};

Px Art(const Rect& win, int x, int y)
{
	const bool in = x >= win.x && x < win.x + win.w && y >= win.y && y < win.y + win.h;
	if (in)
	{
		if (x == win.x && y == win.y)
			return {200, 100, 50, 255}; // a rounded corner of the glass, opaque
		const int d = std::min(std::min(x - win.x, win.x + win.w - 1 - x), std::min(y - win.y, win.y + win.h - 1 - y));
		if (d < 2)
			return {255, 255, 255, 10}; // the soft edge: counts as clear, still drawn over the picture
		return {0, 0, 0, 0};
	}
	const int dx = std::max(std::max(win.x - x, x - (win.x + win.w - 1)), 0);
	const int dy = std::max(std::max(win.y - y, y - (win.y + win.h - 1)), 0);
	if (std::max(dx, dy) <= 3)
		return {20, 30, 40, 128}; // the frame's own soft edge, outside the window
	return {200, 40, 40, 255};
}

std::vector<uint8_t> ArtPng(const Rect& win)
{
	return PngRgba(1920, 1080, [&](int x, int y) { return Art(win, x, y); });
}

// ---- files ----
std::string g_root;

void WriteBytes(const std::string& path, const std::vector<uint8_t>& b)
{
	FILE* f = fopen(path.c_str(), "wb");
	if (f)
	{
		if (!b.empty())
			fwrite(b.data(), 1, b.size(), f);
		fclose(f);
	}
}

void WriteText(const std::string& path, const std::string& text)
{
	WriteBytes(path, std::vector<uint8_t>(text.begin(), text.end()));
}

void Remove(const std::string& path)
{
	unlink(path.c_str());
}

bool SameRect(const Rect& a, const Rect& b)
{
	return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

// A ROM set as the library describes it: its name, its parent's for a clone.
fe::GameInfo Game(const char* set, const char* parent = "")
{
	fe::GameInfo g;
	g.file_base = set;
	g.parent = parent;
	g.clone = *parent != 0;
	g.path = std::string("/data/fbneo/roms/") + set + ".zip";
	g.ext = ".zip";
	g.system = fe::System::Arcade;
	return g;
}

// The shape of a picture (fe_border.h): 4:3 Fit by default.
fe::border::Shape ShapeOf(double aspect, int base_h = 224, ps5video::Scale scale = ps5video::Scale::Fit)
{
	fe::border::Shape s;
	s.valid = true;
	s.aspect = aspect;
	s.base_h = base_h;
	s.scale = scale;
	return s;
}

// ---- the tests ----
void TestDecode()
{
	using fe::border::DecodePng;
	Image img;
	std::string why;

	const std::vector<uint8_t> rgba = ArtPng(kWinA);
	CHECK(DecodePng(rgba.data(), rgba.size(), &img, &why), "an RGBA 1920x1080 PNG decodes");
	CHECK(img.w == 1920 && img.h == 1080 && img.px.size() == 1920u * 1080u, "decoded size");
	CHECK(img.px[0] == 0xff2828c8u, "pixel (0,0) is 0xAABBGGRR of the frame colour (200, 40, 40)");
	CHECK(img.px[size_t(540) * 1920 + 960] == 0u, "the centre is clear (alpha 0)");

	const std::vector<uint8_t> rgb = PngRgb(1920, 1080, [](int, int) { return Px{10, 20, 30, 0}; });
	CHECK(DecodePng(rgb.data(), rgb.size(), &img, &why), "an RGB PNG decodes");
	CHECK(img.px[12345] == (0xff000000u | (30u << 16) | (20u << 8) | 10u), "RGB gets alpha 255");

	// palette + tRNS, as The Bezel Project's files are: index 0 clear, 1 the frame, 2 half-clear white
	std::vector<uint8_t> scan;
	for (int y = 0; y < 1080; y++)
	{
		scan.push_back(0);
		for (int x = 0; x < 1920; x++)
			scan.push_back(x >= 261 && x < 1659 && y >= 21 && y < 1059 ? (x == 261 ? 2 : 0) : 1);
	}
	const std::vector<uint8_t> pal =
		Png(1920, 1080, 8, 3, scan, {0, 0, 0, 200, 40, 40, 255, 255, 255}, {0, 255, 128});
	CHECK(DecodePng(pal.data(), pal.size(), &img, &why), "a palette PNG with tRNS decodes");
	CHECK((img.px[size_t(540) * 1920 + 960] >> 24) == 0, "palette index 0 is clear through tRNS");
	CHECK((img.px[5] >> 24) == 255, "palette index 1 is opaque");
	CHECK((img.px[size_t(540) * 1920 + 261] >> 24) == 128, "palette index 2 has alpha 128");

	const std::vector<uint8_t> small = PngRgba(100, 100, [](int, int) { return Px{0, 0, 0, 0}; });
	CHECK(!DecodePng(small.data(), small.size(), &img, &why) && why.find("100 x 100") != std::string::npos,
		"a PNG that is not 1920x1080 is refused, naming its size");

	const std::vector<uint8_t> deep = PngRgba(1920, 1080, [](int, int) { return Px{0, 0, 0, 0}; }, 16);
	CHECK(!DecodePng(deep.data(), deep.size(), &img, &why) && why.find("16 bits") != std::string::npos, "16 bits per channel is refused");

	const std::vector<uint8_t> junk(300, 0x41);
	CHECK(!DecodePng(junk.data(), junk.size(), &img, &why) && why.find("not a PNG") != std::string::npos, "bytes that are no PNG are refused");
	CHECK(!DecodePng(junk.data(), 0, &img, &why) && why.find("empty") != std::string::npos, "an empty file is refused");

	std::vector<uint8_t> cut(rgba.begin(), rgba.begin() + long(rgba.size() / 2));
	CHECK(!DecodePng(cut.data(), cut.size(), &img, &why), "a truncated PNG is refused");
	CHECK(why.find("damaged") != std::string::npos, "and called damaged");

	std::vector<uint8_t> big(fe::border::kMaxFileBytes + 1, 0);
	CHECK(!DecodePng(big.data(), big.size(), &img, &why) && why.find("8 MiB") != std::string::npos, "a file over 8 MiB is refused");
}

void TestWindow()
{
	using fe::border::FindWindow;
	Image img;
	std::string why;
	Rect win = {};

	const std::vector<uint8_t> a = ArtPng(kWinA);
	fe::border::DecodePng(a.data(), a.size(), &img, &why);
	CHECK(FindWindow(img, &win, &why) && SameRect(win, kWinA), "the window is the bounding box of the clear region (261,21 1398x1038)");

	// a clear island far away and a clear diagonal that touches the window only at a corner are not part of it
	Image tricky = img;
	for (int y = 600; y < 610; y++)
		for (int x = 40; x < 50; x++)
			tricky.px[size_t(y) * 1920 + x] = 0;
	for (int k = 0; k < 10; k++)
		tricky.px[size_t(kWinA.y - k) * 1920 + size_t(kWinA.x - 1 - k)] = 0;
	CHECK(FindWindow(tricky, &win, &why) && SameRect(win, kWinA), "a clear island, and a diagonal-only link, do not widen the window");

	Image opaque = img;
	for (int y = 530; y < 550; y++)
		for (int x = 950; x < 970; x++)
			opaque.px[size_t(y) * 1920 + x] = 0xff000000u;
	CHECK(!FindWindow(opaque, &win, &why) && why.find("centre") != std::string::npos, "an opaque centre is refused");

	const std::vector<uint8_t> tiny = ArtPng({900, 500, 300, 200});
	Image t;
	fe::border::DecodePng(tiny.data(), tiny.size(), &t, &why);
	CHECK(!FindWindow(t, &win, &why) && why.find("too small") != std::string::npos, "a window under 480x270 is refused");

	// an upright game's bezel (The Bezel Project's vertical arcade bezels): a window taller than wide is a window
	const std::vector<uint8_t> upright = ArtPng({600, 0, 720, 1080});
	Image u;
	fe::border::DecodePng(upright.data(), upright.size(), &u, &why);
	CHECK(FindWindow(u, &win, &why) && SameRect(win, Rect{600, 0, 720, 1080}), "an upright window (720x1080) is found as it is");

	Image wrong;
	wrong.w = 100;
	wrong.h = 100;
	CHECK(!FindWindow(wrong, &win, &why), "an image of the wrong size is refused");

	CHECK(fe::border::WindowFits({0, 0, 1920, 1080}), "a window may be the whole surface");
	CHECK(fe::border::WindowFits({100, 50, 480, 270}), "480x270 is the smallest given window");
	CHECK(!fe::border::WindowFits({100, 50, 479, 270}), "a given window under 480 wide is refused");
	CHECK(!fe::border::WindowFits({100, 50, 480, 269}), "a given window under 270 high is refused");
	CHECK(!fe::border::WindowFits({1700, 0, 400, 400}), "a window past the right edge is refused");
	CHECK(!fe::border::WindowFits({0, 700, 400, 400}), "a window past the bottom edge is refused");
	CHECK(!fe::border::WindowFits({-1, 0, 400, 400}), "a window left of the surface is refused");
	CHECK(!fe::border::WindowFits({2147483600, 0, 480, 300}), "a window far past the right edge is refused (x + w would overflow)");
	CHECK(!fe::border::WindowFits({0, 2147483600, 480, 300}), "a window far below the surface is refused (y + h would overflow)");
	CHECK(!fe::border::WindowFits({100, 50, 2147483600, 300}), "a huge width is refused");
	CHECK(!fe::border::WindowFits({100, 50, 480, 2147483600}), "a huge height is refused");
}

void TestBuild()
{
	using fe::border::BuildBorder;
	Image img;
	std::string why;
	const std::vector<uint8_t> a = ArtPng(kWinA);
	fe::border::DecodePng(a.data(), a.size(), &img, &why);
	const auto b = BuildBorder(img, kWinA, &why);
	CHECK(b != nullptr, "a border is built");
	if (!b)
		return;
	CHECK(SameRect(b->window, kWinA), "the border keeps its window");
	CHECK(b->backdrop.size() == 1920u * 1080u, "the backdrop is the whole surface");
	CHECK(b->backdrop[0] == 0xff2828c8u, "an opaque frame pixel is itself, alpha 255");
	CHECK(b->backdrop[size_t(540) * 1920 + 960] == 0xff000000u, "a clear window pixel is black");
	// the frame's soft ring at (260, 500): colour (20,30,40) at alpha 128 on black
	CHECK(b->backdrop[size_t(500) * 1920 + 260] == 0xff140f0au, "a half-clear pixel outside the window is composited on black");
	// the soft edge inside the window: white at alpha 10 -> 10 on black, and it is a rim pixel
	const uint32_t edge = uint32_t(500) * 1920 + 262; // two in from the window's left edge: d = 1
	CHECK(b->backdrop[edge - 1] == 0xff0a0a0au, "a soft edge pixel inside the window is on black in the backdrop");

	size_t expected = 0;
	for (int y = kWinA.y; y < kWinA.y + kWinA.h; y++)
		for (int x = kWinA.x; x < kWinA.x + kWinA.w; x++)
			expected += Art(kWinA, x, y).a != 0;
	CHECK(b->rim.size() == expected && expected > 0, "the rim holds every window pixel with alpha 1..255");
	CHECK(std::is_sorted(b->rim.begin(), b->rim.end(), [](const ps5video::RimPixel& p, const ps5video::RimPixel& q) { return p.index < q.index; }),
		"the rim is sorted by index");
	const auto find = [&](uint32_t index) { return std::find_if(b->rim.begin(), b->rim.end(), [&](const ps5video::RimPixel& p) { return p.index == index; }); };
	const auto soft = find(edge - 1);
	CHECK(soft != b->rim.end() && soft->pre == 0x000a0a0au && soft->inv == 245u, "a soft edge pixel: colour times alpha, and 255 - alpha");
	const auto corner = find(uint32_t(kWinA.y) * 1920 + uint32_t(kWinA.x));
	CHECK(corner != b->rim.end() && corner->pre == 0x003264c8u && corner->inv == 0u, "an opaque corner of the glass is in the rim, inv 0");
	CHECK(find(uint32_t(540) * 1920 + 960) == b->rim.end(), "a clear pixel is not in the rim");
	CHECK(find(uint32_t(500) * 1920 + 260) == b->rim.end(), "a pixel outside the window is not in the rim");

	// art that covers most of the window is refused: it would cost frame time
	Image veil = img;
	for (uint32_t& p : veil.px)
		if ((p >> 24) == 0)
			p = 0x20000000u;
	CHECK(BuildBorder(veil, kWinA, &why) == nullptr && why.find("covered") != std::string::npos, "a window covered by art is refused");

	Image bad;
	bad.w = 10;
	bad.h = 10;
	CHECK(BuildBorder(bad, kWinA, &why) == nullptr, "an image of the wrong size builds nothing");
}

// ---- the window follows the aspect ratio ----
// The art for the fit tests: opaque margins that count their own pixels (red = x / 8, green = y / 5), the window of kWinA with
// kWinA's soft edge and one opaque corner, as Art() draws them.
Image GradientArt()
{
	Image img;
	img.w = 1920;
	img.h = 1080;
	img.px.resize(size_t(1920) * 1080);
	for (int y = 0; y < 1080; y++)
		for (int x = 0; x < 1920; x++)
		{
			Px p = Art(kWinA, x, y);
			if (p.a == 255 && !(x == kWinA.x && y == kWinA.y))
				p = {uint8_t(x / 8), uint8_t(y / 5), 90, 255};
			img.px[size_t(y) * 1920 + x] = uint32_t(p.a) << 24 | uint32_t(p.b) << 16 | uint32_t(p.g) << 8 | p.r;
		}
	return img;
}

bool Shaped(const Rect& w, int rw, int rh) // the window has the shape rw:rh, to a pixel of rounding
{
	return std::abs(w.w * rh - w.h * rw) <= std::max(rw, rh) * 2;
}

void TestFit()
{
	using namespace fe::border;
	std::string why;

	const double r43 = 4.0 / 3.0, r87 = 8.0 / 7.0, r169 = 16.0 / 9.0, r34 = 3.0 / 4.0;
	// where the window goes
	CHECK(SameRect(FitOpening(kWinA, r43), kWinA), "a window within 3% of 4:3 stays in 4:3 (1398x1038 is 1.347)");
	const Rect w87 = FitOpening(kWinA, r87);
	CHECK(SameRect(w87, Rect{367, 21, 1186, 1038}), "8:7: the height stays, the width follows (1186), the side margins grow in proportion");
	const Rect w169 = FitOpening(kWinA, r169);
	CHECK(SameRect(w169, Rect{104, 59, 1712, 963}), "16:9: the side margins shrink to 40% (261 -> 104), the height gives way (963)");
	CHECK(w169.x * 2 + w169.w == 1920 && std::abs(w169.y * 2 + w169.h - 1080) <= 1, "and the window of a centred frame stays centred");
	const Rect wb = FitOpening(kWinB, r43);
	CHECK(Shaped(wb, 4, 3) && wb.h == kWinB.h && (wb.w & 1) == 0, "a 3:2 window becomes 4:3 at the same height, even width");
	CHECK(SameRect(FitOpening({0, 0, 1920, 1080}, r43), Rect{240, 0, 1440, 1080}), "a window that fills the screen is centred when it narrows");
	CHECK(SameRect(FitOpening({0, 0, 1920, 1080}, r169), Rect{0, 0, 1920, 1080}), "and stays when it already has the shape");
	// an upright game (a vertical shooter's 3:4 picture, as the core reports it when TATE mode is off): an upright window
	const Rect w34 = FitOpening(kWinA, r34);
	CHECK(Shaped(w34, 3, 4) && w34.h == kWinA.h && std::abs(w34.x * 2 + w34.w - 1920) <= 1,
		"an upright 3:4 picture: an upright window of the same height, centred");
	// a 4:3 picture of any line count takes the 4:3 window; a square-pixel 320x224 picture (10:7) a wider one
	CHECK(SameRect(FitOpening(kWinA, 256.0 / 192), kWinA), "a 4:3 picture keeps a 4:3 window");
	CHECK(Shaped(FitOpening(kWinA, 320.0 / 224), 10, 7), "a 320x224 square-pixel picture gets a 10:7 window");
	CHECK(SameRect(FitOpening(kWinA, 0), kWinA) && SameRect(FitOpening(kWinA, 100), kWinA), "a ratio that makes no sense keeps the window");
	// Integer scale: the opening is the whole-multiple picture: 4x of a 224-line 4:3 picture is 1194x896
	CHECK(SameRect(IntegerOpening(kWinA, 224, r43), Rect{363, 92, 1194, 896}), "Integer scale: 1398x1038 becomes 1194x896 (4x of 224 lines at 4:3), centred");
	CHECK(SameRect(IntegerOpening(Rect{363, 92, 1194, 896}, 224, r43), Rect{363, 92, 1194, 896}), "a window that is 4x already stays");
	CHECK(SameRect(IntegerOpening(kWinA, 144, r43), Rect{288, 36, 1344, 1008}), "a 144-line picture: 7x, 1344x1008");
	CHECK(SameRect(IntegerOpening(kWinA, 192, r43), Rect{320, 60, 1280, 960}), "a 192-line picture: 5x, 1280x960");
	CHECK(SameRect(IntegerOpening(Rect{480, 270, 480, 270}, 224, r43), Rect{541, 285, 298, 224}), "a window that only fits 1x gets 298x224");
	CHECK(SameRect(IntegerOpening(Rect{480, 270, 300, 200}, 224, r43), Rect{480, 270, 300, 200}), "a window too small for 1x stays");
	// every window and shape ends up inside the surface, even, in shape (or untouched), and with margins that keep their proportions
	bool sane = true;
	for (const Rect& win : {kWinA, kWinB, kWinC, kWinD, Rect{0, 0, 1920, 1080}, Rect{480, 270, 960, 540}, Rect{100, 20, 1700, 960}})
		for (const std::pair<int, int>& ratio :
			{std::make_pair(4, 3), std::make_pair(8, 7), std::make_pair(16, 9), std::make_pair(10, 7), std::make_pair(3, 4)})
		{
			const Rect r = FitOpening(win, double(ratio.first) / ratio.second);
			const bool same = SameRect(r, win);
			const bool inside = r.x >= 0 && r.y >= 0 && r.w > 0 && r.h > 0 && r.x + r.w <= 1920 && r.y + r.h <= 1080;
			const int mw = 1920 - win.w, mh = 1080 - win.h;
			const bool kept = same || ((mw == 0 || std::abs(r.x * mw - win.x * (1920 - r.w)) <= mw) && (mh == 0 || std::abs(r.y * mh - win.y * (1080 - r.h)) <= mh));
			sane = sane && inside && (same || ((r.w & 1) == 0 && Shaped(r, ratio.first, ratio.second) && kept));
		}
	CHECK(sane, "FitOpening stays inside the surface, in shape, with the margins in proportion, for a range of windows");
	sane = true;
	for (const Rect& win : {kWinA, kWinB, kWinC, kWinD, Rect{0, 0, 1920, 1080}, Rect{480, 270, 960, 540}, Rect{100, 20, 1700, 960}, Rect{363, 92, 1194, 896}})
		for (const int lines : {144, 192, 224, 240})
		{
			const Rect r = IntegerOpening(win, lines, r43);
			const int k = r.h / lines;
			const int mw = 1920 - win.w, mh = 1080 - win.h;
			const bool inside = r.x >= 0 && r.y >= 0 && r.x + r.w <= 1920 && r.y + r.h <= 1080 && r.w <= win.w && r.h <= win.h;
			const bool kept = (mw == 0 || std::abs(r.x * mw - win.x * (1920 - r.w)) <= mw) && (mh == 0 || std::abs(r.y * mh - win.y * (1080 - r.h)) <= mh);
			sane = sane && inside && kept && k >= 1 && r.h == lines * k && r.w == (int(lines * k * r43 + 0.5) & ~1);
		}
	CHECK(sane, "IntegerOpening is a whole multiple of the picture inside the drawn window, with the margins in proportion, for a range of windows");

	// the art
	Image src = GradientArt();
	Image img = src;
	Rect win = kWinA;
	CHECK(FitToShape(&img, &win, Shape(), &why) && SameRect(win, kWinA) && img.px == src.px, "no shape: nothing is touched");
	CHECK(FitToShape(&img, &win, ShapeOf(r43), &why) && SameRect(win, kWinA) && img.px == src.px, "4:3 on a 4:3 window: nothing is touched");

	// 8:7: x changes (the side margins grow), y does not
	win = kWinA;
	CHECK(FitToShape(&img, &win, ShapeOf(r87), &why) && SameRect(win, w87), "8:7: the window is the new opening");
	Rect found = {};
	CHECK(FindWindow(img, &found, &why) && SameRect(found, w87), "and it is the clear hole the window search finds in the stretched art");
	const auto px = [&](int x, int y) { return img.px[size_t(y) * 1920 + x]; };
	const auto src_px = [&](int x, int y) { return src.px[size_t(y) * 1920 + x]; };
	CHECK(px(0, 0) == src_px(0, 0) && px(1919, 1079) == src_px(1919, 1079), "the panels keep their anchor corners: the left one from the top, the right one from the bottom");
	CHECK(px(w87.x - 1, 300) == src_px(kWinA.x - 1, 300), "the last column left of the window is the art's last column left of its window (no blend across the cut)");
	CHECK(px(w87.x + w87.w, 300) == src_px(kWinA.x + kWinA.w, 300), "and the first column right of the window likewise");
	// the left panel (237 px of art, 343 px in the result) is scaled up evenly: x = 200, y = 300 show the art at (138.0, 207.1)
	// (red counts x / 8, green y / 5); a panel squeezed to the height would show y = 300
	CHECK(std::abs(int(px(200, 300) & 0xff) - 17) <= 1 && std::abs(int((px(200, 300) >> 8) & 0xff) - 41) <= 1,
		"the side panel is scaled up evenly and cropped to the height, not stretched sideways");
	bool rim_same = true;
	for (int y = 0; y < 1080; y++)
		for (int i = 0; i < 24; i++)
			rim_same = rim_same && px(w87.x - 24 + i, y) == src_px(kWinA.x - 24 + i, y) &&
					   px(w87.x + w87.w + i, y) == src_px(kWinA.x + kWinA.w + i, y);
	CHECK(rim_same, "the 24 px rim along the window is the art as drawn, top to bottom");
	bool corner_same = true;
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++)
			corner_same = corner_same && px(w87.x + x, w87.y + y) == src_px(kWinA.x + x, kWinA.y + y);
	CHECK(corner_same && px(w87.x, w87.y) == 0xff3264c8u, "the 64x64 corner of the window is copied as drawn, the opaque corner pixel with it");
	const auto b87 = BuildBorder(img, win, &why);
	CHECK(b87 && SameRect(b87->window, w87) && b87->rim.size() > 0, "the stretched art builds into a border with the new window");

	// 16:9: both axes change; the window is still found, the corner is still as drawn
	img = src;
	win = kWinA;
	CHECK(FitToShape(&img, &win, ShapeOf(r43, 224, ps5video::Scale::Stretch), &why) && SameRect(win, w169), "16:9: the window is the new opening");
	CHECK(FindWindow(img, &found, &why) && SameRect(found, w169), "and it is the clear hole the window search finds");
	corner_same = true;
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++)
			corner_same = corner_same && px(w169.x + x, w169.y + y) == src_px(kWinA.x + x, kWinA.y + y);
	CHECK(corner_same, "the corner is as drawn");
	CHECK((px(0, 0) & 0x00ffffff) == (src_px(0, 0) & 0x00ffffff), "the outer corner of the frame is the art's");
	bool outer_same = true; // the margins shrink (261 -> 104): the panel is its outer part, as drawn, not squeezed
	for (int y = 0; y < 1080; y++)
		for (int x = 0; x < 80; x++)
			outer_same = outer_same && px(x, y) == src_px(x, y) && px(1919 - x, y) == src_px(1919 - x, y);
	CHECK(outer_same, "a margin that shrinks shows the outer part of its panel as drawn");
	CHECK(BuildBorder(img, win, &why) != nullptr, "the 16:9 art builds into a border");

	// an upright picture: the side margins grow (the window narrows to 3:4), the art is found again with its corner as drawn
	img = src;
	win = kWinA;
	CHECK(FitToShape(&img, &win, ShapeOf(r34), &why) && SameRect(win, w34), "3:4: the window is the new, upright opening");
	CHECK(FindWindow(img, &found, &why) && SameRect(found, w34), "and it is the clear hole the window search finds");
	corner_same = true;
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++)
			corner_same = corner_same && px(w34.x + x, w34.y + y) == src_px(kWinA.x + x, kWinA.y + y);
	CHECK(corner_same && BuildBorder(img, win, &why) != nullptr, "the corner is as drawn, and the upright art builds into a border");

	// Integer scale: the window is 1194x896; both axes shrink, so the margins stretch (4.4x tall at the top and bottom)
	img = src;
	win = kWinA;
	const Rect wint = {363, 92, 1194, 896};
	CHECK(FitToShape(&img, &win, ShapeOf(r43, 224, ps5video::Scale::Integer), &why) && SameRect(win, wint), "Integer scale: the window is the whole-multiple picture");
	CHECK(FindWindow(img, &found, &why) && SameRect(found, wint), "and it is the clear hole the window search finds in the stretched art");
	CHECK(px(0, 0) == src_px(0, 0) && px(1919, 1079) == src_px(1919, 1079), "the outer corners of the frame are the art's");
	CHECK(px(wint.x - 1, 300) == src_px(kWinA.x - 1, 300) && px(wint.x + wint.w, 300) == src_px(kWinA.x + kWinA.w, 300), "no blend across the cut at the sides");
	corner_same = true;
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++)
			corner_same = corner_same && px(wint.x + x, wint.y + y) == src_px(kWinA.x + x, kWinA.y + y);
	CHECK(corner_same, "the corner of the window is as drawn");
	CHECK(BuildBorder(img, win, &why) != nullptr, "the Integer art builds into a border");
	img = src;
	win = wint;
	CHECK(FitToShape(&img, &win, ShapeOf(r43, 224, ps5video::Scale::Integer), &why) && SameRect(win, wint) && img.px == src.px, "a window that is the whole multiple already: nothing is touched");

	// a window given by hand, an RGB picture (no hole of its own): punched, then stretched with its window
	Image rgb;
	rgb.w = 1920;
	rgb.h = 1080;
	rgb.px.assign(size_t(1920) * 1080, 0xff804020u);
	const Rect given = {300, 100, 1200, 800};
	PunchWindow(&rgb, given);
	win = given;
	CHECK(FitToShape(&rgb, &win, ShapeOf(r87), &why) && Shaped(win, 8, 7) && FindWindow(rgb, &found, &why) && SameRect(found, win),
		"a window from an .ini is stretched too, and found again in the result");

	// a window that touches the edge has no margin to stretch: the surface still ends up with a hole of the new shape
	Image full;
	full.w = 1920;
	full.h = 1080;
	full.px.assign(size_t(1920) * 1080, 0);
	win = {0, 0, 1920, 1080};
	CHECK(FitToShape(&full, &win, ShapeOf(r43), &why) && SameRect(win, Rect{240, 0, 1440, 1080}), "a full-screen window narrows to 4:3, centred");

	Image wrong;
	wrong.w = 10;
	wrong.h = 10;
	win = kWinA;
	CHECK(!RefitImage(&wrong, kWinA, w87, &why), "an image of the wrong size is refused");
}

// ---- the pack: borders/default.png and borders/FBNeo/<set>.png ----
void MakePack(const std::string& root)
{
	mkdir((root + "/borders").c_str(), 0777);
	mkdir((root + "/borders/FBNeo").c_str(), 0777);
}

void ClearPack(const std::string& pack)
{
	const std::string games = pack + "/FBNeo";
	if (FILE* p = popen(("rm -rf '" + games + "' '" + pack + "/default.png' '" + pack + "/default.ini' '" + pack + "/escape.png'").c_str(), "r"))
		pclose(p);
	mkdir(games.c_str(), 0777);
}

// Street Fighter II' - Hyper Fighting (sf2hf) and its clone sf2hfub: the index has the parent's bezel and not the clone's.
const char* const kClone = "sf2hfub";
const char* const kParent = "sf2hf";

void TestChoose()
{
	using fe::border::Choose;
	const std::string pack = g_root + "/borders";
	const std::string games = pack + "/FBNeo/";
	ClearPack(pack);

	const std::vector<uint8_t> png_a = ArtPng(kWinA), png_b = ArtPng(kWinB), png_c = ArtPng(kWinC), png_d = ArtPng(kWinD);
	const fe::GameInfo clone = Game(kClone, kParent), parent = Game(kParent);

	// nothing in the pack: the built-in frame
	fe::border::Pick pick = Choose(pack, 1, clone);
	CHECK(pick.border && pick.source == "built-in" && pick.file == "built-in", "an empty pack falls back to the built-in frame");
	CHECK(pick.border && pick.border->window.w >= 480 && pick.border->window.h >= 270, "the built-in frame has a usable window");
	CHECK(pick.art && pick.art->w == 1920 && pick.art->h == 1080 && pick.art_window.w >= 480, "and the pick keeps it decoded, with its window");
	pick = Choose("/nonexistent/pack", 1, Game("sf2"));
	CHECK(pick.border && pick.source == "built-in", "a missing pack folder falls back to the built-in frame");

	// default.png
	WriteBytes(pack + "/default.png", png_d);
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "default.png" && pick.file == "default.png" && pick.border && SameRect(pick.border->window, kWinD),
		"no border of its own or its parent's: default.png");

	// the parent's border: The Bezel Project, and a player's pack, have few clones
	WriteBytes(games + kParent + ".png", png_c);
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "parent" && pick.border && SameRect(pick.border->window, kWinC), "a clone without a border of its own takes its parent's");
	CHECK(pick.file == "FBNeo/sf2hf.png", "and the pick names the parent's file, in FBNeo/");
	CHECK(pick.art && SameRect(pick.art_window, kWinC), "with the decoded picture and the window as found (a new shape refits it)");
	pick = Choose(pack, 1, parent);
	CHECK(pick.source == "own file" && pick.file == "FBNeo/sf2hf.png" && pick.border && SameRect(pick.border->window, kWinC),
		"the parent set: the same file is its own");

	// the set's own file wins over the parent's
	WriteBytes(games + kClone + ".png", png_b);
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "own file" && pick.file == "FBNeo/sf2hfub.png" && pick.border && SameRect(pick.border->window, kWinB),
		"FBNeo/<set>.png wins over the parent's");
	pick = Choose(pack, 1, parent);
	CHECK(pick.source == "own file" && pick.border && SameRect(pick.border->window, kWinC), "and a clone's file is never the parent's border");
	pick = Choose(pack, 1, Game("kof98"));
	CHECK(pick.source == "default.png", "a parent set without a file: default.png");
	pick = Choose(pack, 1, Game("kof98ae", "kof98"));
	CHECK(pick.source == "default.png", "nor its clone");

	// Default frame ignores the game's own and its parent's
	pick = Choose(pack, 2, clone);
	CHECK(pick.source == "default.png" && pick.border && SameRect(pick.border->window, kWinD), "Default frame uses default.png, not the game's border");
	Remove(pack + "/default.png");
	pick = Choose(pack, 2, clone);
	CHECK(pick.source == "built-in", "Default frame without default.png uses the built-in frame");
	WriteBytes(pack + "/default.png", png_d);

	// a file that is there but unusable is skipped, the next choice applies
	WriteBytes(games + kClone + ".png", std::vector<uint8_t>(500, 7));
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "parent" && pick.border && SameRect(pick.border->window, kWinC), "a corrupt own file falls through to the parent's");
	WriteBytes(games + kParent + ".png", ArtPng({900, 500, 300, 200}));
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "default.png", "own and parent's both unusable (corrupt, tiny window): default.png");
	WriteBytes(pack + "/default.png", PngRgba(64, 64, [](int, int) { return Px{0, 0, 0, 0}; }));
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "built-in" && pick.border, "a default.png of the wrong size falls through to the built-in frame");
	WriteBytes(pack + "/default.png", png_d);
	WriteBytes(games + kClone + ".png", png_b);
	WriteBytes(games + kParent + ".png", png_c);

	// .ini: off, in the set's own .ini
	WriteText(games + kClone + ".ini", "off=1\n");
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "off" && !pick.border, "sf2hfub.ini with off=1: no border at all");
	Remove(games + kClone + ".png");
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "off" && !pick.border, "off=1 in the set's own .ini works without a picture of its own (the parent's is not used)");
	pick = Choose(pack, 1, parent);
	CHECK(pick.source == "own file" && pick.border && SameRect(pick.border->window, kWinC), "a clone's off=1 does not turn its parent's border off");
	pick = Choose(pack, 2, clone);
	CHECK(pick.source == "default.png", "off=1 does not touch the Default frame setting");
	Remove(games + kClone + ".ini");

	// .ini: off, beside the parent's picture
	WriteText(games + kParent + ".ini", "# no border here\noff = 1\n");
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "off" && !pick.border && pick.file == "FBNeo/sf2hf.png", "off=1 beside the parent's picture: the clone that would take it has none");
	pick = Choose(pack, 1, parent);
	CHECK(pick.source == "off" && !pick.border, "nor has the parent");
	pick = Choose(pack, 2, clone);
	CHECK(pick.source == "default.png", "and Default frame is not touched");
	WriteBytes(games + kClone + ".png", png_b);
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "own file" && pick.border && SameRect(pick.border->window, kWinB), "a clone with a picture of its own takes it, whatever the parent's .ini says");
	Remove(games + kClone + ".png");
	WriteText(games + kParent + ".ini", "off=maybe\n");
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "parent", "a bad off value is ignored");
	WriteText(games + kParent + ".ini", "off=0\n");
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "parent", "off=0 is a border");
	WriteText(games + kClone + ".ini", "off=1\n");
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "off" && pick.file.empty(), "the set's own off=1 comes before its parent's picture");
	Remove(games + kClone + ".ini");
	Remove(games + kParent + ".ini");

	// .ini: window (beside the parent's picture, which the clone takes)
	WriteText(games + kParent + ".ini", "window=100, 80, 1200, 900\n");
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "parent" && pick.border && SameRect(pick.border->window, Rect{100, 80, 1200, 900}), "window= replaces the one found");
	WriteText(games + kParent + ".ini", "window=100,80,10,10\nunknown=1\n");
	pick = Choose(pack, 1, clone);
	CHECK(pick.border && SameRect(pick.border->window, kWinC), "a window= that is too small is ignored, the picture's own window is found");
	WriteText(games + kParent + ".ini", "window=1,2,3\n");
	pick = Choose(pack, 1, clone);
	CHECK(pick.border && SameRect(pick.border->window, kWinC), "a window= with three numbers is ignored");
	WriteText(pack + "/default.ini", "window=50,50,800,600\n");
	pick = Choose(pack, 2, clone);
	CHECK(pick.border && SameRect(pick.border->window, Rect{50, 50, 800, 600}), "default.ini gives default.png a window");
	Remove(pack + "/default.ini");
	Remove(games + kParent + ".ini");

	// the RGB PNG has no alpha: no window to find, but a window= punches one out (and with it any rim)
	WriteBytes(games + "plain.png", PngRgb(1920, 1080, [](int x, int y) { return Px{uint8_t(x), uint8_t(y), 9, 255}; }));
	pick = Choose(pack, 1, Game("plain"));
	CHECK(pick.source == "default.png", "an RGB PNG has no clear centre: refused without a window=, default.png");
	WriteText(games + "plain.ini", "window=300,100,1200,800\n");
	pick = Choose(pack, 1, Game("plain"));
	CHECK(pick.source == "own file" && pick.border && SameRect(pick.border->window, Rect{300, 100, 1200, 800}), "with a window= an RGB PNG is a frame");
	CHECK(pick.border && pick.border->rim.empty(), "whose window has no rim");
	CHECK(pick.border && pick.border->backdrop[size_t(400) * 1920 + 900] == 0xff000000u, "and is black inside the window");
	CHECK(pick.border && pick.border->backdrop[size_t(99) * 1920 + 900] != 0xff000000u, "while the picture outside it is kept");
	WriteText(games + "plain.ini", "window=300,100,479,400\n");
	pick = Choose(pack, 1, Game("plain"));
	CHECK(pick.source == "default.png", "a window= under 480 wide is ignored, so the RGB PNG has no window again");
	// numbers whose sum overflows an int: ignored (a sum's test let them through and the hole was cleared far past the picture)
	WriteText(games + "plain.ini", "window=2147483600,0,480,300\n");
	pick = Choose(pack, 1, Game("plain"));
	CHECK(pick.source == "default.png", "a window= with x + w past INT_MAX is ignored");
	WriteText(games + "plain.ini", "window=0,2147483600,480,300\n");
	pick = Choose(pack, 1, Game("plain"));
	CHECK(pick.source == "default.png", "a window= with y + h past INT_MAX is ignored");
	// an RGBA picture with a window= loses its soft edge: the rectangle is a hole
	WriteBytes(games + "soft.png", png_a);
	WriteText(games + "soft.ini", "window=261,21,1398,1038\n");
	pick = Choose(pack, 1, Game("soft"));
	CHECK(pick.source == "own file" && pick.border && pick.border->rim.empty(), "window= clears the soft edge and the corner inside it: no rim");
	Remove(games + "soft.png");
	Remove(games + "soft.ini");
	Remove(games + "plain.png");
	Remove(games + "plain.ini");

	// a name that is no plain set name is never looked up: nothing outside FBNeo/, nothing hidden
	WriteBytes(pack + "/escape.png", png_a);
	pick = Choose(pack, 1, Game("../escape"));
	CHECK(pick.source == "default.png", "a set name with a folder part is not looked up (borders/escape.png is not its border)");
	pick = Choose(pack, 1, Game("x", "../escape"));
	CHECK(pick.source == "default.png", "nor a parent's name with one");
	WriteBytes(games + ".hidden.png", png_a);
	pick = Choose(pack, 1, Game(".hidden"));
	CHECK(pick.source == "default.png", "nor a name that starts with a dot");
	pick = Choose(pack, 1, Game(""));
	CHECK(pick.source == "default.png", "and an empty name finds no FBNeo/.png");
	Remove(games + ".hidden.png");
	Remove(pack + "/escape.png");

	// FBNeo/default.png comes before the pack's default.png, after the game's own and its parent's
	WriteBytes(games + "default.png", png_b);
	pick = Choose(pack, 1, Game("kof98"));
	CHECK(pick.source == "system default.png" && pick.file == "FBNeo/default.png" && pick.border && SameRect(pick.border->window, kWinB),
		"a game with no border of its own: FBNeo/default.png");
	pick = Choose(pack, 2, clone);
	CHECK(pick.source == "system default.png", "and Default frame takes it too");
	WriteText(games + "default.ini", "window=60,40,1000,750\n");
	pick = Choose(pack, 2, clone);
	CHECK(pick.border && SameRect(pick.border->window, Rect{60, 40, 1000, 750}), "FBNeo/default.ini gives FBNeo/default.png a window");
	Remove(games + "default.ini");
	pick = Choose(pack, 1, clone);
	CHECK(pick.source == "parent", "a clone's parent's border comes before FBNeo/default.png");
	WriteBytes(games + "default.png", std::vector<uint8_t>(100, 3));
	pick = Choose(pack, 2, clone);
	CHECK(pick.source == "default.png", "a corrupt FBNeo/default.png falls through to default.png");
	Remove(games + "default.png");

	// time one choice: a typical file, decoded, searched, built (host figure; the console is slower). Another set, so the
	// decoded copy of the last choice is not reused
	WriteBytes(games + "sf2.png", png_a);
	const auto t0 = std::chrono::steady_clock::now();
	pick = Choose(pack, 1, Game("sf2"));
	const auto t1 = std::chrono::steady_clock::now();
	CHECK(pick.source == "own file" && pick.border && SameRect(pick.border->window, kWinA), "sf2.png is sf2's border");
	printf("info: one choice (decode, window, backdrop, rim) took %lld ms on the host\n",
		(long long)std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count());
	pick = Choose(pack, 1, Game("sf2"), ShapeOf(4.0 / 3.0, 224, ps5video::Scale::Stretch));
	const auto t2 = std::chrono::steady_clock::now();
	printf("info: the same stretched to a 16:9 window took %lld ms\n",
		(long long)std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count());
}

void TestSelect()
{
	const std::string pack = g_root + "/borders";
	const std::string games = pack + "/FBNeo/";
	ClearPack(pack);
	fe::Config().border_download = false;
	const fe::GameInfo clone = Game(kClone, kParent);
	WriteBytes(games + kClone + ".png", ArtPng(kWinB));
	WriteBytes(games + kParent + ".png", ArtPng(kWinC));

	ps5video::g_set_calls = 0;
	fe::border::Select(clone, fe::border::Shape(), 0);
	CHECK(ps5video::g_set_calls == 0 && !ps5video::g_shown, "Border Off: the renderer is not touched");

	fe::border::Reselect(fe::border::Shape(), 1);
	CHECK(ps5video::g_set_calls == 1 && ps5video::g_shown && SameRect(ps5video::g_shown->window, kWinB), "Off -> Auto while a game runs: its own border is set");

	fe::border::Reselect(fe::border::Shape(), 1);
	CHECK(ps5video::g_set_calls == 1, "Reselect with the setting unchanged does nothing (fe_emu calls it every frame)");

	fe::border::Reselect(fe::border::Shape(), 2);
	CHECK(ps5video::g_set_calls == 2 && ps5video::g_shown && ps5video::g_shown->window.w >= 480 &&
			!SameRect(ps5video::g_shown->window, kWinB),
		"Auto -> Default frame: the built-in frame");

	fe::border::Reselect(fe::border::Shape(), 0);
	CHECK(ps5video::g_set_calls == 3 && !ps5video::g_shown, "-> Off: the border is cleared");
	fe::border::Reselect(fe::border::Shape(), 0);
	CHECK(ps5video::g_set_calls == 3, "and clearing again does not touch the renderer");

	fe::border::Select(clone, fe::border::Shape(), 1);
	CHECK(ps5video::g_shown && SameRect(ps5video::g_shown->window, kWinB), "Select sets the border of the loaded game");
	fe::border::Release();
	CHECK(!ps5video::g_shown, "Release clears it");
	const int calls = ps5video::g_set_calls;
	fe::border::Reselect(fe::border::Shape(), 2);
	CHECK(ps5video::g_set_calls == calls, "Reselect with no game does nothing");
	fe::border::Release();
	CHECK(ps5video::g_set_calls == calls, "and Release with nothing shown does not touch the renderer");

	// a clone without a picture of its own: its parent's, through Select too
	Remove(games + kClone + ".png");
	fe::border::Select(clone, fe::border::Shape(), 1);
	CHECK(ps5video::g_shown && SameRect(ps5video::g_shown->window, kWinC), "Select: a clone without a border of its own shows its parent's");
	// another game loaded without a Release between them: its own choice replaces the border
	fe::border::Select(Game("zzznotaset"), fe::border::Shape(), 1);
	CHECK(ps5video::g_shown && !SameRect(ps5video::g_shown->window, kWinC), "a new Select replaces the border of the game before it");
	fe::border::Release();

	// a corrupt pack never fails Select
	WriteBytes(games + kClone + ".png", std::vector<uint8_t>(10, 1));
	WriteBytes(games + kParent + ".png", std::vector<uint8_t>(10, 1));
	fe::border::Select(clone, fe::border::Shape(), 1);
	CHECK(ps5video::g_shown != nullptr, "a pack of corrupt files still ends in the built-in frame");
	fe::border::Release();
}

// ---- the names The Bezel Project has, the downloads, and the border that arrives while a game runs ----
std::string ReadText(const std::string& path)
{
	std::string out;
	if (FILE* f = fopen(path.c_str(), "rb"))
	{
		char buf[4096];
		size_t n;
		while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
			out.append(buf, n);
		fclose(f);
	}
	return out;
}

bool Exists(const std::string& path)
{
	struct stat st = {};
	return stat(path.c_str(), &st) == 0;
}

// The helper's way of saving: the whole file appears at once.
void Land(const std::string& path, const std::vector<uint8_t>& b)
{
	WriteBytes(path + ".part", b);
	rename((path + ".part").c_str(), path.c_str());
}

void WriteMissing(const std::string& marker, const std::string& url)
{
	if (FILE* f = fopen(marker.c_str(), "w"))
	{
		fprintf(f, "%s\n", url.c_str());
		fclose(f);
	}
}

bool WaitForCalls(int calls, int ms = 4000)
{
	for (int t = 0; t < ms; t += 20)
	{
		if (ps5video::g_set_calls >= calls)
			return true;
		usleep(20 * 1000);
	}
	return ps5video::g_set_calls >= calls;
}

void TestFetch()
{
	using namespace fe::border;
	using fe::System;
	using fe::WantedCover;
	const std::string pack = g_root + "/borders";
	const std::string games = pack + "/FBNeo/";
	ClearPack(pack);
	unlink((pack + "/wanted.txt").c_str());
	unsetenv("FBNEO_BORDER_URL");

	// the index (frontend/data/border-index.txt): bezelproject-MAME's ArcadeBezels, named after the ROM sets
	const std::vector<std::string>& names = IndexNames(System::Arcade);
	CHECK(names.size() > 10000 && names.size() < 13000, "the arcade index has the 11205 bezels of bezelproject-MAME b168625");
	CHECK(std::is_sorted(names.begin(), names.end()), "sorted (IndexHas searches it)");
	CHECK(std::set<std::string>(names.begin(), names.end()).size() == names.size(), "no name twice");
	bool clean = true;
	for (const std::string& n : names)
		clean = clean && !n.empty() && n[0] != '#' && n[0] != '.' && n.find('/') == std::string::npos && n.find('\t') == std::string::npos &&
				n.find('\r') == std::string::npos && n.size() < 200 && (n.size() < 4 || n.compare(n.size() - 4, 4, ".png") != 0);
	CHECK(clean, "every name is a plain set name without the extension (the header lines are not names)");
	CHECK(&IndexNames(System::Count) == &names, "a system out of range reads the arcade list");
	CHECK(IndexHas(System::Arcade, "sf2") && IndexHas(System::Arcade, "sf2ce") && IndexHas(System::Arcade, "sf2ceua") &&
			IndexHas(System::Arcade, "kof98") && IndexHas(System::Arcade, "1942") && IndexHas(System::Arcade, "005"),
		"Street Fighter II, its Champion Edition and that one's clone sf2ceua, KOF '98, 1942, and the first name, 005, are in it");
	CHECK(!IndexHas(System::Arcade, "sf2hfub") && !IndexHas(System::Arcade, "kof98ae"), "the clones sf2hfub and kof98ae are not");
	CHECK(!IndexHas(System::Arcade, "") && !IndexHas(System::Arcade, "SF2") && !IndexHas(System::Arcade, "sf2.png") &&
			!IndexHas(System::Arcade, "sf2c") && IndexHas(System::Arcade, "sf"),
		"nor an empty name, another case, a file name or a prefix (sf2c; sf is Street Fighter's own): the name must be exact");

	// the game's bezel: its set's own name, else its parent's, else none
	CHECK(BezelNameFor(Game("sf2ceua", "sf2ce")) == "sf2ceua", "a clone the index has: its own bezel");
	CHECK(BezelNameFor(Game("sf2ce")) == "sf2ce", "a parent: its own");
	CHECK(BezelNameFor(Game(kClone, kParent)) == "sf2hf", "a clone the index lacks: its parent's (sf2hfub -> sf2hf)");
	CHECK(BezelNameFor(Game("kof98ae", "kof98")) == "kof98", "kof98ae -> kof98");
	CHECK(BezelNameFor(Game("zzznotaset")).empty(), "a set the index lacks, without a parent: none");
	CHECK(BezelNameFor(Game("zzznotaset", "zzznotaparent")).empty(), "a clone whose parent the index lacks too: none");

	CHECK(BezelUrl(System::Arcade, "sf2") ==
			"https://raw.githubusercontent.com/thebezelproject/bezelproject-MAME/master/retroarch/overlay/ArcadeBezels/sf2.png",
		"the address is bezelproject-MAME's raw file");
	CHECK(BezelUrl(System::Arcade, "a b&c'd(e)").find("/ArcadeBezels/a%20b%26c%27d%28e%29.png") != std::string::npos,
		"an odd character is escaped");
	CHECK(BezelUrl(System::Arcade, "my_set-2.x~").find("/ArcadeBezels/my_set-2.x~.png") != std::string::npos,
		"letters, digits and -_.~ are not");
	setenv("FBNEO_BORDER_URL", "http://127.0.0.1:1/b/", 1);
	CHECK(BezelUrl(System::Arcade, "sf2") == "http://127.0.0.1:1/b/sf2.png", "FBNEO_BORDER_URL replaces the base (the host tests)");
	setenv("FBNEO_BORDER_URL", "", 1);
	CHECK(BezelUrl(System::Arcade, "sf2").compare(0, 8, "https://") == 0, "an empty FBNEO_BORDER_URL is no base");
	unsetenv("FBNEO_BORDER_URL");

	WantedCover w;
	CHECK(BorderWanted(pack, Game("sf2"), &w) && w.file == "FBNeo/sf2.png" && w.url == BezelUrl(System::Arcade, "sf2"),
		"a game The Bezel Project has a border for, and the pack lacks, is wanted, into FBNeo/");
	CHECK(fe::SafeCoverFile(w.file), "and the helper takes the file name (FBNeo/, then a plain name)");
	CHECK(BorderWanted(pack, Game(kClone, kParent), &w) && w.file == "FBNeo/sf2hf.png" && w.url == BezelUrl(System::Arcade, "sf2hf"),
		"a clone the index lacks wants its parent's bezel, under the parent's name");
	CHECK(BorderWanted(pack, Game("sf2ceua", "sf2ce"), &w) && w.file == "FBNeo/sf2ceua.png", "a clone the index has wants its own");
	CHECK(!BorderWanted(pack, Game("zzznotaset"), &w), "a game it has none for is not");
	CHECK(!BorderWanted(pack, Game("zzznotaset", "zzznotaparent"), &w), "nor a clone of one");

	WriteBytes(games + "sf2hf.png", ArtPng(kWinA));
	CHECK(!BorderWanted(pack, Game(kParent), &w), "a border already in the pack is not wanted again");
	CHECK(!BorderWanted(pack, Game(kClone, kParent), &w), "nor by a clone that shares it");
	WriteBytes(games + "sf2hf.png", {});
	CHECK(BorderWanted(pack, Game(kParent), &w), "an empty file (a download cut short) does not count");
	unlink((games + "sf2hf.png").c_str());

	// a 404 is not asked again for 30 days, and only for the same address
	const std::string marker = games + "sf2hf.missing";
	WriteMissing(marker, BezelUrl(System::Arcade, "sf2hf"));
	CHECK(!BorderWanted(pack, Game(kParent), &w), "a recent 404 (.missing) holding the same address: not wanted");
	CHECK(!BorderWanted(pack, Game(kClone, kParent), &w), "nor by the clone that would take it");
	setenv("FBNEO_BORDER_URL", "http://127.0.0.1:1/b/", 1);
	CHECK(BorderWanted(pack, Game(kParent), &w) && w.url == "http://127.0.0.1:1/b/sf2hf.png", "a 404 for another address does not count");
	unsetenv("FBNEO_BORDER_URL");
	WriteText(marker, "");
	CHECK(BorderWanted(pack, Game(kParent), &w), "nor an empty marker");
	WriteText(marker, BezelUrl(System::Arcade, "sf2hf") + "\r\n");
	CHECK(!BorderWanted(pack, Game(kParent), &w), "a marker with a CRLF line end holds the same address");
	struct timeval old[2] = {{time(nullptr) - 31L * 24 * 3600, 0}, {time(nullptr) - 31L * 24 * 3600, 0}};
	utimes(marker.c_str(), old);
	CHECK(BorderWanted(pack, Game(kParent), &w), "a 404 older than 30 days is tried again");
	unlink(marker.c_str());

	// the library: one picture per bezel (a set and its clones share the parent's), none for a set with its own border,
	// none for a game without one
	WriteBytes(games + "mslug.png", ArtPng(kWinA)); // the player's own border for Metal Slug
	WriteBytes(games + "kof98ae.png", ArtPng(kWinA)); // and for the KOF '98 hack, whose bezel would be kof98's
	std::vector<fe::GameInfo> library = {Game(kClone, kParent), Game(kParent), Game(kClone, kParent), Game("mslug"),
		Game("kof98ae", "kof98"), Game("zzznotaset"), Game("sf2ceua", "sf2ce"), Game("sf2ce"), Game("kof98ka", "kof98"), Game("kof98")};
	const std::vector<WantedCover> missing = MissingBorders(pack, library);
	CHECK(missing.size() == 5, "five pictures for ten sets");
	CHECK(missing.size() == 5 && missing[0].file == "FBNeo/sf2hf.png" && missing[0].url == BezelUrl(System::Arcade, "sf2hf"),
		"sf2hf first, once, though the parent and twice its clone want it");
	CHECK(missing.size() == 5 && missing[1].file == "FBNeo/sf2ceua.png" && missing[2].file == "FBNeo/sf2ce.png",
		"a clone with its own bezel and its parent each want their own");
	CHECK(missing.size() == 5 && missing[3].file == "FBNeo/kof98ka.png" && missing[4].file == "FBNeo/kof98.png",
		"kof98ka (in the index) its own, kof98 its own; kof98ae, which has a picture of its own, nothing");
	CHECK(std::none_of(missing.begin(), missing.end(), [](const WantedCover& m) { return m.file == "FBNeo/mslug.png"; }),
		"a set with its own picture in the pack is left out");
	const std::vector<WantedCover> again = MissingBorders(pack, {Game("kof98ae", "kof98")});
	CHECK(again.empty(), "a clone with its own picture asks for none, not even its parent's bezel");
	const std::vector<WantedCover> parent_too = MissingBorders(pack, {Game("kof98ae", "kof98"), Game("kof98")});
	CHECK(parent_too.size() == 1 && parent_too[0].file == "FBNeo/kof98.png", "while the parent set in the library still wants its own");
	WriteBytes(games + "kof98.png", ArtPng(kWinA));
	CHECK(MissingBorders(pack, {Game("kof98ka", "kof98"), Game("kof98")}).size() == 1, "kof98.png in the pack: only kof98ka's own is wanted");
	WriteMissing(games + "kof98ka.missing", BezelUrl(System::Arcade, "kof98ka"));
	CHECK(MissingBorders(pack, {Game("kof98ka", "kof98"), Game("kof98")}).empty(), "and a recent 404 for it leaves nothing");
	unlink((games + "kof98.png").c_str());
	unlink((games + "kof98ka.missing").c_str());
	unlink((games + "mslug.png").c_str());
	unlink((games + "kof98ae.png").c_str());

	WriteWantedBorders(pack, missing);
	WritePriorityBorders(pack, {missing[0]});
	const std::vector<WantedCover> read = fe::ParseWantedList(ReadText(pack + "/wanted.txt"));
	CHECK(read.size() == missing.size() && read[0].file == missing[0].file && read[0].url == missing[0].url,
		"borders/wanted.txt is the helper's wanted-list format, every entry kept by its parser");
	const std::vector<WantedCover> prio = fe::ParseWantedList(ReadText(pack + "/priority.txt"));
	CHECK(prio.size() == 1 && prio[0].file == "FBNeo/sf2hf.png", "borders/priority.txt holds the one given");
	WriteWantedBorders(pack, {});
	CHECK(Exists(pack + "/wanted.txt") && fe::ParseWantedList(ReadText(pack + "/wanted.txt")).empty(), "and an empty list empties the file");
	unlink((pack + "/wanted.txt").c_str());
	unlink((pack + "/priority.txt").c_str());
	// the lists' folder is made when it is missing (a pack folder removed by hand)
	const std::string fresh = g_root + "/fresh/borders";
	WritePriorityBorders(fresh, {missing[0]});
	CHECK(fe::ParseWantedList(ReadText(fresh + "/priority.txt")).size() == 1, "the borders folder is made for the list when it is missing");
}

// KOF '98's hack kof98ae: the index has no bezel of its own, its parent kof98's is downloaded and shown.
void TestAutoDownload()
{
	const std::string pack = g_root + "/borders";
	const std::string games = pack + "/FBNeo/";
	const fe::GameInfo clone = Game("kof98ae", "kof98");
	const std::string file = games + "kof98.png";
	ClearPack(pack);
	unlink((pack + "/priority.txt").c_str());
	fe::Config().border_download = true;

	// Auto, no border for the game yet: the built-in frame at once, the helper asked, the border put up when it lands
	ps5video::g_set_calls = 0;
	fe::border::Select(clone, fe::border::Shape(), 1);
	CHECK(ps5video::g_set_calls == 1 && ps5video::g_shown && ps5video::g_shown->window.w >= 480, "no border yet: the game starts with the built-in frame");
	const std::vector<fe::WantedCover> asked = fe::ParseWantedList(ReadText(pack + "/priority.txt"));
	CHECK(asked.size() == 1 && asked[0].file == "FBNeo/kof98.png" && asked[0].url == fe::border::BezelUrl(fe::System::Arcade, "kof98"),
		"and the helper is asked for the parent's bezel, first (borders/priority.txt)");
	usleep(700 * 1000);
	CHECK(ps5video::g_set_calls == 1, "nothing changes while the picture has not arrived");
	Land(file, ArtPng(kWinD));
	CHECK(WaitForCalls(2), "the picture lands: the game's border is put up");
	CHECK(ps5video::g_shown && SameRect(ps5video::g_shown->window, kWinD), "it is the downloaded picture");
	fe::border::Release();
	CHECK(!ps5video::g_shown, "Release clears it");

	// the next time the game starts, the file is in the pack, as its parent's: found at once, nothing asked
	unlink((pack + "/priority.txt").c_str());
	ps5video::g_set_calls = 0;
	fe::border::Select(clone, fe::border::Shape(), 1);
	CHECK(ps5video::g_set_calls == 1 && ps5video::g_shown && SameRect(ps5video::g_shown->window, kWinD), "the next start finds the downloaded border as the parent's");
	CHECK(!Exists(pack + "/priority.txt"), "and asks for nothing");
	fe::border::Release();
	ps5video::g_set_calls = 0;
	fe::border::Select(Game("kof98"), fe::border::Shape(), 1);
	CHECK(ps5video::g_set_calls == 1 && ps5video::g_shown && SameRect(ps5video::g_shown->window, kWinD) && !Exists(pack + "/priority.txt"),
		"the parent set finds it as its own, and asks for nothing");
	fe::border::Release();

	// the game closes before the picture arrives: it is not put up afterwards, and Release does not wait for the helper
	unlink(file.c_str());
	ps5video::g_set_calls = 0;
	fe::border::Select(clone, fe::border::Shape(), 1);
	const auto t0 = std::chrono::steady_clock::now();
	fe::border::Release();
	const long ms = long(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
	CHECK(ms < 400, "Release stops the watcher at once");
	const int calls = ps5video::g_set_calls;
	Land(file, ArtPng(kWinB));
	usleep(1200 * 1000);
	CHECK(ps5video::g_set_calls == calls, "a picture that arrives after the game closed is not put up");

	// another game starts before it arrives
	unlink(file.c_str());
	fe::border::Select(clone, fe::border::Shape(), 1);
	fe::border::Select(Game("zzznotaset"), fe::border::Shape(), 1);
	const int calls2 = ps5video::g_set_calls;
	Land(file, ArtPng(kWinB));
	usleep(1200 * 1000);
	CHECK(ps5video::g_set_calls == calls2, "nor when another game has started meanwhile");
	fe::border::Release();

	// the setting changes while it waits
	unlink(file.c_str());
	fe::border::Select(clone, fe::border::Shape(), 1);
	fe::border::Reselect(fe::border::Shape(), 2);
	const int calls3 = ps5video::g_set_calls;
	Land(file, ArtPng(kWinB));
	usleep(1200 * 1000);
	CHECK(ps5video::g_set_calls == calls3, "nor after Auto was switched to Default frame");
	fe::border::Release();

	// a 404: the watcher gives up, the frame stays
	unlink(file.c_str());
	fe::border::Select(clone, fe::border::Shape(), 1);
	const int calls4 = ps5video::g_set_calls;
	WriteMissing(games + "kof98.missing", fe::border::BezelUrl(fe::System::Arcade, "kof98"));
	usleep(1200 * 1000);
	CHECK(ps5video::g_set_calls == calls4, "a 404 leaves the built-in frame");
	fe::border::Release();
	// and the next start does not ask again
	unlink((pack + "/priority.txt").c_str());
	fe::border::Select(clone, fe::border::Shape(), 1);
	CHECK(!Exists(pack + "/priority.txt"), "a recent 404: the next start does not ask the helper");
	fe::border::Release();
	unlink((games + "kof98.missing").c_str());

	// downloads off: nothing asked, nothing watched
	fe::Config().border_download = false;
	unlink((pack + "/priority.txt").c_str());
	fe::border::Select(clone, fe::border::Shape(), 1);
	CHECK(!Exists(pack + "/priority.txt"), "border_download=0: the helper is not asked");
	fe::border::Release();
	fe::Config().border_download = true;

	// Default frame never asks, a game without a bezel never asks, a game turned off never asks
	fe::border::Select(clone, fe::border::Shape(), 2);
	CHECK(!Exists(pack + "/priority.txt"), "Default frame: the helper is not asked");
	fe::border::Release();
	fe::border::Select(Game("zzznotaset"), fe::border::Shape(), 1);
	CHECK(!Exists(pack + "/priority.txt"), "a game The Bezel Project has no border for: the helper is not asked");
	fe::border::Release();
	WriteText(games + "kof98ae.ini", "off=1\n");
	fe::border::Select(clone, fe::border::Shape(), 1);
	CHECK(!Exists(pack + "/priority.txt") && !ps5video::g_shown, "off=1 in the set's .ini: no border, and the helper is not asked");
	fe::border::Release();
	unlink((games + "kof98ae.ini").c_str());

	// the parent's .ini says off=1 and its picture is not there yet: the download that lands is not put up (the .ini beside it
	// says off)
	WriteText(games + "kof98.ini", "off=1\n");
	ps5video::g_set_calls = 0;
	fe::border::Select(clone, fe::border::Shape(), 1);
	const int calls5 = ps5video::g_set_calls;
	Land(file, ArtPng(kWinB));
	usleep(1200 * 1000);
	CHECK(ps5video::g_set_calls == calls5, "a downloaded picture whose .ini says off=1 is not put up");
	fe::border::Release();
	unlink((games + "kof98.ini").c_str());
	unlink(file.c_str());
	unlink((pack + "/priority.txt").c_str());
}

// ---- the picture's shape reaches the border ----
void TestShape()
{
	using ps5video::Scale;
	const std::string pack = g_root + "/borders";
	const std::string games = pack + "/FBNeo/";
	const fe::GameInfo game = Game(kParent);
	const std::string file = games + kParent + ".png";
	const double r43 = 4.0 / 3.0;
	ClearPack(pack);
	unlink((pack + "/priority.txt").c_str());
	fe::Config().border_download = false;

	// the choice: a window of the picture's shape, from the same art (kWinB is 3:2)
	WriteBytes(file, ArtPng(kWinB));
	fe::border::Pick pick = fe::border::Choose(pack, 1, game, ShapeOf(r43));
	CHECK(pick.border && pick.source == "own file" && Shaped(pick.border->window, 4, 3), "a 4:3 picture: the game's own border gets a 4:3 window");
	CHECK(pick.art && SameRect(pick.art_window, kWinB), "and the pick keeps the window as drawn, to refit");
	pick = fe::border::Choose(pack, 1, game, ShapeOf(320.0 / 224));
	CHECK(pick.border && Shaped(pick.border->window, 10, 7), "square pixels at 320x224: a 10:7 window");
	pick = fe::border::Choose(pack, 1, game, ShapeOf(r43, 224, Scale::Stretch));
	CHECK(pick.border && Shaped(pick.border->window, 16, 9), "Stretch to 16:9: a 16:9 window");
	pick = fe::border::Choose(pack, 1, game, ShapeOf(r43, 224, Scale::Integer));
	CHECK(pick.border && SameRect(pick.border->window, fe::border::IntegerOpening(kWinB, 224, r43)) && pick.border->window.w == 1194 &&
			pick.border->window.h == 896,
		"Integer scale: the window is the 1194x896 picture, no black around it");
	pick = fe::border::Choose(pack, 1, game);
	CHECK(pick.border && SameRect(pick.border->window, kWinB), "and the window as drawn is what no shape asks for");
	// an upright game's picture (3:4): an upright window, and at Integer scale the whole-multiple upright picture
	pick = fe::border::Choose(pack, 1, game, ShapeOf(3.0 / 4, 224));
	CHECK(pick.border && Shaped(pick.border->window, 3, 4) && pick.border->window.h == kWinB.h, "a 3:4 upright picture: a 3:4 window of the same height");
	pick = fe::border::Choose(pack, 1, game, ShapeOf(3.0 / 4, 224, Scale::Integer));
	CHECK(pick.border && SameRect(pick.border->window, fe::border::IntegerOpening(kWinB, 224, 3.0 / 4)) && pick.border->window.h == 896 &&
			pick.border->window.w == 672,
		"Integer scale: 4x the 224-line upright picture, 672x896");
	// a clone takes the parent's picture fitted the same way
	pick = fe::border::Choose(pack, 1, Game(kClone, kParent), ShapeOf(320.0 / 224));
	CHECK(pick.border && pick.source == "parent" && Shaped(pick.border->window, 10, 7), "the parent's picture is fitted to the clone's shape too");

	// the built-in frame
	ClearPack(pack);
	const Rect frame = fe::border::Choose(pack, 2, game).border->window;
	CHECK(SameRect(fe::border::Choose(pack, 2, game, ShapeOf(r43)).border->window, fe::border::FitOpening(frame, r43)),
		"the built-in frame at 4:3: its window fitted to 4:3");
	const Rect frame107 = fe::border::Choose(pack, 2, game, ShapeOf(320.0 / 224)).border->window;
	const Rect frame169 = fe::border::Choose(pack, 2, game, ShapeOf(r43, 224, Scale::Stretch)).border->window;
	CHECK(SameRect(frame107, fe::border::FitOpening(frame, 320.0 / 224)) && Shaped(frame107, 10, 7), "the built-in frame: a 10:7 window");
	CHECK(SameRect(frame169, fe::border::FitOpening(frame, 16.0 / 9)) && Shaped(frame169, 16, 9) && frame169.w > frame.w, "and a wider 16:9 one");

	// Reselect: the shape changes while a game runs (a setting, or the game's own screen mode)
	WriteBytes(file, ArtPng(kWinB));
	fe::border::Select(game, fe::border::Shape(), 1);
	CHECK(ps5video::g_shown && SameRect(ps5video::g_shown->window, kWinB), "no shape: the picture as drawn");
	int calls = ps5video::g_set_calls;
	fe::border::Reselect(ShapeOf(320.0 / 224), 1);
	CHECK(ps5video::g_set_calls == calls + 1 && Shaped(ps5video::g_shown->window, 10, 7), "-> square pixels while a game runs: the border is fitted again");
	fe::border::Reselect(ShapeOf(320.0 / 224 * 1.002), 1);
	CHECK(ps5video::g_set_calls == calls + 1, "and nothing more while the shape stays (within half a percent)");
	fe::border::Reselect(ShapeOf(r43, 224, Scale::Stretch), 1);
	CHECK(ps5video::g_set_calls == calls + 2 && Shaped(ps5video::g_shown->window, 16, 9), "-> Stretch: a 16:9 window");
	fe::border::Reselect(ShapeOf(r43, 224, Scale::Stretch), 0);
	CHECK(ps5video::g_set_calls == calls + 3 && !ps5video::g_shown, "Border Off clears it");
	fe::border::Reselect(ShapeOf(r43, 224, Scale::Integer), 0);
	CHECK(ps5video::g_set_calls == calls + 3, "and with Border Off the shape has nothing to fit");
	fe::border::Reselect(ShapeOf(r43, 224, Scale::Integer), 1);
	CHECK(ps5video::g_set_calls == calls + 4 && ps5video::g_shown && SameRect(ps5video::g_shown->window, fe::border::IntegerOpening(kWinB, 224, r43)),
		"Border back to Auto: the picture, fitted to the shape of the moment (Integer scale)");
	fe::border::Reselect(ShapeOf(r43, 240, Scale::Integer), 1);
	CHECK(ps5video::g_set_calls == calls + 5 && SameRect(ps5video::g_shown->window, fe::border::IntegerOpening(kWinB, 240, r43)),
		"a 240-line picture at Integer scale: the window follows the line count");
	// TATE mode turns the picture (fe_emu passes setting 0 while it does): the border goes, and comes back with the setting
	fe::border::Reselect(ShapeOf(r43, 240, Scale::Integer), 0);
	CHECK(ps5video::g_set_calls == calls + 6 && !ps5video::g_shown, "setting 0 while the picture is turned: no border");
	fe::border::Reselect(ShapeOf(r43, 240, Scale::Integer), 1);
	CHECK(ps5video::g_set_calls == calls + 7 && ps5video::g_shown && SameRect(ps5video::g_shown->window, fe::border::IntegerOpening(kWinB, 240, r43)),
		"and back");
	// a new shape only refits the picture chosen at Select: the file is not read again (here it is gone)
	unlink(file.c_str());
	fe::border::Reselect(ShapeOf(320.0 / 224), 1);
	CHECK(ps5video::g_set_calls == calls + 8 && ps5video::g_shown && SameRect(ps5video::g_shown->window, fe::border::FitOpening(kWinB, 320.0 / 224)),
		"a new shape while a game runs refits the picture chosen at load, from its decoded copy");
	fe::border::Reselect(ShapeOf(r43, 224, Scale::Stretch), 1);
	CHECK(ps5video::g_set_calls == calls + 9 && SameRect(ps5video::g_shown->window, fe::border::FitOpening(kWinB, 16.0 / 9)),
		"and again for another shape");
	fe::border::Reselect(ShapeOf(r43, 224, Scale::Stretch), 2);
	CHECK(ps5video::g_set_calls == calls + 10 && ps5video::g_shown && SameRect(ps5video::g_shown->window, frame169),
		"a new setting picks again: Default frame, the built-in frame at 16:9");
	fe::border::Release();

	// a border that is downloaded while the game runs is fitted to the shape of the moment
	unlink(file.c_str());
	unlink((pack + "/priority.txt").c_str());
	fe::Config().border_download = true;
	ps5video::g_set_calls = 0;
	fe::border::Select(game, ShapeOf(r43, 224, Scale::Stretch), 1);
	CHECK(ps5video::g_set_calls == 1 && ps5video::g_shown && Shaped(ps5video::g_shown->window, 16, 9), "the frame it starts with is fitted");
	Land(file, ArtPng(kWinD));
	CHECK(WaitForCalls(2) && ps5video::g_shown && Shaped(ps5video::g_shown->window, 16, 9) && ps5video::g_shown->window.h == kWinD.h,
		"and so is the downloaded border (kWinD is 10:7)");
	fe::border::Reselect(ShapeOf(r43), 1);
	CHECK(ps5video::g_set_calls == 3 && SameRect(ps5video::g_shown->window, fe::border::FitOpening(kWinD, r43)),
		"a new shape afterwards refits the downloaded border, not the frame the game started with");
	fe::border::Release();

	// the shape changes while the download is awaited: the border that lands is fitted to the new one
	unlink(file.c_str());
	unlink((pack + "/priority.txt").c_str());
	ps5video::g_set_calls = 0;
	fe::border::Select(game, ShapeOf(r43, 224, Scale::Stretch), 1);
	fe::border::Reselect(ShapeOf(r43), 1);
	CHECK(ps5video::g_set_calls == 2 && SameRect(ps5video::g_shown->window, fe::border::FitOpening(frame, r43)),
		"the frame is refitted while the download is awaited");
	Land(file, ArtPng(kWinD));
	CHECK(WaitForCalls(3) && SameRect(ps5video::g_shown->window, fe::border::FitOpening(kWinD, r43)), "and the downloaded border lands fitted to the new shape");
	fe::border::Release();
	unlink((pack + "/priority.txt").c_str());
}

} // namespace

int main()
{
	char dir[] = "/tmp/border-pack-test-XXXXXX";
	if (!mkdtemp(dir))
	{
		perror("mkdtemp");
		return 2;
	}
	g_root = dir;
	setenv("FBNEO_PS5_ROOT", dir, 1);
	unsetenv("FBNEO_BORDER_URL");
	MakePack(g_root);
	OrbisLogSetEnabled(true);

	TestDecode();
	TestWindow();
	TestBuild();
	TestFit();
	TestChoose();
	TestSelect();
	TestFetch();
	TestAutoDownload();
	TestShape();

	if (FILE* p = popen(("rm -rf '" + g_root + "'").c_str(), "r"))
		pclose(p);
	printf("border pack: %d checks, %d failed\n", g_checked, g_failed);
	return g_failed ? 1 : 0;
}
