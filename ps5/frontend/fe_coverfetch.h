// FBNeo PS5: downloading covers, shared by the app (the shelf, the prefetch) and the helper payload, which
// downloads them in the background while the app runs (fe_coverworker.h).
//
// SPDX-License-Identifier: MIT
#pragma once

#include "fe_http.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fe
{
// A cover the library still needs: its file in /data/fbneo/covers and where to get it (one or more addresses,
// tab-separated, tried in order). The list of them is covers/wanted.txt ("file<TAB>url" lines).
struct WantedCover
{
	std::string file; // "FBNeo/Pac-Man (Midway).png"
	std::string url;
};

// The cover folder the app's covers go to (fe_games.cpp's system folder).
constexpr const char* kCoverFolder = "FBNeo";
// 2.6 (fbneo-ps5#9): the title screens and the screenshots chosen for a card (fe_covers.h, CoverArt)
constexpr const char* kTitleFolder = "FBNeo-Titles";
constexpr const char* kSnapFolder = "FBNeo-Snaps";

// A PNG or a JPEG (by its first bytes).
bool IsImage(const std::vector<uint8_t>& d);

// One GET per address until one has an image, following libretro-thumbnails' git symlinks (an "image" that is
// the real file's name). The HTTP status (404 only when no address has it); `data` is the image when it is 200.
int FetchCoverUrl(HttpClient& http, std::string urls, const std::string& label, std::vector<uint8_t>& data);

// "file<TAB>url[<TAB>url...]" lines -> the covers, keeping only plain names in the cover folder ("FBNeo/x.png"; 2.6: or in
// FBNeo-Titles/ or FBNeo-Snaps/)
// and http(s) addresses; a last line without its end (a list being written) is skipped.
std::vector<WantedCover> ParseWantedList(const std::string& text);
bool SafeCoverFile(const std::string& file);

// What a download leaves in `covers_dir`: the image (written atomically, and Square's "<name>.refetch" request
// removed), or for a 404 "<name>.missing" (not asked again for 30 days). 1 saved, 0 not on the server, -1 else.
int SaveCoverResult(const std::string& covers_dir, const WantedCover& w, int status, const std::vector<uint8_t>& data);

bool WriteFileAtomicTo(const std::string& path, const std::vector<uint8_t>& data);
} // namespace fe
