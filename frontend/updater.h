// Updates for the all-games program on a PC, a Mac, an iPhone (pc_launcher.cpp) and the Switch
// (switch_platform.cpp): the newest release of its own download on github.com/mamesj/fulldex,
// checked against that release's SHA256SUMS.txt before anything is replaced. Windows, Linux (the
// unpacked download and the AppImage) and the Switch put the new version in place, keeping the
// old one; a Mac and an iPhone only say that there is one and open its page. (The Android app
// has its own, tools/android/allgames/java/.../Updates.java.)
#pragma once

#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace Updater
{
// The parts that do no downloading, for tests (tests/local_updater.cpp).
struct Release
{
    std::string asset, url, sumsUrl, page, tag;
    std::string notes; // the release's notes as written on GitHub (Markdown)
    long long updated = 0; // the asset's upload time (seconds since 1970, UTC)
};
std::string Sha256Hex(const std::string& data);
// SHA256SUMS.txt's lines ("<sha256>  <file>", sha256sum's own form): file -> lowercase hash.
std::map<std::string, std::string> ParseSums(const std::string& text);
// Build times belong to the downloaded binary, independent of when GitHub uploaded it.
std::map<std::string, long long> ParseBuilds(const std::string& text);
bool IsNewerBuild(long long remoteBuild, long long currentBuild, const std::string& digest,
                  const std::string& installedDigest, long long uploaded, long long installedUpload);
std::string BuildLabel(long long build);
// "v1.9.0" after "v1.8.0": each number in turn, a missing one 0 (a fork's build: is an official version newer).
inline bool VersionAfter(const std::string& a, const std::string& b)
{
    auto parts = [](const std::string& s) {
        std::vector<long> v; long n = -1;
        for (char ch : s)
        {
            if (ch >= '0' && ch <= '9') n = (n < 0 ? 0 : n) * 10 + (ch - '0');
            else if (n >= 0) { v.push_back(n); n = -1; }
        }
        if (n >= 0) v.push_back(n);
        return v;
    };
    const std::vector<long> x = parts(a), y = parts(b);
    for (size_t i = 0; i < x.size() || i < y.size(); i++)
    {
        const long p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0;
        if (p != q) return p > q;
    }
    return false;
}
// "2026-11-01T16:07:00Z" -> seconds since 1970 (0 when it is not one).
long long ParseTime(const std::string& iso);
// The newest release (not a draft or a pre-release) of GitHub's list of releases with this
// asset, downloaded from an address starting with urlPrefix; with its SHA256SUMS.txt when the
// release has one. False when none has it.
bool FindRelease(const std::string& json, const std::string& asset, const std::string& urlPrefix, Release& out,
                 std::string& error);
// Puts the new download's files (fresh: its top folder, unpacked) in dir, each one already
// there moved into backup first (emptied before), and puts everything back when a step fails.
// The player's folders and files (roms, saves, settings, logs) are never touched.
bool SwapIn(const std::string& dir, const std::string& fresh, const std::string& backup, std::string& error);

// The check and the install, each on a thread of its own; Get says how it is going.
enum class State { Idle, Checking, UpToDate, Available, Downloading, Installed, Failed };
struct Status
{
    State state = State::Idle;
    std::string text;  // for the settings page's CHECK FOR UPDATES (the list's font: capitals)
    std::string page;  // the release's page
    std::string notes; // the newest release's notes (Markdown), for What's New
    bool canInstall = false;
    long long currentBuild = 0, availableBuild = 0;
    std::string baseTag, availableTag; // (a fork's build: the official version its code is based on, and the newest)
    unsigned serial = 0; // changes with every new state
};
// programDir: where the program is; dataDir: where its settings are (the update folder, with
// the old version and what is installed, goes there); program: the program's own file, where
// its name is not always the same (the Switch's .nro).
void Init(const std::string& programDir, const std::string& dataDir, const std::string& program = "");
// quiet: the list's own check at launch (a failed connection is not shown as an error).
void Check(bool quiet);
// CHECK FOR UPDATES chosen: checks, installs what was found, or gives the page to open ("": none).
std::string Choose();
Status Get();
// A fork's build (SSR_FORK_BUILD): told of official releases, which it never installs over its own changes.
#ifdef SSR_FORK_BUILD
inline constexpr bool ForkBuild = true;
#else
inline constexpr bool ForkBuild = false;
#endif
// The launch popup (the list's font: capitals). canInstall: INSTALL, otherwise OPEN DOWNLOAD.
inline const char* PopupTitle() { return ForkBuild ? "NEW OFFICIAL VERSION" : "NEW VERSION"; }
inline const char* PopupInstall() { return "INSTALL"; }
inline const char* PopupOpen() { return ForkBuild ? "SEE WHAT'S NEW" : "OPEN DOWNLOAD"; }
inline const char* PopupLater() { return "LATER"; }
inline std::string PopupNote(bool canInstall)
{
    const Status s=Get();
    if (ForkBuild && !s.baseTag.empty())
    {
        std::string base = s.baseTag, now = s.availableTag;
        for (char& ch : base) ch = (char)toupper((unsigned char)ch);
        for (char& ch : now) ch = (char)toupper((unsigned char)ch);
        return "YOUR BUILD IS BASED ON " + base + ". " + now + " IS OUT. IT IS NOT INSTALLED OVER YOUR CHANGES: MERGE IT INTO YOUR FORK, THEN REBUILD.";
    }
    const std::string versions="CURRENT "+BuildLabel(s.currentBuild)+". AVAILABLE "+BuildLabel(s.availableBuild)+". ";
    return versions + (canInstall
        ? "DOWNLOAD VERIFIED. YOUR ROMS, SAVES AND SETTINGS STAY. PREVIOUS PROGRAM KEPT."
        : "OPEN THE RELEASE PAGE FOR DETAILS AND THE DOWNLOAD.");
}
// After an install: the new program, started when the list closes (Restart).
bool RestartPending();
void Restart();
// The list closed. Switch work is synchronous, so there is no updater worker to wait for.
void Stop();
}
