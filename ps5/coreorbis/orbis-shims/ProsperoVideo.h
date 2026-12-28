// FBNeo PS5: Vulkan/RADV presentation and shaders, with CPU/VideoOut fallback.
//
// The frontend draws into a linear 1920x1080 A8B8G8R8 surface (0xAABBGGRR in memory order R,G,B,A).
// On the GPU this is a premultiplied UI layer, transparent above the game's texture.
// Software Present() swizzles it into tiled scan-out buffers; GPU Present() composites it above the game.
//
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace ps5video
{
constexpr int kWidth = 1920;
constexpr int kHeight = 1080;

bool Init();
void Shutdown();

uint32_t* Surface(); // kWidth * kHeight pixels, pitch kWidth

// Copies the rectangle (x, y, w, h) of the surface (everything when w or h is 0) to the back buffer and
// flips it. wait_vsync: return once the flip happened (the frame pacing for 60 Hz games); otherwise the
// next Present waits for it instead, before it touches that buffer again.
void Present(int x, int y, int w, int h, bool wait_vsync);

inline uint32_t Rgb(uint8_t r, uint8_t g, uint8_t b)
{
	return 0xff000000u | (uint32_t(b) << 16) | (uint32_t(g) << 8) | r;
}

// Fills / darkens part of the surface (clipped); while a turned canvas is on (BeginTurned), part of the canvas.
void FillRect(int x, int y, int w, int h, uint32_t color);
void DarkenRect(int x, int y, int w, int h); // halves every channel

// 2.7 (fbneo-ps5#10): the menus over a game that TATE mode turns are drawn upright on a portrait canvas (kHeight wide,
// kWidth tall), then turned onto the surface as the picture is. BeginTurned(turns): quarter turns counter-clockwise, 1
// or 3 (as burn::TateTurnsNow); the canvas is cleared (transparent) and FillRect, DarkenRect and fe_text's DrawText draw
// on it from then on; turns 0 drops it (drawing goes to the surface again). EndTurned: the canvas laid over the surface,
// turned (its transparent pixels leave the surface as it is), and drawing goes to the surface again. The drawing thread.
void BeginTurned(int turns);
void EndTurned();
bool Turned();
// Where FillRect, DarkenRect and DrawText draw: the canvas while one is on, else the surface (pitch DrawWidth()).
uint32_t* DrawSurface();
int DrawWidth();
int DrawHeight();

// The game picture: the core's frame converted to 0xAARRGGBB (w x h, pitch w), scaled into the surface.
enum class Scale : int
{
	Fit = 0, // as large as fits at the display aspect ratio
	Integer, // whole multiples of the console's line count (base_h), at the same ratio
	Stretch, // 1920x1080
	Count
};
const char* ScaleName(Scale s);

struct Rect
{
	int x, y, w, h;
};

// 2.6 (fbneo-ps5#8): art around the picture (the border, fe_border.h), as Snes9x PS5 2.7 and Genesis Plus GX PS5 2.1 have
// it (Snes9x PS5's pull request #3 by thatboialex). The picture goes in the border's window; the border is painted into the
// surface where the surface is cleared (a new geometry, the pause menu's redraw), so a normal frame still changes only the
// picture rectangle. The CPU draws the rim over the picture every frame; for the GPU, the surface over the picture is
// transparent but for the rim, premultiplied, so the GPU's picture (any shader) shows through the window and the rim is
// laid over it.
// One pixel of the border that lies inside the window: drawn over the picture every frame.
struct RimPixel
{
	uint32_t index; // y * kWidth + x
	uint32_t pre; // 0xAABBGGRR with A = 0: each colour already multiplied by alpha / 255
	uint32_t inv; // 255 - alpha
};
struct Border
{
	std::vector<uint32_t> backdrop; // kWidth * kHeight, 0xAABBGGRR, opaque. Window pixels 0xff000000, rim pixels already on black.
	Rect window;
	std::vector<RimPixel> rim; // every pixel inside `window` with alpha 1..255, sorted by index
};
// The border DrawFrame uses from the next frame on; null = none (black around the picture). Cheap: swaps a pointer. Any
// thread (the border's download watcher puts one up while the game runs).
void SetBorder(std::shared_ptr<const Border> border);

// Where the picture goes inside 'bounds' (a border's window): centred, width kept even. Fit takes the aspect ratio by the
// limiting side, or fills 'bounds' when it has that ratio within 3%; Integer is the largest whole multiple of base_h lines
// that fits (all of 'bounds' when it is such a multiple already, as a window fitted for Integer scale is); Stretch fills it.
Rect ComputeRectIn(int base_h, double aspect, Scale scale, const Rect& bounds);

// aspect: display width / height; base_h: the console's line count before any video filter (the integer
// scale and the scanlines follow it). smooth: bilinear when the scale isn't whole; scanlines: darkens the
// last screen row of every console line, CRT style, when each line gets 3 rows or more. Returns the
// rectangle that changed so the caller can Present just that (everything when the geometry changed).
// shader: a ps5crt::Shader (0 = none: the plain scaler with smooth / scanlines); with one, the CRT shader draws the
// picture instead (ProsperoCrt.h).
Rect DrawFrame(const uint32_t* argb, int w, int h, int base_h, double aspect, Scale scale, bool smooth, bool scanlines,
	int shader = 0);
// The shader's average drawing time since the last call, in ms (0 when no shader drew). Any thread.
double TakeShaderMs();
// 2.3: a frame not drawn (a game paced by the sound): the animated shaders' frame count goes on as if it were. Any thread.
void SkipFrame();
// The last rectangle DrawFrame covered (to darken it for the menu, or to clear around it).
Rect LastFrameRect();
// Forget the cached geometry: the next DrawFrame clears the borders.
void InvalidateFrame();
// 2.6: the border's art put back in a rectangle, outside the picture (where the surface is painted only when the frame is set
// up): before darkening it again for a box drawn there every frame. Nothing without a border. The drawing thread.
void RestoreBackdrop(int x, int y, int w, int h);

// Blends a w x h 0xAARRGGBB overlay (a HUD) over the whole surface, scaled.
// row_used (h entries, optional) skips rows with nothing drawn.
void BlendOverlay(const uint32_t* argb, int w, int h, const uint8_t* row_used);
} // namespace ps5video
