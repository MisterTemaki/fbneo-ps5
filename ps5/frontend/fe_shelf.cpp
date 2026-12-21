// FBNeo PS5 frontend: the 3D game shelf (fe_shelf.h).
// SPDX-License-Identifier: MIT

#include "fe_shelf.h"

#include "fe_borderfetch.h"
#include "fe_covers.h"
#include "fe_favs.h"
#include "fe_games.h"
#include "fe_hdd.h"
#include "fe_i18n.h"
#include "fe_menu.h"
#include "fe_prefetch.h"
#include "fe_settings.h"
#include "fe_tabs.h"
#include "fe_text.h"

#include "OrbisPaths.h"
#include "ProsperoInput.h"
#include "ProsperoNotify.h"
#include "ProsperoSce.h"
#include "ProsperoCrash.h"
#include "ProsperoThread.h"
#include "ProsperoVideo.h"

#include "netfs.h"

#include <immintrin.h>

#include <strings.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#ifndef FBNEO_PS5_VERSION
#define FBNEO_PS5_VERSION "dev"
#endif

namespace fe
{
namespace
{
using ps5video::Rgb;
constexpr int W = ps5video::kWidth;
constexpr int H = ps5video::kHeight;
// The author, on the shelf under the wordmark (with the GitHub mark), as PS5SX2 shows its author's handles.
constexpr const char* kAuthorGitHub = "github.com/MisterTemaki";

// ---- camera and layout (world units: the middle cover is kCoverH tall at distance kCamDist) ----------
constexpr float kFocal = 1000.0f;
constexpr float kCamDist = 1000.0f;
constexpr float kCoverH = 540.0f;
constexpr float kCamY = kCoverH * 0.42f; // eye height above the floor
constexpr float kHorizon = 455.0f; // screen row of the eye
constexpr float kSideX = 600.0f; // first side cover
constexpr float kSideStep = 165.0f; // the next ones
constexpr float kSideZ = 330.0f; // how far back the side covers stand
constexpr float kSideAngle = 1.10f; // radians (63 degrees)
constexpr float kVisible = 7.5f; // covers each side
constexpr float kReflect = 0.42f; // reflection length, of the cover's height
constexpr int kKeepRadius = 14; // textures kept around the selection

double Now()
{
	timespec ts = {};
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

inline uint32_t Lerp32(uint32_t a, uint32_t b, uint32_t w) // w 0..256
{
	const uint32_t iw = 256 - w;
	const uint32_t rb = (((a & 0xff00ffu) * iw + (b & 0xff00ffu) * w) >> 8) & 0xff00ffu;
	const uint32_t g = (((a & 0x00ff00u) * iw + (b & 0x00ff00u) * w) >> 8) & 0x00ff00u;
	return 0xff000000u | rb | g;
}

inline uint32_t Scale32(uint32_t a, uint32_t s) // s 0..256
{
	const uint32_t rb = (((a & 0xff00ffu) * s) >> 8) & 0xff00ffu;
	const uint32_t g = (((a & 0x00ff00u) * s) >> 8) & 0x00ff00u;
	return 0xff000000u | rb | g;
}

inline uint32_t Add32(uint32_t a, uint32_t b) // per channel, saturating
{
	return uint32_t(_mm_cvtsi128_si32(_mm_adds_epu8(_mm_cvtsi32_si128(int(a)), _mm_cvtsi32_si128(int(b))))) | 0xff000000u;
}

// ---- a small pool: the screen is split in vertical bands, one per thread --------------------------------
class Pool
{
public:
	Pool()
	{
		unsigned n = std::thread::hardware_concurrency();
		n = std::clamp(n == 0 ? 4u : n, 2u, 6u);
		// 2.2 (Snes9x PS5 2.10's, as Stella PS5 1.0.2): only the threads that really started count (the caller's band plus
		// theirs), as in ProsperoCrt.cpp's pool: Run() waits for m_count - 1 answers, and a thread the system refused
		// never answers -- the shelf would wait for ever on its first frame
		for (unsigned i = 1; i < n; i++)
		{
			ps5::BigThread t([this, i] { Worker(int(i)); }, 2 * 1024 * 1024);
			if (!t.joinable())
				break;
			m_threads.push_back(std::move(t));
		}
		m_count = 1 + int(m_threads.size());
	}
	~Pool()
	{
		{
			std::lock_guard<std::mutex> lock(m_lock);
			m_quit = true;
			m_gen++;
		}
		m_cv.notify_all();
		for (auto& t : m_threads)
			t.join();
	}
	// job(x0, x1) on every band, the calling thread included; returns when all are done.
	void Run(const std::function<void(int, int)>& job)
	{
		{
			std::lock_guard<std::mutex> lock(m_lock);
			m_job = &job;
			m_pending = m_count - 1;
			m_gen++;
		}
		m_cv.notify_all();
		Band(0, job);
		std::unique_lock<std::mutex> lock(m_lock);
		m_done.wait(lock, [this] { return m_pending == 0; });
		m_job = nullptr;
	}

private:
	void Band(int i, const std::function<void(int, int)>& job)
	{
		const int step = ((W / m_count) + 31) & ~31;
		const int x0 = i * step, x1 = std::min(W, x0 + step);
		if (x0 < x1)
			job(x0, x1);
	}
	void Worker(int i)
	{
		uint64_t seen = 0;
		for (;;)
		{
			const std::function<void(int, int)>* job;
			{
				std::unique_lock<std::mutex> lock(m_lock);
				m_cv.wait(lock, [&] { return m_gen != seen; });
				seen = m_gen;
				if (m_quit)
					return;
				job = m_job;
			}
			if (job)
				Band(i, *job);
			{
				std::lock_guard<std::mutex> lock(m_lock);
				if (--m_pending == 0)
					m_done.notify_one();
			}
		}
	}
	std::vector<ps5::BigThread> m_threads;
	int m_count = 1;
	std::mutex m_lock;
	std::condition_variable m_cv, m_done;
	uint64_t m_gen = 0;
	int m_pending = 0;
	bool m_quit = false;
	const std::function<void(int, int)>* m_job = nullptr;
};

// ---- the backdrop: the selected cover, blurred, darkened, with a floor and a vignette -----------------
struct Backdrop
{
	std::vector<uint32_t> px; // W*H
	const CoverTex* from = nullptr; // which cover it was made from: compared only (the texture may be gone since)
	bool floor = true; // 2.6: the shelf's floor under the covers (the list view has none)
};

void BuildBackdrop(Pool& pool, Backdrop& bd, const CoverTex* tex, bool floor = true)
{
	bd.px.resize(size_t(W) * H);
	bd.from = tex;
	bd.floor = floor;
	// 1. a 64x36 thumbnail: the cover's smallest level, scaled to fill (cropped), or a plain colour
	constexpr int TW = 64, TH = 36;
	float small[TH][TW][3];
	for (int y = 0; y < TH; y++)
		for (int x = 0; x < TW; x++)
		{
			uint32_t p = Rgb(28, 22, 60);
			if (tex)
			{
				const int l = CoverTex::kLevels - 1;
				const int tw = tex->w[l], th = tex->h[l];
				const float s = std::max(float(TW) / tw, float(TH) / th);
				const int sx = std::clamp(int((x - TW / 2.0f) / s + tw / 2.0f), 0, tw - 1);
				const int sy = std::clamp(int((y - TH / 2.0f) / s + th / 2.0f), 0, th - 1);
				p = tex->px[l][size_t(sx) * th + sy];
			}
			small[y][x][0] = float(p & 0xff);
			small[y][x][1] = float((p >> 8) & 0xff);
			small[y][x][2] = float((p >> 16) & 0xff);
		}
	// 2. blur: three box passes each way
	for (int pass = 0; pass < 3; pass++)
	{
		float tmp[TH][TW][3];
		for (int y = 0; y < TH; y++)
			for (int x = 0; x < TW; x++)
				for (int c = 0; c < 3; c++)
				{
					float s = 0;
					int n = 0;
					for (int k = -3; k <= 3; k++)
					{
						const int xx = std::clamp(x + k, 0, TW - 1);
						s += small[y][xx][c];
						n++;
					}
					tmp[y][x][c] = s / n;
				}
		for (int y = 0; y < TH; y++)
			for (int x = 0; x < TW; x++)
				for (int c = 0; c < 3; c++)
				{
					float s = 0;
					int n = 0;
					for (int k = -3; k <= 3; k++)
					{
						const int yy = std::clamp(y + k, 0, TH - 1);
						s += tmp[yy][x][c];
						n++;
					}
					small[y][x][c] = s / n;
				}
	}
	// 3. darken towards a deep blue-violet, so text stays readable whatever the art
	const float base[3] = {10, 9, 22};
	for (int y = 0; y < TH; y++)
		for (int x = 0; x < TW; x++)
			for (int c = 0; c < 3; c++)
				small[y][x][c] = small[y][x][c] * 0.36f + base[c] * 0.64f + 6;
	// 4. scale up (bilinear) with a vignette and a darker floor below the covers
	const float floor_y = kHorizon + kFocal * kCamY / kCamDist;
	pool.Run([&](int x0, int x1) {
		for (int y = 0; y < H; y++)
		{
			const float fy = (y + 0.5f) * TH / H - 0.5f;
			const int y0 = std::clamp(int(std::floor(fy)), 0, TH - 1), y1 = std::min(y0 + 1, TH - 1);
			const float wy = std::clamp(fy - y0, 0.0f, 1.0f);
			const float vy = (y - H * 0.45f) / (H * 0.75f);
			float floor_k = 1.0f;
			if (floor && y > floor_y)
				floor_k = 0.78f - 0.25f * std::min(1.0f, (y - floor_y) / (H - floor_y));
			uint32_t* row = &bd.px[size_t(y) * W];
			for (int x = x0; x < x1; x++)
			{
				const float fx = (x + 0.5f) * TW / W - 0.5f;
				const int xa = std::clamp(int(std::floor(fx)), 0, TW - 1), xb = std::min(xa + 1, TW - 1);
				const float wx = std::clamp(fx - xa, 0.0f, 1.0f);
				const float vx = (x - W * 0.5f) / (W * 0.62f);
				const float vig = std::max(0.25f, 1.0f - 0.55f * (vx * vx + vy * vy));
				int ch[3];
				for (int c = 0; c < 3; c++)
				{
					const float top = small[y0][xa][c] * (1 - wx) + small[y0][xb][c] * wx;
					const float bot = small[y1][xa][c] * (1 - wx) + small[y1][xb][c] * wx;
					ch[c] = int((top * (1 - wy) + bot * wy) * vig * floor_k);
				}
				row[x] = Rgb(uint8_t(std::min(255, ch[0])), uint8_t(std::min(255, ch[1])), uint8_t(std::min(255, ch[2])));
			}
		}
	});
	// a faint horizon line on the floor
	const int fy = int(floor_y);
	for (int x = 0; x < W && floor; x++)
	{
		const float k = 1.0f - std::abs(x - W * 0.5f) / (W * 0.5f);
		uint32_t& p = bd.px[size_t(fy) * W + x];
		p = Add32(p, Rgb(uint8_t(30 * k), uint8_t(26 * k), uint8_t(52 * k)));
	}
}

// ---- one cover in 3D ------------------------------------------------------------------------------------
struct Placed
{
	const CoverTex* tex = nullptr;
	float d = 0; // offset from the selection (fractional while gliding)
	float cx = 0, dist = kCamDist; // centre: x, distance from the eye
	float a = 0, b = 0; // x(t) = cx + a*t, dist(t) = dist + b*t, t in [-0.5, 0.5]
	float wh = kCoverH; // world height
	uint32_t bright = 256; // 0..256
	uint32_t alpha = 256; // fade at the ends of the shelf
	int sx0 = 0, sx1 = 0; // screen columns
	int index = -1; // the game's place on the shelf
};

bool Place(Placed& p, const CoverTex* tex, float d)
{
	p.tex = tex;
	p.d = d;
	const float ad = std::abs(d), sgn = d < 0 ? -1.0f : 1.0f;
	const float k = std::min(ad, 1.0f);
	const float e = k * k * (3 - 2 * k); // smoothstep
	const float x = ad <= 1 ? sgn * kSideX * e : sgn * (kSideX + (ad - 1) * kSideStep);
	const float z = kSideZ * e;
	const float ang = kSideAngle * e;
	const float aspect = float(tex->w[0]) / float(tex->h[0]);
	const float ww = kCoverH * aspect;
	p.cx = x;
	p.dist = kCamDist + z;
	p.a = ww * std::cos(ang);
	// the end towards the middle stands further back: t = +0.5 for a left cover, -0.5 for a right one
	p.b = (d < 0 ? 1.0f : -1.0f) * ww * std::sin(ang);
	p.wh = kCoverH;
	float br = 1.0f - 0.40f * e - 0.07f * std::max(0.0f, ad - 1);
	p.bright = uint32_t(std::clamp(br, 0.25f, 1.0f) * 256);
	p.alpha = uint32_t(std::clamp((kVisible - ad) / 1.0f, 0.0f, 1.0f) * 256);
	// screen extent
	float xs[2];
	for (int i = 0; i < 2; i++)
	{
		const float t = i == 0 ? -0.5f : 0.5f;
		const float dd = p.dist + p.b * t;
		if (dd < 50)
			return false;
		xs[i] = W * 0.5f + kFocal * (p.cx + p.a * t) / dd;
	}
	p.sx0 = int(std::floor(std::min(xs[0], xs[1])));
	p.sx1 = int(std::ceil(std::max(xs[0], xs[1])));
	return p.sx1 > 0 && p.sx0 < W && p.alpha > 0;
}

// Draws columns [x0, x1) of one placed cover: the cover itself and its reflection on the floor.
void DrawCover(const Placed& p, uint32_t* surf, int x0, int x1)
{
	const CoverTex& t = *p.tex;
	const int cx0 = std::max(x0, p.sx0), cx1 = std::min(x1, p.sx1);
	for (int x = cx0; x < cx1; x++)
	{
		const float X = (x + 0.5f - W * 0.5f) / kFocal;
		const float den = p.a - X * p.b;
		if (std::abs(den) < 1e-4f)
			continue;
		const float tt = (X * p.dist - p.cx) / den; // -0.5 .. 0.5
		if (tt < -0.5f || tt > 0.5f)
			continue;
		const float dd = p.dist + p.b * tt;
		const float top = kHorizon - kFocal * (p.wh - kCamY) / dd;
		const float bot = kHorizon + kFocal * kCamY / dd;
		const float span = bot - top;
		// mip level from the vertical scale
		int l = 0;
		const float scale = span / float(t.h[0]);
		if (scale < 0.38f)
			l = 2;
		else if (scale < 0.75f)
			l = 1;
		const int tw = t.w[l], th = t.h[l];
		const uint32_t* px = t.px[l].data();
		const float u = (tt + 0.5f) * tw - 0.5f;
		const int u0 = std::clamp(int(std::floor(u)), 0, tw - 1), u1 = std::min(u0 + 1, tw - 1);
		const uint32_t fu = uint32_t(std::clamp(u - std::floor(u), 0.0f, 1.0f) * 256);
		const uint32_t* c0 = px + size_t(u0) * th;
		const uint32_t* c1 = px + size_t(u1) * th;
		const float dv = th / span;
		// edge columns: soften the vertical edges a little
		uint32_t edge = 256;
		if (x == p.sx0 || x == p.sx1 - 1)
			edge = 140;
		const uint32_t bright = p.bright;
		const uint32_t alpha = (p.alpha * edge) >> 8;

		// fixed point: v in 16.16
		const int32_t vmax = (th - 1) << 16;
		auto sample = [&](int32_t v) -> uint32_t {
			v = std::clamp(v, 0, vmax - 1);
			const int y0 = v >> 16;
			const uint32_t fv = uint32_t(v >> 8) & 0xff;
			const uint32_t a0 = Lerp32(c0[y0], c0[y0 + 1], fv);
			const uint32_t a1 = Lerp32(c1[y0], c1[y0 + 1], fv);
			return Lerp32(a0, a1, fu);
		};
		const int32_t dv16 = int32_t(dv * 65536.0f);

		// the cover: full rows in the middle, partial coverage on the first and last row
		const int ytop = std::max(0, int(std::floor(top)));
		const int ybot = std::min(H - 1, int(std::ceil(bot)) - 1);
		int32_t v = int32_t(((ytop + 0.5f - top) * dv - 0.5f) * 65536.0f);
		uint32_t* d = surf + size_t(ytop) * W + x;
		for (int y = ytop; y <= ybot; y++, v += dv16, d += W)
		{
			uint32_t a = alpha;
			if (y == ytop || y == ybot)
			{
				float cov = 1.0f;
				if (y < top)
					cov -= top - y;
				if (y + 1 > bot)
					cov -= (y + 1) - bot;
				if (cov <= 0)
					continue;
				a = (alpha * uint32_t(cov * 256)) >> 8;
			}
			const uint32_t c = Scale32(sample(v), bright);
			*d = a >= 256 ? c : Lerp32(*d, c, a);
		}
		// the reflection, fading out, mirrored from the cover's bottom edge up
		const float rlen = span * kReflect;
		const int r0 = std::max(0, int(std::ceil(bot)));
		const int r1 = std::min(H - 1, int(bot + rlen));
		const float inv_rlen = 1.0f / rlen;
		int32_t rv = int32_t((float(th - 1) - (r0 + 0.5f - bot) * dv) * 65536.0f);
		uint32_t* rd = surf + size_t(r0) * W + x;
		for (int y = r0; y <= r1; y++, rv -= dv16, rd += W)
		{
			const float k = (y + 0.5f - bot) * inv_rlen;
			if (k >= 1)
				break;
			const uint32_t a = uint32_t(0.30f * (1 - k) * (1 - k) * alpha);
			if (a == 0)
				continue;
			*rd = Lerp32(*rd, Scale32(sample(std::max(0, rv)), bright), a);
		}
	}
}

// The glow behind the middle cover, in the cover's average colour.
void DrawGlow(const Placed& p, uint32_t* surf, int x0, int x1, float strength)
{
	if (strength <= 0)
		return;
	const float top = kHorizon - kFocal * (p.wh - kCamY) / p.dist;
	const float bot = kHorizon + kFocal * kCamY / p.dist;
	const float l = float(p.sx0), r = float(p.sx1);
	const float R = 70.0f;
	const uint32_t col = p.tex->average;
	const int gx0 = std::max(x0, int(l - R)), gx1 = std::min(x1, int(r + R));
	const int gy0 = std::max(0, int(top - R)), gy1 = std::min(H, int(bot + R * 0.6f));
	for (int y = gy0; y < gy1; y++)
	{
		const float dy = std::max({top - y, 0.0f, y - bot});
		const bool inside_rows = dy == 0;
		uint32_t* row = surf + size_t(y) * W;
		for (int x = gx0; x < gx1; x++)
		{
			if (inside_rows && x >= int(l) && x < int(r))
			{
				x = int(r) - 1; // the cover covers this part
				continue;
			}
			const float dx = std::max({l - x, 0.0f, x - r});
			const float dist2 = dx * dx + dy * dy;
			if (dist2 >= R * R)
				continue;
			const float k = 1 - std::sqrt(dist2) / R;
			const uint32_t a = uint32_t(k * k * strength * 0.85f * 256);
			row[x] = Add32(row[x], Scale32(col, a));
		}
	}
}

// ---- input: left/right with key repeat that speeds up -------------------------------------------------
struct Repeat
{
	double next = 0, since = 0;
	bool held = false;
	bool Fire(bool down, double now)
	{
		if (!down)
		{
			held = false;
			return false;
		}
		if (!held)
		{
			held = true;
			since = now;
			next = now + 0.32;
			return true;
		}
		if (now >= next)
		{
			next = now + (now - since > 1.4 ? 0.045 : 0.095);
			return true;
		}
		return false;
	}
};

void CenterText(int y, const std::string& s, int scale, uint32_t color)
{
	const std::string fit = FitText(s, scale, W - 200);
	DrawText((W - TextWidth(fit.c_str(), scale)) / 2, y, fit.c_str(), scale, color);
}

bool Confirm(const char* question)
{
	std::vector<uint32_t> saved(ps5video::Surface(), ps5video::Surface() + size_t(W) * H);
	ps5input::Poll();
	uint32_t prev = ps5input::Pad(0).buttons;
	ps5video::DarkenRect(0, 0, W, H);
	const int bw = 900, bh = 240, bx = (W - bw) / 2, by = (H - bh) / 2;
	ps5video::FillRect(bx - 3, by - 3, bw + 6, bh + 6, Rgb(150, 125, 255));
	ps5video::FillRect(bx, by, bw, bh, Rgb(26, 24, 48));
	DrawText(bx + 50, by + 50, FitText(T(question), 5, bw - 100).c_str(), 5, Rgb(240, 240, 250));
	DrawText(bx + 50, by + 160, (std::string(icon::Cross) + " " + T("Yes") + "       " + icon::Circle + " " + T("No")).c_str(), 3, Rgb(170, 160, 210));
	ps5video::Present(0, 0, 0, 0, true);
	for (;;)
	{
		ps5input::Poll();
		const uint32_t cur = ps5input::Pad(0).buttons;
		const uint32_t down = cur & ~prev;
		prev = cur;
		if (down & SCE_PAD_BUTTON_CROSS)
			return true;
		if (down & (SCE_PAD_BUTTON_CIRCLE | SCE_PAD_BUTTON_OPTIONS))
		{
			memcpy(ps5video::Surface(), saved.data(), saved.size() * 4);
			return false;
		}
		ps5video::Present(0, 0, 1, 1, true);
	}
}

// ---- state kept between visits to the shelf (the game list, its covers) -----------------------------------
struct ShelfState
{
	std::vector<GameInfo> scanned; // the whole library
	std::vector<GameInfo> all; // what the settings show of it (clones, incomplete sets)
	bool shown_clones = true, shown_incomplete = false;
	int family = -1; // the maker the shelf shows (L3 / R3)
	char letter = 0; // and the letter (Up / Down): '#' for titles that start with a digit or a sign, 'A'..'Z'
	std::vector<GameInfo> games; // the games on the shelf: that maker's, under that letter
	CoverService covers;
	std::vector<CoverPtr> slots;
	bool started = false;
	bool downloads = true;
	std::string tab_sel[tabs::kCount]; // each storage tab's selected game, kept between visits to the shelf
};
ShelfState& S()
{
	static ShelfState* s = new ShelfState(); // never destroyed: the cover thread may outlive main's statics
	return *s;
}

std::shared_ptr<CoverTex> LoadingCard()
{
	static std::shared_ptr<CoverTex> card;
	if (card)
		return card;
	const int w = 716, h = kCoverTexH;
	auto tex = std::make_shared<CoverTex>();
	int lw = w, lh = h;
	for (int l = 0; l < CoverTex::kLevels; l++)
	{
		tex->w[l] = lw;
		tex->h[l] = lh;
		tex->px[l].resize(size_t(lw) * lh);
		for (int x = 0; x < lw; x++)
			for (int y = 0; y < lh; y++)
			{
				const bool border = x < 3 || y < 3 || x >= lw - 3 || y >= lh - 3;
				const float t = float(y) / lh;
				tex->px[l][size_t(x) * lh + y] = border ? Rgb(80, 70, 130) : Rgb(uint8_t(36 - 14 * t), uint8_t(32 - 12 * t), uint8_t(64 - 26 * t));
			}
		lw /= 2;
		lh /= 2;
	}
	tex->average = Rgb(60, 50, 110);
	card = tex;
	return card;
}

// The tabs that have games: "All games" first, then "Favorites" when one of the games is (2.3, fbneo-ps5#5), then
// each family present in the library.
std::vector<Family> Tabs(const std::vector<GameInfo>& all)
{
	std::vector<Family> tabs = {Family::All};
	for (const GameInfo& g : all)
		if (favs::Has(g.file_base))
		{
			tabs.push_back(Family::Favorites);
			break;
		}
	for (int f = 1; f < int(Family::Count); f++)
		for (const GameInfo& g : all)
			if (g.family == Family(f))
			{
				tabs.push_back(Family(f));
				break;
			}
	return tabs;
}

std::vector<GameInfo> InFamily(const std::vector<GameInfo>& all, Family f)
{
	if (f == Family::All)
		return all;
	std::vector<GameInfo> out;
	for (const GameInfo& g : all)
		if (f == Family::Favorites ? favs::Has(g.file_base) : g.family == f)
			out.push_back(g);
	return out;
}

// The letter tab of a game: its title's first letter, '#' for a digit or anything else.
char LetterOf(const GameInfo& g)
{
	const unsigned char c = g.title.empty() ? '#' : (unsigned char)g.title[0];
	return isalpha(c) ? char(toupper(c)) : '#';
}

constexpr const char* kLetters = "#ABCDEFGHIJKLMNOPQRSTUVWXYZ";

// Which letters have games among `games` (indexes into kLetters).
std::vector<bool> LettersWithGames(const std::vector<GameInfo>& games)
{
	std::vector<bool> has(27, false);
	for (const GameInfo& g : games)
		has[size_t(strchr(kLetters, LetterOf(g)) - kLetters)] = true;
	return has;
}

// `want` if it has games, else the nearest letter after it that has some (then before it); 0 when none has.
char NearestLetter(const std::vector<bool>& has, char want)
{
	const char* p = want ? strchr(kLetters, want) : nullptr;
	const int at = p ? int(p - kLetters) : 0;
	for (int d = 0; d < 27; d++)
	{
		if (at + d < 27 && has[size_t(at + d)])
			return kLetters[at + d];
		if (at - d >= 0 && has[size_t(at - d)])
			return kLetters[at - d];
	}
	return 0;
}

std::vector<GameInfo> InLetter(const std::vector<GameInfo>& games, char letter)
{
	std::vector<GameInfo> out;
	for (const GameInfo& g : games)
		if (LetterOf(g) == letter)
			out.push_back(g);
	return out;
}

// The library as the settings show it.
std::vector<GameInfo> Visible(const std::vector<GameInfo>& scanned)
{
	const Settings& cfg = Config();
	auto shown = [&](const GameInfo& g) { return g.complete || cfg.show_incomplete; };
	// with clones hidden a clone still shows when its parent doesn't (only the clone's ROMs are here, say)
	std::unordered_set<std::string> parents;
	for (const GameInfo& g : scanned)
		if (!g.clone && shown(g))
			parents.insert(g.file_base);
	std::vector<GameInfo> out;
	for (const GameInfo& g : scanned)
		if (shown(g) && (!g.clone || cfg.show_clones || !parents.count(g.parent)))
			out.push_back(g);
	return out;
}

void Loading(const char* text)
{
	ps5video::FillRect(0, 0, W, H, Rgb(12, 10, 26));
	DrawText(80, 50, "FBNeo PS5", 6, Rgb(150, 125, 255));
	CenterText(H / 2 - 20, T(text), 4, Rgb(220, 220, 235));
	ps5video::Present(0, 0, 0, 0, true);
}

// ---- storage tabs (Internal, USB, Network: fe_tabs.h), and what the shares are doing (the Network tab) ---------
// From Snes9x PS5 (thatboialex's shelf tabs), as NES FCEUmm PS5 1.1 has them. The maker and letter tabs work inside the
// storage tab.
// A tab's name on the screen (USB is a name; the log keeps tabs::Name in English).
const char* TabLabel(int t)
{
	return t == tabs::Usb ? tabs::Name(t) : T(tabs::Name(t));
}

// The tab bar, centred at the top: Internal, USB (only with a USB game), Network. L1 / R1 stand at its ends.
constexpr int kTabsY = 8, kTabsH = 46;
void DrawTabs(const int counts[tabs::kCount], int active)
{
	constexpr int scale = 3, padx = 30, gap = 16, y = kTabsY, h = kTabsH;
	int widths[tabs::kCount] = {};
	int total = 0, shown = 0;
	for (int t = 0; t < tabs::kCount; t++)
		if (tabs::Shown(counts, t))
			total += (widths[t] = TextWidth(TabLabel(t), scale) + 2 * padx) + (shown++ ? gap : 0);
	int x = (W - total) / 2;
	const uint32_t dim = Rgb(150, 146, 185);
	if (shown > 1)
	{
		DrawText(x - 24 - TextWidth(icon::L1, scale), y + 8, icon::L1, scale, dim);
		DrawText(x + total + 24, y + 8, icon::R1, scale, dim);
	}
	for (int t = 0; t < tabs::kCount; t++)
	{
		if (!widths[t])
			continue;
		const bool on = t == active;
		ps5video::FillRect(x, y, widths[t], h, on ? Rgb(78, 62, 170) : Rgb(32, 30, 58));
		if (on)
			ps5video::FillRect(x, y + h - 4, widths[t], 4, Rgb(170, 150, 255));
		DrawText(x + padx, y + 8, TabLabel(t), scale, on ? Rgb(245, 245, 252) : dim);
		x += widths[t] + gap;
	}
}

struct NetLine
{
	std::string text; // in the player's language
	uint32_t color;
	bool ready; // a share that is up: only an empty Network tab lists those
};
struct NetView
{
	std::vector<NetLine> lines;
	int shares = 0, waiting = 0, ready = 0;
};

// What the shares answer, a line for each share. `since` is when each was first seen connecting.
NetView NetStatus(std::map<std::string, double>& since, double now)
{
	NetView v;
	for (const NetfsShareInfo& s : netfs_shares())
	{
		v.shares++;
		if (s.state == NetfsState::Idle || s.state == NetfsState::Connecting)
		{
			v.waiting++;
			const double t0 = since.emplace(s.mount_point, now).first->second;
			char text[256];
			snprintf(text, sizeof(text), T("Connecting to %s... %d s"), s.label.c_str(), int(now - t0));
			v.lines.push_back({text, Rgb(205, 200, 235), false});
			continue;
		}
		since.erase(s.mount_point);
		if (s.state == NetfsState::Ready)
		{
			v.ready++;
			char text[256];
			snprintf(text, sizeof(text), T("%s: connected, no games found."), s.label.c_str());
			v.lines.push_back({text, Rgb(205, 200, 235), true});
		}
		else
		{
			// netfs's own reason stays in English (it is the log's text too)
			char text[256];
			snprintf(text, sizeof(text), T("%s is not available."), s.label.c_str());
			v.lines.push_back({s.error.empty() ? std::string(text) : s.error, Rgb(255, 150, 150), false});
		}
	}
	return v;
}

// The same, with a bar under the text: fraction 0..1, or below 0 for none.
void LoadingProgress(const char* text, float fraction)
{
	ps5video::FillRect(0, 0, W, H, Rgb(12, 10, 26));
	DrawText(80, 50, "FBNeo PS5", 6, Rgb(150, 125, 255));
	CenterText(H / 2 - 20, text, 4, Rgb(220, 220, 235));
	if (fraction >= 0)
	{
		const int bw = 800, bh = 16, bx = (W - bw) / 2, by = H / 2 + 60;
		ps5video::FillRect(bx, by, bw, bh, Rgb(40, 36, 70));
		ps5video::FillRect(bx, by, int(bw * std::min(1.0f, fraction)), bh, Rgb(150, 125, 255));
	}
	ps5video::Present(0, 0, 0, 0, true);
}
// 2.3: the star of a favorite (PromptFont's U+2605), and its colour
constexpr const char* kStar = "\xE2\x98\x85";
const uint32_t kStarColor = Rgb(255, 204, 64);

// The star on a favorite's card: a dark disc with a gold ring, the star in it, centred on (cx, cy).
void DrawStarBadge(int cx, int cy)
{
	constexpr int r = 34;
	uint32_t* surf = ps5video::Surface();
	for (int y = std::max(0, cy - r - 1); y <= std::min(H - 1, cy + r + 1); y++)
		for (int x = std::max(0, cx - r - 1); x <= std::min(W - 1, cx + r + 1); x++)
		{
			const float d = std::sqrt(float((x - cx) * (x - cx) + (y - cy) * (y - cy)));
			if (d > r + 0.5f)
				continue;
			uint32_t& p = surf[size_t(y) * W + x];
			const uint32_t edge = uint32_t(std::clamp(r + 0.5f - d, 0.0f, 1.0f) * 256);
			p = Lerp32(p, d > r - 3 ? kStarColor : Rgb(22, 18, 44), (edge * (d > r - 3 ? 256u : 215u)) >> 8);
		}
	DrawText(cx - TextWidth(kStar, 5) / 2, cy - 29, kStar, 5, kStarColor);
}

// ---- 2.6 (fbneo-ps5#9): the list view -------------------------------------------------------------------------------
// The games of the storage tab, the maker and the letter as a list on the left (a page of kListRows), the selected game's
// cover and details on the right; Up / Down a game, L2 / R2 a page, Left / Right the letter. The touch pad switches
// between it and the shelf (Settings > Library view too).
constexpr int kListX = 60, kListY = 212, kListW = 1030, kListRowH = 52, kListRows = 14;
constexpr int kCoverBoxX = 1150, kCoverBoxY = 212, kCoverBoxW = 690, kCoverBoxH = 440;

// A cover flat, as large as fits in the box at its own shape, centred; bilinear from the mip level nearest its size, the
// bands of columns on the pool.
void DrawFlatCover(Pool& pool, const CoverTex& t, int bx, int by, int bw, int bh)
{
	const float s = std::min(float(bw) / float(t.w[0]), float(bh) / float(t.h[0]));
	const int dw = std::max(1, int(t.w[0] * s)), dh = std::max(1, int(t.h[0] * s));
	const int x0 = bx + (bw - dw) / 2, y0 = by + (bh - dh) / 2;
	const int l = s < 0.38f ? 2 : s < 0.75f ? 1 : 0;
	const int tw = t.w[l], th = t.h[l];
	const uint32_t* px = t.px[l].data();
	uint32_t* surf = ps5video::Surface();
	pool.Run([&](int bx0, int bx1) {
		const int xa = std::max({bx0, x0, 0}), xb = std::min({bx1, x0 + dw, W});
		for (int x = xa; x < xb; x++)
		{
			const float u = (x - x0 + 0.5f) * tw / dw - 0.5f;
			const int u0 = std::clamp(int(std::floor(u)), 0, tw - 1), u1 = std::min(u0 + 1, tw - 1);
			const uint32_t fu = uint32_t(std::clamp(u - std::floor(u), 0.0f, 1.0f) * 256);
			const uint32_t* c0 = px + size_t(u0) * th;
			const uint32_t* c1 = px + size_t(u1) * th;
			for (int y = std::max(0, y0); y < std::min(H, y0 + dh); y++)
			{
				const float v = (y - y0 + 0.5f) * th / dh - 0.5f;
				const int v0 = std::clamp(int(std::floor(v)), 0, th - 1), v1 = std::min(v0 + 1, th - 1);
				const uint32_t fv = uint32_t(std::clamp(v - std::floor(v), 0.0f, 1.0f) * 256);
				surf[size_t(y) * W + x] = Lerp32(Lerp32(c0[v0], c0[v1], fv), Lerp32(c1[v0], c1[v1], fv), fu);
			}
		}
	});
	// a thin frame in the shelf's accent
	const uint32_t edge = Rgb(150, 125, 255);
	ps5video::FillRect(x0 - 3, y0 - 3, dw + 6, 3, edge);
	ps5video::FillRect(x0 - 3, y0 + dh, dw + 6, 3, edge);
	ps5video::FillRect(x0 - 3, y0, 3, dh, edge);
	ps5video::FillRect(x0 + dw, y0, 3, dh, edge);
}

// The words for a card's picture when it is a title screen or a screenshot the player chose (Square), or "" for the flyer.
std::string ArtNote(CoverService& covers, int index, const CoverTex* tex, bool offline)
{
	const CoverArt art = covers.ArtOf(index);
	if (art == CoverArt::Flyer)
		return "";
	if (tex && tex->art == int(art))
		return T(art == CoverArt::Title ? "title screen" : "screenshot");
	if (covers.ArtMissing(index))
		return T(art == CoverArt::Title ? "no title screen on the server" : "no screenshot on the server");
	if (offline)
		return T(art == CoverArt::Title ? "title screen: next time online" : "screenshot: next time online");
	return T(art == CoverArt::Title ? "title screen: downloading" : "screenshot: downloading");
}

// A short message over the shelf ("Added to favorites"), in a box above the game's name (2.6: the list view: over the
// bottom of the cover, centred on it).
void DrawToast(const char* text, bool list_view = false)
{
	const int cx = list_view ? kCoverBoxX + kCoverBoxW / 2 : W / 2, by = list_view ? kCoverBoxY + kCoverBoxH - 90 : 712;
	const std::string fit = FitText(text, 3, list_view ? kCoverBoxW - 70 : W - 300);
	const int tw = TextWidth(fit.c_str(), 3), bw = tw + 70, bh = 58, bx = cx - bw / 2;
	ps5video::FillRect(bx - 3, by - 3, bw + 6, bh + 6, Rgb(150, 125, 255));
	ps5video::FillRect(bx, by, bw, bh, Rgb(26, 24, 48));
	DrawText(bx + 35, by + 13, fit.c_str(), 3, Rgb(240, 240, 250));
}
} // namespace

void ShelfShutdown()
{
	S().covers.Stop();
}

int DownloadBorders()
{
	const std::string pack = OrbisDir("borders");
	if (!Config().border_download)
	{
		// border_download=0: no downloads at all (Auto uses what is in the folder)
		OrbisLog("[border] the borders of the library asked for, but border_download=0: nothing downloaded");
		return 0;
	}
	const std::vector<WantedCover> wanted = border::MissingBorders(pack, S().all);
	border::WriteWantedBorders(pack, wanted);
	OrbisLog("[border] the borders of the library asked for: %zu to download", wanted.size());
	return int(wanted.size());
}

std::string Shelf()
{
	Settings& cfg = Config();
	ShelfState& st = S();
	FBNEO_STAGE(Shelf, "pool");
	Pool pool;

	favs::Load(); // 2.3: the favorites, read the first time the shelf opens
	FBNEO_STAGE(Shelf, "scan games");
	Loading("Looking for games...");
	std::vector<std::string> net_seen = netfs_mount_points(); // taken first: a share that connects during the scan is seen below
	// a big library takes a while the first time (each new set's archives are checked once): say how far it is,
	// redrawn at most ten times a second
	double drawn = Now();
	const ScanProgress progress = [&drawn](int stage, size_t done, size_t total) {
		const double now = Now();
		if (now - drawn < 0.1)
			return;
		drawn = now;
		char text[96];
		if (stage == 0)
			snprintf(text, sizeof(text), T("Looking for games... %zu found"), done);
		else
			snprintf(text, sizeof(text), T("Checking games... %d%% (%zu of %zu)"), total ? int(done * 100 / total) : 0, done, total);
		LoadingProgress(text, stage == 0 ? -1.0f : total ? float(done) / float(total) : 0.f);
	};
	st.scanned = ScanGames(progress);
	st.shown_clones = cfg.show_clones;
	st.shown_incomplete = cfg.show_incomplete;
	std::vector<GameInfo> games = Visible(st.scanned);
	bool same = games.size() == st.all.size();
	for (size_t i = 0; same && i < games.size(); i++)
		same = games[i].path == st.all[i].path;
	if (!ShelfDownloads() && (!same || !st.started))
	{
		// the console: covers come from the prefetch at start (fe_prefetch.h); new ones restart the app
		FBNEO_STAGE(Shelf, "wanted covers");
		CoversRestartIfNeeded(games, cfg.covers_download, false, Loading);
	}
	st.all = games;
	// 2.6: border_download=0: what an earlier Download all borders (or game) asked of the helper is taken back
	if (!cfg.border_download && border::ClearBorderLists(OrbisDir("borders")))
		OrbisLog("[border] border_download=0: the helper's border lists emptied");
	NetCheck checking; // checks the sets on shares while the shelf is up; stops with it (a game owns the core's tables)
	checking.Add();
	int checked_seen = 0;
	double checked_refreshed = Now();

	// -- tabs: the storage tab (L1 / R1) and, inside it, the maker (L3 / R3) and the letter (Up / Down); st.games is
	// what the three leave
	for (const GameInfo& g : st.all)
		if (g.path == cfg.last_rom)
			st.tab_sel[tabs::Of(g)] = g.path; // the game played last is where its tab opens
	int counts[tabs::kCount];
	int stab = cfg.last_tab;
	std::vector<Family> ftabs = {Family::All};
	std::vector<GameInfo> in_family; // the storage tab's games of the maker shown
	int tab = 0;
	int n = 0, sel = 0;
	float pos = 0;
	double sel_since = Now();
	double tab_since = -10.0;
	bool tab_chosen = false; // the player pressed L1 / R1: an empty tab is then left as it is
	std::map<std::string, double> net_since; // when each share was first seen connecting
	NetView net;
	std::string net_key;
	bool rescan = false; // Square on the Network tab
	// the shares are connecting again (Square with one down, Settings > Network shares): once every one has answered,
	// the library is scanned again and the check pass goes on, whether or not the list of connected shares changed
	bool reload_wait = false;
	auto Reloading = [] {
		for (const NetfsShareInfo& sh : netfs_shares())
			if (sh.state == NetfsState::Idle || sh.state == NetfsState::Connecting)
				return true;
		return false;
	};
	// The games of the storage tab, the maker and the letter, the selection on `keep` (else the first game). `letter`:
	// the letter to show (0: the one `keep` is under, else the one shown, else the nearest that has games). restart:
	// the cover service starts again even when the list is the same (the shelf opens on a library that changed).
	auto Fill = [&](const std::string& keep, char letter, bool restart) {
		std::vector<GameInfo> local;
		for (const GameInfo& g : st.all)
			if (tabs::Of(g) == stab)
				local.push_back(g);
		ftabs = Tabs(local);
		tab = 0;
		for (size_t i = 0; i < ftabs.size(); i++)
			if (int(ftabs[i]) == cfg.shelf_family)
				tab = int(i);
		in_family = InFamily(local, ftabs[size_t(tab)]);
		if (!letter)
		{
			letter = st.letter ? st.letter : cfg.shelf_letter.empty() ? '#' : cfg.shelf_letter[0];
			for (const GameInfo& g : in_family)
				if (g.path == keep)
					letter = LetterOf(g);
		}
		letter = NearestLetter(LettersWithGames(in_family), letter);
		std::vector<GameInfo> list = InLetter(in_family, letter);
		// the same games, named the same (the cover is looked up by these): the covers are left as they are
		bool same_list = list.size() == st.games.size();
		for (size_t i = 0; same_list && i < list.size(); i++)
		{
			const GameInfo &a = list[i], &b = st.games[i];
			same_list = a.path == b.path && a.nointro == b.nointro && a.title == b.title;
		}
		st.family = int(ftabs[size_t(tab)]);
		st.letter = letter;
		if (letter)
			cfg.shelf_letter = std::string(1, letter);
		if (restart || !same_list || !st.started || st.downloads != cfg.covers_download)
		{
			st.games = std::move(list);
			st.slots.assign(st.games.size(), nullptr);
			st.downloads = cfg.covers_download;
			FBNEO_STAGE(Shelf, "cover service start");
			st.covers.Start(st.games, cfg.covers_download && ShelfDownloads(), cfg.covers_download && BackgroundCovers());
			st.started = true;
		}
		else
			st.games = std::move(list); // the same games, with their check state as it is now
		n = int(st.games.size());
		sel = 0;
		for (int i = 0; i < n; i++)
			if (st.games[size_t(i)].path == keep)
				sel = i;
		pos = float(sel);
		sel_since = Now();
		if (n > 0)
			st.covers.SetFocus(sel);
	};
	// Opens storage tab `want` (or the tab that fits when it has nothing to show, see tabs::Resolve) on the game
	// `keep`, or on the one that tab had selected.
	auto OpenTab = [&](int want, const std::string& keep, bool restart) {
		tabs::Count(st.all, counts);
		const bool share_set_up = !netfs_shares().empty();
		stab = tabs::Resolve(counts, want, tab_chosen || (want == tabs::Network && share_set_up), share_set_up);
		Fill(keep.empty() ? st.tab_sel[stab] : keep, 0, restart);
		cfg.last_tab = stab;
		OrbisLog("[shelf] tab %s: %d game(s) (%s, %c: %d)", tabs::Name(stab), counts[stab], FamilyName(ftabs[size_t(tab)]),
			st.letter ? st.letter : '-', n);
	};
	// what the shares answer, for the Network tab; true when a line changed (a second ticked, a share came or went)
	auto RefreshNet = [&](double at) {
		net = NetStatus(net_since, at);
		std::string key;
		for (const NetLine& l : net.lines)
			key += l.text + "\n";
		const bool changed = key != net_key;
		net_key = key;
		return changed;
	};
	OpenTab(cfg.last_tab, "", !same); // on the game played last when it is on that tab (tab_sel)
	RefreshNet(Now());

	Backdrop bd_cur, bd_old;
	float fade = 1.0f; // 0..1: old -> cur
	FBNEO_STAGE(Shelf, "build backdrop");
	BuildBackdrop(pool, bd_cur, nullptr, cfg.shelf_view != 1);
	FBNEO_STAGE(Shelf, "first frame");
	const CoverTex* bd_wanted = nullptr;

	Repeat rep_l, rep_r, rep_l2, rep_r2, rep_u, rep_d;
	int list_top = 0; // 2.6: the list view's first row shown
	ps5input::Poll();
	uint32_t prev = ps5input::Pad(0).buttons;
	double last = Now();
	bool dirty = true;
	double next_net = Now() + 0.5;
	int last_status = -1;
	std::string toast; // 2.3: a short message over the shelf ("Added to favorites"), English (T() when drawn)
	double toast_until = 0;
	std::string hint_logged; // the hint line as last logged

	for (;;)
	{
		FBNEO_STAGE(Shelf, "loop");
		const double now = Now();
		const float dt = float(std::min(0.05, now - last));
		last = now;

		// -- shares: one that connected (or dropped out) after the scan changes what is on the shelf; so do the
		// background check's results (a set found incomplete leaves the shelf, unless incomplete sets are shown)
		if (now >= next_net)
		{
			next_net = now + 0.5;
			for (const std::string& ev : netfs_take_events())
			{
				OrbisLog("[net] %s", ev.c_str());
				ProsperoNotify("FBNeo PS5: %s", ev.c_str());
			}
			std::vector<std::string> mounts = netfs_mount_points();
			// the check pass's results count when it is done, or a minute after the last look
			const int resolved = checking.Resolved();
			const bool checked = resolved != checked_seen && (!checking.Busy() || now - checked_refreshed >= 60.0);
			const bool reloaded = reload_wait && netfs_mount_finished();
			if (reloaded)
				reload_wait = false;
			if (mounts != net_seen || checked || rescan || reloaded)
			{
				if (rescan)
					Loading("Scanning the network shares...");
				rescan = false;
				net_seen = mounts;
				checked_seen = resolved;
				checked_refreshed = now;
				const std::string keep = n > 0 ? st.games[size_t(sel)].path : std::string();
				st.scanned = ScanGames();
				std::vector<GameInfo> fresh = Visible(st.scanned);
				if (!ShelfDownloads()) // the console: covers of games that came late are fetched by the prefetch of a restart
					CoversRestartIfNeeded(fresh, cfg.covers_download, false, Loading);
				st.all = std::move(fresh);
				checking.Add();
				OpenTab(stab, keep, false); // the covers start again only when the tab's games or their names changed
				dirty = true;
			}
			if (RefreshNet(now) && stab == tabs::Network)
				dirty = true;
		}

		// -- input
		ps5input::Poll();
		const uint32_t cur = ps5input::Pad(0).buttons;
		const uint32_t down = cur & ~prev;
		prev = cur;
		const int old_sel = sel;
		const bool list_view = cfg.shelf_view == 1; // 2.6 (fbneo-ps5#9)
		if (n > 0 && !list_view)
		{
			if (rep_l.Fire(cur & SCE_PAD_BUTTON_LEFT, now))
				sel = std::max(0, sel - 1);
			if (rep_r.Fire(cur & SCE_PAD_BUTTON_RIGHT, now))
				sel = std::min(n - 1, sel + 1);
			// L2 / R2 skip 10 games (L1 / R1 did up to 2.0, as in the other ports)
			if (rep_l2.Fire(cur & SCE_PAD_BUTTON_L2, now))
				sel = std::max(0, sel - 10);
			if (rep_r2.Fire(cur & SCE_PAD_BUTTON_R2, now))
				sel = std::min(n - 1, sel + 10);
		}
		else if (n > 0)
		{
			// the list: Up / Down a game, L2 / R2 a page (the first / last game at the ends)
			if (rep_u.Fire(cur & SCE_PAD_BUTTON_UP, now))
				sel = std::max(0, sel - 1);
			if (rep_d.Fire(cur & SCE_PAD_BUTTON_DOWN, now))
				sel = std::min(n - 1, sel + 1);
			if (rep_l2.Fire(cur & SCE_PAD_BUTTON_L2, now))
				sel = std::max(0, sel - kListRows);
			if (rep_r2.Fire(cur & SCE_PAD_BUTTON_R2, now))
				sel = std::min(n - 1, sel + kListRows);
		}
		// Up / Down (the list: Left / Right): the previous / next letter that has games; L3 / R3 (the sticks pressed): the
		// previous / next maker (the letter kept when that maker has games under it; L2 / R2 did up to 2.0). The selection
		// stays on the same game when it is still shown.
		const uint32_t letter_bits = list_view ? (SCE_PAD_BUTTON_LEFT | SCE_PAD_BUTTON_RIGHT) : (SCE_PAD_BUTTON_UP | SCE_PAD_BUTTON_DOWN);
		const uint32_t letter_next = list_view ? SCE_PAD_BUTTON_RIGHT : SCE_PAD_BUTTON_DOWN;
		const bool letter_key = (down & letter_bits) != 0;
		const uint32_t maker_bits = down & (SCE_PAD_BUTTON_L3 | SCE_PAD_BUTTON_R3);
		const bool maker_key = maker_bits != 0 && maker_bits != (SCE_PAD_BUTTON_L3 | SCE_PAD_BUTTON_R3) && ftabs.size() > 1;
		if (letter_key || maker_key)
		{
			const std::string keep = n > 0 ? st.games[size_t(sel)].path : cfg.last_rom;
			char letter = 0;
			if (maker_key)
			{
				const int dir = (down & SCE_PAD_BUTTON_R3) ? 1 : -1;
				cfg.shelf_family = int(ftabs[size_t((tab + dir + int(ftabs.size())) % int(ftabs.size()))]);
			}
			else
			{
				const std::vector<bool> has = LettersWithGames(in_family);
				const int dir = (down & letter_next) ? 1 : -1;
				const char* p = st.letter ? strchr(kLetters, st.letter) : nullptr;
				int at = p ? int(p - kLetters) : 0;
				for (int i = 0; i < 27; i++)
				{
					at = (at + dir + 27) % 27;
					if (has[size_t(at)])
						break;
				}
				letter = has[size_t(at)] ? kLetters[at] : st.letter;
			}
			Fill(keep, letter, false);
			sel_since = now;
			tab_since = now;
			OrbisLog("[shelf] tab %s, %s, %c: %d game(s)", tabs::Name(stab), FamilyName(ftabs[size_t(tab)]), st.letter ? st.letter : '-', n);
			dirty = true;
		}
		if (down & (SCE_PAD_BUTTON_L1 | SCE_PAD_BUTTON_R1))
		{
			// another storage tab (Internal, USB, Network): it opens on the game it had selected
			if (n > 0)
				st.tab_sel[stab] = st.games[size_t(sel)].path;
			tab_chosen = true;
			OpenTab(tabs::Step(counts, stab, (down & SCE_PAD_BUTTON_R1) ? 1 : -1), "", false);
			tab_since = now;
			dirty = true;
		}
		if (sel != old_sel)
		{
			st.covers.SetFocus(sel);
			sel_since = now;
			dirty = true;
		}
		if ((down & SCE_PAD_BUTTON_CROSS) && n > 0 && !st.games[size_t(sel)].disk.empty() &&
			st.games[size_t(sel)].disk_state != GameInfo::Disk::Found && !LookForDisk(&st.games[size_t(sel)], true))
		{
			// 2.2: a game whose hard disk image wasn't there at the scan, looked for again (it may have been copied
			// meanwhile): the console's folders, then the connected shares only (LookForDisk). One the scan found isn't
			// looked for here: the start does (with its own message if it is gone).
			const GameInfo& g = st.games[size_t(sel)];
			char text[1024];
			const std::string name = g.region.empty() ? g.title : g.title + " (" + g.region + ")";
			if (g.disk_state == GameInfo::Disk::TooLong)
				snprintf(text, sizeof(text), T("The hard disk image's path is too long (more than %d characters): move the "
											   "ROM folder nearer the top of the drive."), int(hdd::kMaxPath));
			else
				snprintf(text, sizeof(text), T("%s needs its hard disk image: copy MAME's %s into %s and press Cross again."),
					name.c_str(), g.disk_file.c_str(), g.disk_folder.c_str());
			OrbisLog("[shelf] %s: %s", g.file_base.c_str(), text);
			MessageBox("Hard disk image missing", text);
			// 2.3: the button that closed the box (Circle too) is not a press on the shelf
			ps5input::Poll();
			prev = ps5input::Pad(0).buttons;
			dirty = true;
		}
		else if ((down & SCE_PAD_BUTTON_CROSS) && n > 0)
		{
			cfg.last_rom = st.games[size_t(sel)].path;
			cfg.last_tab = stab;
			st.tab_sel[stab] = cfg.last_rom;
			cfg.Save();
			return st.games[size_t(sel)].path;
		}
		if ((down & SCE_PAD_BUTTON_CIRCLE) && n > 0)
		{
			// 2.3 (fbneo-ps5#5): Circle adds the game to the favorites, or takes it out of them. A favorite is a set's
			// name, so the same set on another storage tab is one too.
			const std::string path = st.games[size_t(sel)].path, set = st.games[size_t(sel)].file_base;
			bool saved = false;
			const bool fav = favs::Toggle(set, &saved);
			toast = !saved ? "Could not save the favorites." : fav ? "Added to favorites" : "Removed from favorites";
			toast_until = now + 2.0;
			std::string keep = path;
			const bool viewing_favs = ftabs[size_t(tab)] == Family::Favorites;
			if (viewing_favs && !fav)
			{
				// the game leaves the Favorites view: the selection goes to the next favorite under this letter (the one
				// before at its end, else the nearest letter's); with no favorite left on this storage tab, back to All
				// games, on the same game
				bool left = false;
				for (const GameInfo& h : in_family)
					left = left || favs::Has(h.file_base);
				if (!left)
					cfg.shelf_family = int(Family::All);
				else
				{
					keep.clear();
					for (int i = sel + 1; keep.empty() && i < n; i++)
						if (favs::Has(st.games[size_t(i)].file_base))
							keep = st.games[size_t(i)].path;
					for (int i = sel - 1; keep.empty() && i >= 0; i--)
						if (favs::Has(st.games[size_t(i)].file_base))
							keep = st.games[size_t(i)].path;
				}
			}
			else
				cfg.shelf_family = int(ftabs[size_t(tab)]); // the maker shown stays shown (Favorites may come or go)
			const float was_at = pos;
			Fill(keep, 0, false);
			if (!viewing_favs)
				pos = was_at; // the same games: a glide under way goes on
			OrbisLog("[shelf] %s: %s; tab %s, %s, %c: %d game(s); message: %s", set.c_str(),
				fav ? "favorite" : "not a favorite", tabs::Name(stab), FamilyName(ftabs[size_t(tab)]), st.letter ? st.letter : '-',
				n, T(toast.c_str()));
			dirty = true;
		}
		if (down & SCE_PAD_BUTTON_TRIANGLE)
		{
			// Settings > Network shares connects the shares again (netfs_reload), which needs no other netfs call
			// running: the check pass waits, and goes on (with what it had left) afterwards
			checking.Stop();
			SettingsMenu();
			if (Reloading())
				reload_wait = true; // the shares were changed or connected again: the pass goes on once they have answered
			else
				checking.Add();
			if (st.shown_clones != cfg.show_clones || st.shown_incomplete != cfg.show_incomplete)
			{
				// another view of the library: the tabs and the shelf again, the selection kept when it is shown
				const std::string keep = n > 0 ? st.games[size_t(sel)].path : cfg.last_rom;
				st.shown_clones = cfg.show_clones;
				st.shown_incomplete = cfg.show_incomplete;
				st.all = Visible(st.scanned);
				OpenTab(stab, keep, false);
				OrbisLog("[shelf] view: clones %s, incomplete sets %s: %d game(s)", cfg.show_clones ? "on" : "off",
					cfg.show_incomplete ? "on" : "off", n);
			}
			else if (st.downloads != cfg.covers_download)
			{
				st.downloads = cfg.covers_download;
				st.covers.Start(st.games, cfg.covers_download && ShelfDownloads(), cfg.covers_download && BackgroundCovers());
				st.slots.assign(st.games.size(), nullptr);
			}
			next_net = now; // a share added in Settings shows at once
			ps5input::Poll();
			prev = ps5input::Pad(0).buttons;
			dirty = true;
		}
		if ((down & SCE_PAD_BUTTON_SQUARE) && stab == tabs::Network)
		{
			// scan again, as PSFlycast's Square does on its Network tab: forget the folder listings, and connect the
			// shares that are down once more (that reloads them all, so the games come back as they connect)
			bool share_down = false;
			for (const NetfsShareInfo& sh : netfs_shares())
				share_down = share_down || sh.state == NetfsState::Failed || sh.state == NetfsState::Dead;
			netfs_rescan();
			if (share_down)
			{
				checking.Stop(); // it reads archives of the shares that are about to be disconnected
				netfs_reload();
				net_since.clear();
				reload_wait = true; // scanned again, and the pass goes on, once every share has answered
			}
			rescan = !share_down;
			next_net = now;
			dirty = true;
			OrbisLog("[shelf] network tab: scan again%s", share_down ? ", reconnecting" : "");
		}
		else if ((down & SCE_PAD_BUTTON_SQUARE) && n > 0)
		{
			// 2.6 (fbneo-ps5#9): the card's picture: the flyer, the title screen, a screenshot, the flyer... (kept per set in
			// covers/art.txt); one that isn't here yet is fetched (a "not on the server" of before is asked again, as
			// Square's new try did up to 2.5), the card showing the flyer meanwhile
			bool saved = true, need = false;
			const CoverArt art = st.covers.CycleArt(sel, &saved, &need);
			toast = !saved ? "Could not save the cover choice."
				: art == CoverArt::Title ? "Cover: title screen"
				: art == CoverArt::Snap ? "Cover: screenshot"
										: "Cover: flyer";
			toast_until = now + 2.0;
			OrbisLog("[shelf] %s: cover %s%s", st.games[size_t(sel)].file_base.c_str(), CoverArtName(art),
				saved ? "" : " (not saved)");
			dirty = true;
			if (!ShelfDownloads() && need) // the console: the helper fetches it (or the prefetch at the next start)
			{
				cfg.last_rom = st.games[size_t(sel)].path;
				cfg.Save();
				CoversRestartIfNeeded(st.all, cfg.covers_download, true, Loading);
			}
		}
		if (down & SCE_PAD_BUTTON_TOUCH_PAD)
		{
			// 2.6 (fbneo-ps5#9): the shelf or the list, kept (Settings > Library view)
			cfg.shelf_view = cfg.shelf_view == 1 ? 0 : 1;
			cfg.Save();
			toast = cfg.shelf_view == 1 ? "List view" : "Shelf view";
			toast_until = now + 1.5;
			pos = float(sel);
			OrbisLog("[shelf] view: %s", cfg.shelf_view == 1 ? "list" : "shelf");
			dirty = true;
		}
		if (down & SCE_PAD_BUTTON_OPTIONS)
		{
			if (Confirm("Quit FBNeo PS5?"))
			{
				cfg.last_tab = stab;
				cfg.Save();
				return "";
			}
			ps5input::Poll();
			prev = ps5input::Pad(0).buttons;
			dirty = true;
		}

		// -- covers that arrived
		const size_t before = std::count_if(st.slots.begin(), st.slots.end(), [](const CoverPtr& c) { return c != nullptr; });
		st.covers.Collect(st.slots, kKeepRadius);
		const size_t after = std::count_if(st.slots.begin(), st.slots.end(), [](const CoverPtr& c) { return c != nullptr; });
		if (after != before)
			dirty = true;

		// -- glide (the shelf; the list jumps)
		const float target = float(sel);
		if (cfg.shelf_view == 1)
			pos = target;
		if (std::abs(target - pos) > 0.0005f)
		{
			pos += (target - pos) * (1.0f - std::exp(-dt * 11.0f));
			if (std::abs(target - pos) < 0.0005f)
				pos = target;
			dirty = true;
		}

		// -- backdrop follows the selection once it rests for a moment
		const CoverTex* sel_tex = (n > 0 && st.slots[size_t(sel)]) ? st.slots[size_t(sel)].get() : nullptr;
		const bool want_floor = cfg.shelf_view != 1;
		if (bd_cur.floor != want_floor)
		{
			// 2.6: the view switched: the backdrop with or without the floor, at once, from the selected cover as it is now
			// (bd_cur.from may be gone: a letter, a maker or a setting frees the textures; it is only ever compared)
			BuildBackdrop(pool, bd_cur, sel_tex, want_floor);
			bd_wanted = sel_tex;
			bd_old.px.clear();
			fade = 1.0f;
			dirty = true;
		}
		if (sel_tex && sel_tex != bd_cur.from && sel_tex != bd_wanted && now - sel_since > 0.12)
		{
			bd_wanted = sel_tex;
			std::swap(bd_old, bd_cur);
			BuildBackdrop(pool, bd_cur, sel_tex, want_floor);
			fade = bd_old.px.empty() ? 1.0f : 0.0f;
			dirty = true;
		}
		if (fade < 1.0f)
		{
			fade = std::min(1.0f, fade + dt * 4.0f);
			dirty = true;
		}

		const int status = (st.covers.ToDownload() + st.covers.BackgroundLeft()) * 1000 + st.covers.Downloaded() +
						   (st.covers.BackgroundOffline() ? 1 << 30 : 0);
		if (status != last_status)
		{
			last_status = status;
			dirty = true;
		}
		if (!toast.empty() && now >= toast_until)
		{
			toast.clear();
			dirty = true;
		}

		if (!dirty)
		{
			// nothing moved: flip a 1-pixel change so the loop still runs at the display's pace
			ps5video::Present(0, 0, 1, 1, true);
			continue;
		}
		dirty = false;

		// -- place the covers, far ones first (the shelf; the list draws the selected one flat, below)
		const bool list_now = cfg.shelf_view == 1;
		std::vector<Placed> placed;
		if (n > 0 && !list_now)
		{
			const int lo = std::max(0, int(std::floor(pos - kVisible)));
			const int hi = std::min(n - 1, int(std::ceil(pos + kVisible)));
			for (int i = lo; i <= hi; i++)
			{
				const CoverTex* tex = st.slots[size_t(i)] ? st.slots[size_t(i)].get() : LoadingCard().get();
				Placed p;
				p.index = i;
				if (Place(p, tex, float(i) - pos))
					placed.push_back(p);
			}
			std::sort(placed.begin(), placed.end(), [](const Placed& a, const Placed& b) { return std::abs(a.d) > std::abs(b.d); });
		}
		uint32_t* surf = ps5video::Surface();
		const uint32_t fade_w = uint32_t(fade * 256);
		const double t_render = Now();
		pool.Run([&](int x0, int x1) {
			// backdrop
			for (int y = 0; y < H; y++)
			{
				uint32_t* out = surf + size_t(y) * W;
				const uint32_t* a = bd_cur.px.data() + size_t(y) * W;
				if (fade_w >= 256 || bd_old.px.empty())
					memcpy(out + x0, a + x0, size_t(x1 - x0) * 4);
				else
				{
					const uint32_t* o = bd_old.px.data() + size_t(y) * W;
					for (int x = x0; x < x1; x++)
						out[x] = Lerp32(o[x], a[x], fade_w);
				}
			}
			// covers; the glow goes right before the middle one
			for (const Placed& p : placed)
			{
				if (std::abs(p.d) < 0.5f)
					DrawGlow(p, surf, x0, x1, 1.0f - std::abs(p.d) * 2.0f);
				DrawCover(p, surf, x0, x1);
			}
		});

		if (list_now)
		{
			// 2.6: the list on the left, a dark panel under it; the selected game's cover on the right
			if (n > 0)
			{
				list_top = std::clamp(list_top, std::max(0, sel - kListRows + 1), sel);
				list_top = std::clamp(list_top, 0, std::max(0, n - kListRows));
				ps5video::DarkenRect(kListX - 20, kListY - 12, kListW + 40, kListRows * kListRowH + 24);
				for (int r = 0; r < kListRows && list_top + r < n; r++)
				{
					const int i = list_top + r;
					const GameInfo& g = st.games[size_t(i)];
					const int y = kListY + r * kListRowH;
					const bool on = i == sel;
					if (on)
					{
						ps5video::FillRect(kListX - 12, y, kListW + 24, kListRowH - 4, Rgb(78, 62, 170));
						ps5video::FillRect(kListX - 12, y, 6, kListRowH - 4, Rgb(170, 150, 255));
					}
					int x = kListX + (g.clone ? 34 : 0); // a clone under its parent, a little to the right
					if (favs::Has(g.file_base))
					{
						DrawText(x, y + 6, kStar, 3, kStarColor);
						x += TextWidth(kStar, 3) + 12;
					}
					const std::string year = g.year.empty() ? std::string() : g.year;
					const int year_w = year.empty() ? 0 : TextWidth(year.c_str(), 3) + 30;
					const uint32_t col = on ? Rgb(250, 250, 255) : !g.complete || !g.working ? Rgb(150, 145, 180) : Rgb(220, 218, 240);
					std::string name = g.title;
					if (g.clone && !g.region.empty())
						name += " (" + g.region + ")"; // the clones' titles are their parent's: the version tells them apart
					DrawText(x, y + 6, FitText(name, 3, kListX + kListW - year_w - x).c_str(), 3, col);
					if (!year.empty())
						DrawText(kListX + kListW - TextWidth(year.c_str(), 3), y + 6, year.c_str(), 3,
							on ? Rgb(225, 220, 255) : Rgb(160, 155, 195));
				}
				// where the page is in the letter: a thin bar at the right of the list
				if (n > kListRows)
				{
					const int track = kListRows * kListRowH - 4;
					const int thumb = std::max(30, track * kListRows / n);
					const int at = (track - thumb) * list_top / std::max(1, n - kListRows);
					ps5video::FillRect(kListX + kListW + 14, kListY, 6, track, Rgb(40, 36, 70));
					ps5video::FillRect(kListX + kListW + 14, kListY + at, 6, thumb, Rgb(150, 125, 255));
				}
				const CoverTex* tex = st.slots[size_t(sel)] ? st.slots[size_t(sel)].get() : LoadingCard().get();
				DrawFlatCover(pool, *tex, kCoverBoxX, kCoverBoxY, kCoverBoxW, kCoverBoxH);
				if (favs::Has(st.games[size_t(sel)].file_base))
					DrawStarBadge(kCoverBoxX + 60, kCoverBoxY + 60);
			}
		}
		else
		{
			static double sum = 0;
			static int frames = 0;
			sum += Now() - t_render;
			if (++frames == 60)
			{
				OrbisLog("[shelf] 3D pass: %.2f ms a frame (average of 60)", sum / frames * 1000.0);
				sum = 0;
				frames = 0;
			}
		}
		// 2.3: a favorite's card (the one in the middle) wears a star in its top left corner (the no-cover card's arcade
		// panel is in the right one)
		for (const Placed& p : placed)
			if (std::abs(p.d) < 0.5f && favs::Has(st.games[size_t(p.index)].file_base))
			{
				const float top = kHorizon - kFocal * (p.wh - kCamY) / p.dist;
				DrawStarBadge(p.sx0 + 50, int(top) + 50);
			}
		// -- text
		DrawText(80, 46, "FBNeo PS5", 6, Rgb(170, 150, 255));
		const char* ver = "FBNeo " FBNEO_CORE_VERSION " - PS5 " FBNEO_PS5_VERSION;
		DrawText(84, 118, ver, 2, Rgb(150, 145, 180));
		// the author's line, under the wordmark, as PS5SX2 shows its author's handles (fe_app.cpp)
		DrawText(84, 150, (std::string(icon::GitHub) + " " + kAuthorGitHub).c_str(), 3, Rgb(160, 152, 200));
		DrawTabs(counts, stab);
		{
			// the letter strip: # A B ... Z, the current one large, the ones with no games dimmed; the maker under it
			const std::vector<bool> has = LettersWithGames(in_family);
			const bool flash = now - tab_since < 1.2;
			const int step = 40, x0 = W / 2 - 13 * step;
			for (int i = 0; i < 27; i++)
			{
				const char t[2] = {kLetters[i], 0};
				const bool cur_letter = kLetters[i] == st.letter;
				const int sc = cur_letter ? 5 : 3;
				const uint32_t col = cur_letter ? Rgb(255, 255, 255) : (has[size_t(i)] ? Rgb(185, 175, 230) : Rgb(80, 75, 105));
				const int x = x0 + i * step - TextWidth(t, sc) / 2;
				DrawText(x, cur_letter ? 60 : 72, t, sc, col);
			}
			const std::string label = std::string(list_now ? icon::DpadLeftRight : icon::DpadUpDown) + " " + T("Letter") + "      " +
				icon::L3 + " " + icon::R3 + "  " + T(FamilyName(ftabs[size_t(tab)]));
			CenterText(110, label, 3, flash ? Rgb(245, 240, 255) : Rgb(190, 180, 230));
			if (flash)
				dirty = true;
		}
		// sets of this storage tab hidden by the settings (incomplete ones)
		bool hidden_here = false;
		for (const GameInfo& g : st.scanned)
			hidden_here = hidden_here || tabs::Of(g) == stab;
		if (n > 0)
		{
			char count[64];
			snprintf(count, sizeof(count), "%d / %d", sel + 1, n);
			DrawText(W - 80 - TextWidth(count, 4), 50, count, 4, Rgb(220, 220, 235));
			const GameInfo& g = st.games[size_t(sel)];
			if (!list_now)
				CenterText(800, g.title, 6, Rgb(245, 245, 252));
			// "CPS1   Capcom 1992   World 920513   sf2ce"
			std::string sub = g.board + "   " + g.maker + " " + g.year + "   ";
			if (!g.region.empty())
				sub += g.region + "   ";
			sub += g.file_base;
			if (g.ext == ".7z")
				sub += " (7z)";
			char missing[96];
			snprintf(missing, sizeof(missing), T("%d ROM(s) missing"), int(g.missing));
			// 2.2: the hard disk image a Killer Instinct needs
			char disk[160] = "";
			if (g.disk_state == GameInfo::Disk::Missing)
				snprintf(disk, sizeof(disk), T("needs %s next to the ROM zip"), g.disk_need.c_str());
			else if (g.disk_state == GameInfo::Disk::TooLong)
				snprintf(disk, sizeof(disk), "%s", T("hard disk image: path too long"));
			else if (g.disk_state == GameInfo::Disk::Found && g.disk_on_network)
				snprintf(disk, sizeof(disk), "%s", T("hard disk on a network share: may stutter"));
			if (g.check_pending)
				sub += std::string("   ") + T("ROMs not checked yet");
			else if (!g.complete)
				sub += std::string("   ") + missing;
			else if (disk[0])
				sub += std::string("   ") + disk;
			else if (!g.working)
				sub += std::string("   ") + T("not working yet in FBNeo");
			if (sel_tex && !sel_tex->real)
				sub += std::string("   ") + T("no cover");
			// 2.6: a title screen or a screenshot chosen (the downloads' state as the status line at the top right says it)
			const bool offline = !cfg.covers_download || st.covers.Offline() ||
				(!ShelfDownloads() && (st.covers.BackgroundOffline() || !BackgroundCovers()));
			const std::string art_note = ArtNote(st.covers, sel, sel_tex, offline);
			if (list_now)
			{
				// 2.6: the details under the cover, a line each
				const int x = kCoverBoxX, w = kCoverBoxW;
				int y = kCoverBoxY + kCoverBoxH + 26;
				// the title, on two lines at most
				std::vector<std::string> lines;
				{
					std::string cur;
					for (size_t a = 0; a <= g.title.size();)
					{
						size_t b = g.title.find(' ', a);
						if (b == std::string::npos)
							b = g.title.size();
						const std::string word = g.title.substr(a, b - a);
						const std::string tryline = cur.empty() ? word : cur + " " + word;
						if (!cur.empty() && TextWidth(tryline.c_str(), 4) > w)
						{
							lines.push_back(cur);
							cur = word;
						}
						else
							cur = tryline;
						a = b + 1;
					}
					if (!cur.empty())
						lines.push_back(cur);
					if (lines.size() > 2)
					{
						std::string rest = lines[1];
						for (size_t k = 2; k < lines.size(); k++)
							rest += " " + lines[k];
						lines.resize(2);
						lines[1] = rest;
					}
				}
				for (const std::string& l : lines)
				{
					DrawText(x, y, FitText(l, 4, w).c_str(), 4, Rgb(245, 245, 252));
					y += 54;
				}
				y += 6;
				const uint32_t info = Rgb(200, 196, 225), dim = Rgb(165, 160, 195), warn = Rgb(255, 190, 120);
				auto line = [&](const std::string& t, uint32_t c) {
					if (t.empty())
						return;
					DrawText(x, y, FitText(t, 3, w).c_str(), 3, c);
					y += 44;
				};
				line(g.region, info);
				line(g.board + "   " + g.maker + (g.year.empty() ? "" : "  " + g.year), info);
				line(g.file_base + (g.ext == ".7z" ? " (7z)" : "") + (g.clone && !g.parent.empty() ? "   (" + g.parent + ")" : ""), dim);
				std::string status;
				if (g.check_pending)
					status = T("ROMs not checked yet");
				else if (!g.complete)
					status = missing;
				else if (disk[0])
					status = disk;
				else if (!g.working)
					status = T("not working yet in FBNeo");
				if (sel_tex && !sel_tex->real)
					status += (status.empty() ? "" : "   ") + std::string(T("no cover"));
				if (!art_note.empty())
					status += (status.empty() ? "" : "   ") + art_note;
				line(status, warn);
			}
			else if (!art_note.empty())
				sub += "   " + art_note;
			if (!list_now && favs::Has(g.file_base))
			{
				// 2.3: a favorite's line starts with a gold star
				const int sw = TextWidth(kStar, 3) + 16;
				const std::string fit = FitText(sub, 3, W - 200 - sw);
				const int x = (W - sw - TextWidth(fit.c_str(), 3)) / 2;
				DrawText(x, 880, kStar, 3, kStarColor);
				DrawText(x + sw, 880, fit.c_str(), 3, Rgb(175, 170, 205));
			}
			else if (!list_now)
				CenterText(880, sub, 3, Rgb(175, 170, 205));
		}
		else if (stab == tabs::Network)
		{
			// PSFlycast's empty Network tab says what the share answered
			const bool plural = net.shares > 1;
			CenterText(300, T(net.shares == 0 ? "No network shares yet."
						  : net.waiting  ? "Looking for network games..."
						  : net.ready == 0 ? (plural ? "Could not reach the network shares." : "Could not reach the network share.")
										   : (plural ? "No games found on the network shares." : "No games found on the network share.")),
				5, Rgb(240, 240, 250));
			int y = 420;
			for (size_t i = 0; i < net.lines.size() && i < 4; i++, y += 50)
				CenterText(y, net.lines[i].text, 3, net.lines[i].color);
			if (net.lines.size() > 4)
			{
				char more[64];
				snprintf(more, sizeof(more), T("and %d more"), int(net.lines.size() - 4));
				CenterText(y, more, 3, Rgb(175, 170, 205));
			}
			if (net.shares == 0)
			{
				CenterText(640, std::string(T("Add one:")) + "  " + icon::Triangle + "  " + T("Settings > Network shares"), 4,
					Rgb(200, 190, 255));
				CenterText(710, T("SMB or NFS; the pad types the address, user and password."), 3, Rgb(200, 200, 220));
			}
			else if (!net.waiting)
				CenterText(660, std::string(icon::Square) + "  " + T("Scan again") + "        " + icon::Triangle + "  " +
					T("Settings > Network shares"), 3, Rgb(200, 190, 255));
			if (hidden_here && net.ready > 0)
				CenterText(740, T("(Some sets were found but are hidden: see Show incomplete sets in Settings.)"), 3,
					Rgb(200, 200, 220));
		}
		else
		{
			CenterText(300, T("No games found."), 5, Rgb(240, 240, 250));
			CenterText(400, T("Copy your arcade ROM sets (.zip or .7z, as named in FBNeo) to"), 3, Rgb(200, 200, 220));
			CenterText(450, T("/data/fbneo/roms   or   fbneo/roms  on a USB drive"), 4, Rgb(200, 190, 255));
			CenterText(520, T("with the BIOS sets they need beside them (neogeo.zip, pgm.zip...),"), 3, Rgb(185, 180, 210));
			char romset[256];
			snprintf(romset, sizeof(romset), T("from a romset that matches FBNeo %s.  Then open FBNeo PS5 again."),
				FBNEO_CORE_VERSION);
			CenterText(570, romset, 3, Rgb(185, 180, 210));
			if (hidden_here)
				CenterText(640, T("(Some sets were found but are hidden: see Show incomplete sets in Settings.)"), 3,
					Rgb(200, 200, 220));
			CenterText(720, std::string(T("Games on a NAS or PC?")) + "  " + icon::Triangle + "  " + T("Settings > Network shares"), 3,
				Rgb(200, 190, 255));
		}
		if (stab == tabs::Network && n > 0)
		{
			int y = 716; // a share that is connecting or down, with games on the others
			int shown = 0;
			for (const NetLine& l : net.lines)
				if (!l.ready && shown++ < 2)
				{
					if (list_now) // 2.6: the list fills the middle: at the top right, under the download status
					{
						const std::string t = FitText(l.text, 2, 900);
						DrawText(W - 80 - TextWidth(t.c_str(), 2), 150 + 28 * (shown - 1), t.c_str(), 2, l.color);
					}
					else
						CenterText(y + 28 * (shown - 1), l.text, 2, l.color);
				}
		}
		// download status
		if (st.covers.ToDownload() > 0 && !st.covers.Offline() && cfg.covers_download)
		{
			char s[96];
			snprintf(s, sizeof(s), T("Downloading covers... %d left"), st.covers.ToDownload());
			DrawText(W - 80 - TextWidth(s, 3), 112, s, 3, Rgb(170, 160, 210));
		}
		else if (st.covers.BackgroundLeft() > 0 && !st.covers.BackgroundOffline() && cfg.covers_download)
		{
			char s[96];
			snprintf(s, sizeof(s), T("Downloading covers in the background... %d left"), st.covers.BackgroundLeft());
			DrawText(W - 80 - TextWidth(s, 3), 112, s, 3, Rgb(170, 160, 210));
		}
		else if ((st.covers.Offline() || (st.covers.BackgroundLeft() > 0 && st.covers.BackgroundOffline())) &&
				 cfg.covers_download)
		{
			const char* s = T("Offline: covers next time");
			DrawText(W - 80 - TextWidth(s, 3), 112, s, 3, Rgb(170, 160, 210));
		}
		// hints
		ps5video::DarkenRect(0, H - 78, W, 78);
		auto make_hint = [&](const std::string& sp) {
			const std::string square = std::string(icon::Square) + " " + T(stab == tabs::Network ? "Scan again" : "Cover art") + sp;
			const std::string maker = std::string(icon::L3) + " " + icon::R3 + " " + T("Maker") + sp;
			// 2.6: the list view: Up / Down browse, Left / Right the letter, L2 / R2 a page; the touch pad switches the view
			const std::string view = std::string(icon::Touchpad) + " " + T(list_now ? "Shelf" : "List") + sp;
			return n > 0
				? std::string(icon::Cross) + " " + T("Play") + sp + icon::Circle + " " + T("Favorite") + sp +
					(list_now ? icon::DpadUpDown : icon::DpadLeftRight) + " " + T("Browse") + sp +
					(list_now ? icon::DpadLeftRight : icon::DpadUpDown) + " " + T("Letter") + sp + maker + icon::L1 + " " + icon::R1 +
					" " + T("Tabs") + sp + icon::L2 + " " + icon::R2 + " " + T(list_now ? "Page" : "Skip 10") + sp + icon::Triangle +
					" " + T("Settings") + sp + square + view + icon::Options + " " + T("Quit")
				: std::string(icon::L1) + " " + icon::R1 + " " + T("Tabs") + sp + (ftabs.size() > 1 ? maker : std::string()) +
					icon::Triangle + " " + T("Settings") + sp + (stab == tabs::Network ? square : std::string()) + icon::Options +
					" " + T("Quit");
		};
		// a long (translated) line closer together (2.3: Circle's Favorite made the English one too long), then a size
		// smaller, then cut
		std::string hint = make_hint("      ");
		int hint_scale = 3;
		if (TextWidth(hint.c_str(), 3) > W - 40)
		{
			const std::string close = make_hint("   ");
			if (TextWidth(close.c_str(), 3) <= W - 40)
				hint = close;
			else
				hint_scale = 2;
		}
		const std::string hint_fit = FitText(hint, hint_scale, W - 40);
		DrawText((W - TextWidth(hint_fit.c_str(), hint_scale)) / 2, H - (hint_scale == 3 ? 60 : 54), hint_fit.c_str(), hint_scale,
			Rgb(205, 200, 228));
		if (hint_fit != hint_logged)
		{
			hint_logged = hint_fit;
			OrbisLog("[shelf] hint (size %d): %s", hint_scale, hint_fit.c_str());
		}
		if (!toast.empty())
			DrawToast(T(toast.c_str()), list_now);

		ps5video::Present(0, 0, 0, 0, true);
	}
}
} // namespace fe
