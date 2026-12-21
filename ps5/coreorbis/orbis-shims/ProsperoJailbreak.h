// FBNeo PS5: the dashboard app asks to be let out of its sandbox (ProsperoJailbreak.cpp), and the payload
// that does it (ProsperoHelper.cpp).
//
// The app (eboot.bin, a native title like PS5SX2's) starts inside the console's sandbox: no /data, no USB
// drives. PS5SX2 asks a jailbreak daemon for full rights when it starts (its main-boot.cpp, orbis_try_jailbreak:
// the PS5SX2 Helper or etaHEN, 127.0.0.1:9028/9069, a 0xDEADBEEF command 5 with the app's pid). FBNeo PS5 does the
// same, first with its own helper -- FBNeoPS5.elf stays running as one after it installs the app -- then with
// those two. When nobody answers, the app sends the helper built into it (FBNeoPS5-helper.elf) to the
// console's ELF loader (127.0.0.1:9021) and asks again.
//
// The helper only lets out the FBNeo PS5 title (PPSA99924 since 1.9; PPSA99012 before): it gives the process root's folder view
// (/data, /mnt/usbN) and uid 0. It never touches another title.
//
// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace jailbreak
{
// FBNeo PS5's helper (FBNEO_HELPER_PORT on the host). 1.0's helper listened on 9078, 1.1 to 1.7's (which also
// download the covers) on 9079; 1.8's, with its own HTTPS, listens on 9082, so an older helper still running
// (until the console restarts) is left alone and the app starts its own.
// 1.9 moved the app to a new title ID (PPSA99924): older helpers only let PPSA99012 out, so 1.9's listens on 9092.
// 2.6: the helper downloads the borders and the title screens and screenshots of the cards too, which 1.9 to 2.5's can't:
// 2.6's listens on 9098, so a 2.5 helper still running (until the console restarts: an update from the app leaves it) is
// left alone and the app starts its own.
constexpr int kHelperPort = 9098;
// the ELF loader the helper is sent to when it isn't running (FBNEO_ELFLDR_PORT on the host)
constexpr int kElfLoaderPort = 9021;

// The request, PS5SX2's/etaHEN's layout (cmd 5 = jailbreak the process pid); ret is 0 when done.
struct Request
{
	uint32_t magic;
	int32_t cmd;
	int32_t pid;
	int32_t ret;
	char msg1[0x500];
	char msg2[0x500];
};
constexpr uint32_t kMagic = 0xDEADBEEF;
constexpr int32_t kCmdJailbreak = 5;
// Our own (from Snes9x PS5): the helper answers with covers/wanted.txt (ret = its length, then the bytes), so the app can
// prefetch covers before it asks for /data, as PS5SX2 does (fe_prefetch.h).
constexpr int32_t kCmdWantedCovers = 6;
// In the answer's msg2: the helper downloads the wanted covers itself, in the background (fe_coverworker.h).
constexpr const char* kBackgroundCovers = "covers: background";
constexpr int32_t kMaxWantedBytes = 1 << 20;
constexpr int32_t kRetUntouched = -1337;
// Our own (1.9): the app's updates (ProsperoUpdate.h), done by the helper (its own HTTPS; it writes the app folder).
// msg1 asks "status", "check", "autocheck" (a notification when there is a newer version), "install" or "ack";
// the answer's msg1 is the updater's status (update::Encode).
constexpr int32_t kCmdUpdate = 7;

// The app side: ask for this process. Returns true when a helper answered yes; `how` names it.
// Every step goes to OrbisLog (kept in memory until boot.log can be opened).
bool RequestForSelf(std::string& how);

// The app side, before the jailbreak: the wanted-covers list from the helper (starting the helper through the
// ELF loader if none answers). False when no helper could be reached; `text` may be empty (nothing wanted).
// `background`: the helper downloads them itself (the app downloads nothing at start).
bool FetchWantedCovers(std::string& text, bool* background = nullptr);

// The app side: one updater request to our own helper (kCmdUpdate). False when no helper of ours answered.
bool UpdateRequest(const char* what, std::string& reply);

// The helper ELF built into the app (helper_data.cpp in the native eboot; nothing elsewhere).
struct Blob
{
	const unsigned char* data;
	size_t size;
};
Blob EmbeddedHelper();

// The payload side: serve requests on 127.0.0.1:kHelperPort until the process ends. Returns false at once
// when the port is taken (a helper is already running). `on_ready` runs once the port is bound.
bool ServeHelper(void (*on_ready)());

// Lets one process out (payload only; the host build fakes it). False with a reason when it refuses.
bool JailbreakProcess(int pid, std::string& why);
} // namespace jailbreak
