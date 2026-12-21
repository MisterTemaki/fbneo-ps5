// The helper's download loop with two lanes, covers and borders (2.6, fbneo-ps5#8; frontend/fe_coverworker.cpp), against a fake
// HTTP client: the order files are fetched in, where they land, the 404 marker, the progress files, the offline pause and the
// names refused. Ported from Genesis Plus GX PS5 2.1's tests (tests/test_download_worker.cpp, itself ported from Snes9x PS5
// 2.7's, pull request #3 by thatboialex): here every file is in FBNeo's one folder ("FBNeo/sf2.png"), and the cover cases are
// those of FBNeo's own fe_coverfetch.cpp (libretro-thumbnails' addresses and git links; Genesis's WebP fallback is not in it).
// SPDX-License-Identifier: MIT

#include "fe_coverworker.h"
#include "fe_http.h"

#include "OrbisPaths.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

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

// Answers from a table: address -> status. 200 gives a PNG's first bytes, unless `body` has other bytes for the address (a
// git link's text, an error page).
struct FakeHttp : fe::HttpClient
{
	std::map<std::string, int> status;
	std::map<std::string, std::string> body;
	std::vector<std::string> asked;
	bool offline = false;
	int terms = 0;
	int Get(const std::string& url, std::vector<uint8_t>& out, size_t) override
	{
		asked.push_back(url);
		if (offline)
			return -1;
		const auto it = status.find(url);
		const int s = it == status.end() ? 200 : it->second;
		out.clear();
		if (body.count(url))
			out.assign(body[url].begin(), body[url].end());
		else if (s == 200)
			out = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a, 'x', 'y'};
		return s;
	}
	bool Offline() const override { return offline; }
	void Term() override { terms++; }
};

std::string Read(const std::string& path)
{
	std::string out;
	if (FILE* f = fopen(path.c_str(), "rb"))
	{
		char buf[1024];
		size_t n;
		while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
			out.append(buf, n);
		fclose(f);
	}
	return out;
}

void Write(const std::string& path, const std::string& text)
{
	if (FILE* f = fopen(path.c_str(), "wb"))
	{
		fwrite(text.data(), 1, text.size(), f);
		fclose(f);
	}
}

bool Exists(const std::string& path)
{
	struct stat st = {};
	return stat(path.c_str(), &st) == 0;
}

// files named *.part in a folder (what WriteFileAtomicTo leaves when it stops half way)
int CountParts(const std::string& dir)
{
	int n = 0;
	if (DIR* d = opendir(dir.c_str()))
	{
		while (const dirent* e = readdir(d))
		{
			const size_t len = strlen(e->d_name);
			n += len > 5 && strcmp(e->d_name + len - 5, ".part") == 0 ? 1 : 0;
		}
		closedir(d);
	}
	return n;
}

bool IsPng(const std::string& path)
{
	return Read(path).compare(0, 4, "\x89PNG") == 0;
}

// Steps until the worker has nothing to do (returns a wait), at most `max` rounds.
int Drain(fe::DownloadWorker& w, int max = 50)
{
	int rounds = 0;
	while (rounds < max && w.Step() == 0)
		rounds++;
	return rounds;
}
} // namespace

int main()
{
	char dir[] = "/tmp/download-worker-test-XXXXXX";
	if (!mkdtemp(dir))
	{
		perror("mkdtemp");
		return 2;
	}
	const std::string root = dir, covers = root + "/covers", borders = root + "/borders";
	mkdir(covers.c_str(), 0777);
	mkdir(borders.c_str(), 0777);
	setenv("FBNEO_PS5_ROOT", dir, 1); // ReadCoverProgress / ReadBorderProgress read OrbisDir("covers") / ("borders")

	// priority first (the border of the game being played, then the covers around the selection), then the rest
	Write(covers + "/wanted.txt", "FBNeo/Pac-Man (Midway).png\thttp://h/c1\nFBNeo/1942 (Revision B).png\thttp://h/c2\n");
	Write(covers + "/priority.txt", "FBNeo/1942 (Revision B).png\thttp://h/c2\n");
	Write(borders + "/wanted.txt", "FBNeo/sf2.png\thttp://h/b1\nFBNeo/kof98.png\thttp://h/b2\n");
	Write(borders + "/priority.txt", "FBNeo/sf2hf.png\thttp://h/b3\n");
	auto http = std::make_unique<FakeHttp>();
	FakeHttp* fake = http.get();
	fe::DownloadWorker worker(std::move(http), covers, borders);
	const int rounds = Drain(worker);
	CHECK(rounds == 5, "five files fetched, then the worker waits");
	const std::vector<std::string> want = {"http://h/b3", "http://h/c2", "http://h/c1", "http://h/b1", "http://h/b2"};
	CHECK(fake->asked == want, "order: the playing game's border, covers around the selection, other covers, the library's borders");
	CHECK(IsPng(borders + "/FBNeo/sf2hf.png") && IsPng(borders + "/FBNeo/sf2.png") && IsPng(borders + "/FBNeo/kof98.png"),
		"borders land in borders/FBNeo/");
	CHECK(IsPng(covers + "/FBNeo/Pac-Man (Midway).png") && IsPng(covers + "/FBNeo/1942 (Revision B).png"), "covers land in covers/FBNeo/");
	CHECK(!Exists(covers + "/FBNeo/sf2.png") && !Exists(borders + "/FBNeo/Pac-Man (Midway).png"), "and nowhere else");
	// (2.6: a temporary file is <file>.<pid>.part, the helper's own)
	const std::string pid = std::to_string(getpid());
	CHECK(!Exists(borders + "/FBNeo/sf2.png." + pid + ".part") && !Exists(covers + "/FBNeo/Pac-Man (Midway).png." + pid + ".part") &&
			  CountParts(borders + "/FBNeo") == 0 && CountParts(covers + "/FBNeo") == 0,
		"no temporary file is left");

	const fe::CoverProgress bp = fe::ReadBorderProgress(), cp = fe::ReadCoverProgress();
	CHECK(bp.valid && bp.left == 0 && bp.fetched == 3 && bp.state == "idle", "borders/progress.txt: nothing left, 3 fetched");
	CHECK(cp.valid && cp.left == 0 && cp.fetched == 2 && cp.state == "idle", "covers/progress.txt: nothing left, 2 fetched");

	// nothing is asked twice
	fake->asked.clear();
	CHECK(worker.Step() > 0 && fake->asked.empty(), "a file already there is not fetched again");

	// a new library list is read again: only what is missing is fetched, and the progress counts it
	Write(borders + "/wanted.txt", "FBNeo/sf2.png\thttp://h/b1\nFBNeo/mslug.png\thttp://h/b4\nFBNeo/kof98.png\thttp://h/b2\n");
	fake->asked.clear();
	Drain(worker);
	CHECK(fake->asked == std::vector<std::string>{"http://h/b4"} && IsPng(borders + "/FBNeo/mslug.png"),
		"a new borders/wanted.txt: only the border not there yet is fetched");
	CHECK(fe::ReadBorderProgress().fetched == 4, "and borders/progress.txt counts it");

	// a 404: the marker holds the address, no second request
	Write(borders + "/priority.txt", "FBNeo/zzznotaset.png\thttp://h/gone\n");
	fake->status["http://h/gone"] = 404;
	fake->asked.clear();
	Drain(worker);
	CHECK(fake->asked.size() == 1 && Read(borders + "/FBNeo/zzznotaset.missing") == "http://h/gone\n", "a 404 leaves <name>.missing with the address");
	CHECK(!Exists(borders + "/FBNeo/zzznotaset.png"), "and no picture");
	fake->asked.clear();
	Write(borders + "/priority.txt", "FBNeo/zzznotaset.png\thttp://h/gone\n# changed\n");
	Drain(worker);
	CHECK(fake->asked.empty(), "and the border is not asked for again");
	// ... unless its address changes (FBNEO_BORDER_URL, another repository)
	Write(borders + "/priority.txt", "FBNeo/zzznotaset.png\thttp://h2/gone\n");
	fake->status["http://h2/gone"] = 404;
	Drain(worker);
	CHECK(fake->asked == std::vector<std::string>{"http://h2/gone"} && Read(borders + "/FBNeo/zzznotaset.missing") == "http://h2/gone\n",
		"a 404 for another address is asked, and the marker then holds the new one");

	// the covers' addresses (CoverUrlFor: the set's flyer, its parent's, then screenshots), tried in order
	Write(covers + "/priority.txt", "FBNeo/Clone (Bootleg).png\thttp://lr/Named_Boxarts/c\thttp://lr/Named_Boxarts/p\thttp://lr/Named_Snaps/c\n");
	fake->status["http://lr/Named_Boxarts/c"] = 404;
	fake->asked.clear();
	Drain(worker);
	CHECK((fake->asked == std::vector<std::string>{"http://lr/Named_Boxarts/c", "http://lr/Named_Boxarts/p"}) &&
			IsPng(covers + "/FBNeo/Clone (Bootleg).png") && !Exists(covers + "/FBNeo/Clone (Bootleg).missing"),
		"a 404 for the set's flyer: the parent's is asked and saved, the screenshot is not asked");
	Write(covers + "/priority.txt", "FBNeo/Nowhere.png\thttp://lr/n1\thttp://lr/n2\n");
	fake->status["http://lr/n1"] = 404;
	fake->status["http://lr/n2"] = 404;
	fake->asked.clear();
	Drain(worker);
	CHECK(fake->asked.size() == 2 && Exists(covers + "/FBNeo/Nowhere.missing") && !Exists(covers + "/FBNeo/Nowhere.png"),
		"no address has it: <name>.missing, no file");
	fake->asked.clear();
	Write(covers + "/priority.txt", "FBNeo/Nowhere.png\thttp://lr/n1\thttp://lr/n2\n# changed\n");
	Drain(worker);
	CHECK(fake->asked.empty(), "and it is not asked for again");
	// ... a libretro-thumbnails git link (the answer is the real file's name) is followed in the same folder
	fake->body["http://lr/Named_Boxarts/Alias%20(USA).png"] = "Alias (Europe).png\n";
	Write(covers + "/priority.txt", "FBNeo/Alias (USA).png\thttp://lr/Named_Boxarts/Alias%20(USA).png\n");
	fake->asked.clear();
	Drain(worker);
	CHECK(fake->asked.size() == 2 && fake->asked[1] == "http://lr/Named_Boxarts/Alias%20%28Europe%29.png" && IsPng(covers + "/FBNeo/Alias (USA).png"),
		"a link's name is followed in its folder and the real file saved");
	// ... an answer that is no image and no link (an error page): nothing saved, no marker, not asked again at once
	fake->body["http://lr/err"] = std::string(2000, '<');
	Write(covers + "/priority.txt", "FBNeo/ErrorPage.png\thttp://lr/err\n");
	fake->asked.clear();
	Drain(worker);
	CHECK(fake->asked.size() == 1 && !Exists(covers + "/FBNeo/ErrorPage.png") && !Exists(covers + "/FBNeo/ErrorPage.missing"),
		"a 200 that is no image: no file, no marker");
	fake->asked.clear();
	worker.Step();
	CHECK(fake->asked.empty(), "and it is not retried at once");

	// a server error: tried once, not again within ten minutes, no marker
	Write(borders + "/priority.txt", "FBNeo/sick.png\thttp://h/sick\n");
	fake->status["http://h/sick"] = 500;
	fake->asked.clear();
	Drain(worker);
	CHECK(fake->asked.size() == 1 && !Exists(borders + "/FBNeo/sick.missing") && !Exists(borders + "/FBNeo/sick.png"), "a 500 leaves nothing");
	fake->asked.clear();
	worker.Step();
	CHECK(fake->asked.empty(), "and is not retried at once");

	// a border asked for again from the shelf (<name>.refetch): fetched even though it is there
	Write(borders + "/FBNeo/sf2.refetch", "");
	Write(borders + "/priority.txt", "FBNeo/sf2.png\thttp://h/b1\n");
	fake->asked.clear();
	Drain(worker);
	CHECK(fake->asked == std::vector<std::string>{"http://h/b1"} && !Exists(borders + "/FBNeo/sf2.refetch"), "a .refetch request: fetched again, the request removed");

	// offline: a pause, nothing marked, the file comes later
	Write(borders + "/priority.txt", "FBNeo/late.png\thttp://h/late\n");
	fake->offline = true;
	fake->asked.clear();
	worker.Step();
	CHECK(fake->asked.size() == 1 && !Exists(borders + "/FBNeo/late.missing"), "offline: asked once, no 404 marker");
	CHECK(fake->terms == 1, "and the client lets its requests go");
	CHECK(worker.Step() >= 500 && fake->asked.size() == 1, "and the worker pauses instead of asking again");
	CHECK(fe::ReadBorderProgress().state == "offline" && fe::ReadCoverProgress().state == "offline", "both progress files say offline");

	// names that could leave the folder, or that are in another folder, are refused by the list parser (a worker that is not
	// paused: the one file in the lists that is safe is fetched)
	const std::string other = root + "/other", other_covers = other + "/covers", other_borders = other + "/borders";
	mkdir(other.c_str(), 0777);
	mkdir(other_covers.c_str(), 0777);
	mkdir(other_borders.c_str(), 0777);
	Write(other_borders + "/priority.txt", "../escape.png\thttp://h/e\nFBNeo/.hidden.png\thttp://h/hidden\n");
	Write(other_borders + "/wanted.txt",
		"sub/dir.png\thttp://h/s\nFBNeo/../x.png\thttp://h/x\nplain.png\thttp://h/p\nMegaDrive/sonic.png\thttp://h/md\n"
		"FBNeo/sub/deeper.png\thttp://h/deep\nFBNeo/notapng.jpg\thttp://h/jpg\nFBNeo/ftp.png\tftp://h/ftp\nFBNeo/ok.png\thttp://h/ok\n"
		"FBNeo/cut.png\thttp://h/cut");
	auto http2 = std::make_unique<FakeHttp>();
	FakeHttp* fake2 = http2.get();
	fe::DownloadWorker worker2(std::move(http2), other_covers, other_borders);
	Drain(worker2);
	CHECK(fake2->asked == std::vector<std::string>{"http://h/ok"} && IsPng(other_borders + "/FBNeo/ok.png"),
		"only <a known folder>/<plain name>.png at an http(s) address is fetched");
	CHECK(!Exists(other + "/escape.png") && !Exists(other_borders + "/x.png") && !Exists(other_borders + "/MegaDrive") &&
			!Exists(other_borders + "/FBNeo/cut.png"),
		"a name with a folder part, in another folder, or on a last line without its end is never fetched or written");

	if (FILE* p = popen((std::string("rm -rf '") + dir + "'").c_str(), "r"))
		pclose(p);
	printf("download worker: %d checks, %d failed\n", g_checked, g_failed);
	return g_failed ? 1 : 0;
}
