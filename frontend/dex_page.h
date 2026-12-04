#pragma once
// COMBINED POKEDEX (the Hub's fifth row, GitHub #165): the Pokédexes of all the player's own games
// put together. A Pokémon counts as caught if any of the saves has caught it, and as seen if any
// has seen it. Its rows: the whole National Pokédex, then each region; beside the chosen one, its
// Pokémon in Pokédex order (caught in full colour, seen dimmed, the rest faint) and the counts.
// The saves are read with PKSM-Core (pokemon_hub.h). A ROM hack's is left out, as its Pokédex
// may not be the original's, unless FullDex knows where the hack keeps its flags (HackDex, below:
// Unbound and Radical Red, from their .sav). Included in launcher.h after the Hub's other pages.

#ifdef SSR_POKEMON_HUB
#include <chrono>
#include <filesystem>
#include <map>

struct DexRegion { const char* name; int first, last; };
// The regions, by the National Pokédex numbers each brought in.
inline const std::vector<DexRegion>& DexRegions()
{
    static const std::vector<DexRegion> r = {
        { "National", 1, 0 }, // (last: the highest any save knows)
        { "Kanto", 1, 151 }, { "Johto", 152, 251 }, { "Hoenn", 252, 386 }, { "Sinnoh", 387, 493 },
        { "Unova", 494, 649 }, { "Kalos", 650, 721 }, { "Alola", 722, 809 },
        { "Galar", 810, 898 }, { "Hisui", 899, 905 }, { "Paldea", 906, 1025 },
    };
    return r;
}

struct CombinedDex
{
    std::string key;                   // the saves and their times: read again when it changes
    int maxSpecies = 0;                // the highest number any of the saves knows
    std::vector<uint8_t> seen, caught; // by National Pokédex number
    std::vector<std::string> games;    // the games counted
    std::vector<std::string> skipped;  // and those left out (a hack, or a save that can't be read)
    std::vector<std::string> hackRoms; // (the hacks read: their pictures stand in for icons no DS or 3DS game has)
    uint32_t checkedAt = 0;
};
// A GBA hack's Pokédex from its .sav, when FullDex knows where the hack keeps it (Unbound, Radical Red:
// the flags in SaveBlock1). The Companion reads the same flags from the running game; here, the save.
namespace HackDex
{
// (A ROM's SHA-1, worked out once per path, size and time: Unbound is 32 MB.)
inline std::string RomSha1(const std::string& path)
{
    static std::map<std::string, std::string> cache;
    std::error_code ec;
    const auto p = std::filesystem::u8path(path);
    const auto size = std::filesystem::file_size(p, ec);
    if (ec) return {};
    const auto t = std::filesystem::last_write_time(p, ec);
    const std::string key = path + "|" + std::to_string((unsigned long long)size) + "|" +
                            (ec ? std::string("?") : std::to_string((long long)t.time_since_epoch().count()));
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    std::string hex;
    if (FILE* f = fopen(path.c_str(), "rb"))
    {
        SHA1_CTX ctx; SHA1Init(&ctx);
        std::vector<uint8_t> buf(1 << 20);
        size_t got;
        while ((got = fread(buf.data(), 1, buf.size(), f)) > 0) SHA1Update(&ctx, buf.data(), (uint32_t)got);
        fclose(f);
        unsigned char b[20]; SHA1Final(b, &ctx);
        static const char digits[] = "0123456789abcdef";
        for (unsigned char x : b) { hex += digits[x >> 4]; hex += digits[x & 15]; }
    }
    return cache.emplace(key, hex).first->second;
}
inline const ::GbaCompanion::Config* Layout(const std::string& rom)
{
    const std::string sha = RomSha1(rom);
    if (sha.empty()) return nullptr;
    for (const ::GbaCompanion::Config& c : ::GbaCompanion::Hacks())
        if (c.dexInSb1 && c.dexBytes > 0 && c.sha1 && sha == c.sha1) return &c;
    return nullptr;
}
// SaveBlock1's first 3968 bytes from the newer of the save's two slots. (A GBA save: two copies of 14
// sectors of 4 KB, each ending in its section number at 0xFF4, its checksum at 0xFF6, a signature at
// 0xFF8 and the save's counter at 0xFFC. A slot whose checksum is wrong was cut short: not used.)
inline bool Section1(const std::vector<uint8_t>& sav, std::vector<uint8_t>& out)
{
    auto u16 = [&](size_t o) { return (uint32_t)(sav[o] | sav[o + 1] << 8); };
    auto u32 = [&](size_t o) { return u16(o) | u16(o + 2) << 16; };
    bool found = false;
    uint32_t best = 0;
    for (int s = 0; s < 28; s++)
    {
        const size_t at = (size_t)s * 0x1000;
        // (FireRed's signature, or the Complete FireRed Upgrade's (Unbound, Radical Red), which also fills more of
        // each sector: its checksum covers 0xFF0 bytes, FireRed's 0xF80.)
        const uint32_t sig = at + 0x1000 <= sav.size() ? u32(at + 0xFF8) : 0;
        if ((sig != 0x08012025u && sig != 0x01121999u) || u16(at + 0xFF4) != 1) continue;
        auto sumOf = [&](size_t len) { uint32_t s = 0; for (size_t k = 0; k < len; k += 4) s += u32(at + k); return ((s >> 16) + s) & 0xFFFF; };
        if (sumOf(0xF80) != u16(at + 0xFF6) && sumOf(0xFF0) != u16(at + 0xFF6)) continue;
        const uint32_t counter = u32(at + 0xFFC);
        if (!found || counter > best) { found = true; best = counter; out.assign(sav.begin() + at, sav.begin() + at + 0xF80); }
    }
    return found;
}
// Seen and caught by National Pokédex number, as the Companion reads them (bit n-1, the lowest first).
// why: what stopped it, for game.log, when it gives up.
inline bool Read(const std::string& rom, const std::string& save, std::vector<uint8_t>& seen, std::vector<uint8_t>& caught, int& max, int& any, std::string& why)
{
    const ::GbaCompanion::Config* c = Layout(rom);
    if (!c)
    {
        const std::string sha = RomSha1(rom);
        why = sha.empty() ? "its ROM couldn't be read" : "FullDex doesn't know where this version keeps its Pokedex (SHA-1 " + sha.substr(0, 12) + "...)";
        return false;
    }
    std::vector<uint8_t> sav;
    if (FILE* f = fopen(save.c_str(), "rb"))
    {
        uint8_t buf[4096]; size_t got;
        while ((got = fread(buf, 1, sizeof buf, f)) > 0) sav.insert(sav.end(), buf, buf + got);
        fclose(f);
    }
    if (sav.empty()) { why = "its save couldn't be read"; return false; }
    std::vector<uint8_t> s1;
    if (!Section1(sav, s1)) { why = "its save's layout wasn't recognised"; return false; }
    if ((size_t)std::max(c->dexSeenOff, c->dexCaughtOff) + c->dexBytes > s1.size()) // (past section 1: not read here)
    { why = "this version keeps its Pokedex where FullDex doesn't read it from a save"; return false; }
    max = std::min({ c->national, c->dexBytes * 8, 1025, (int)seen.size() - 1 });
    any = 0;
    for (int n = 1; n <= max; n++)
    {
        const bool got = s1[c->dexCaughtOff + (n - 1) / 8] >> ((n - 1) % 8) & 1;
        const bool saw = s1[c->dexSeenOff + (n - 1) / 8] >> ((n - 1) % 8) & 1;
        if (got) { caught[n] = 1; seen[n] = 1; any++; }
        else if (saw) { seen[n] = 1; any++; }
    }
    return true;
}
// A Pokémon's picture from a hack's own ROM, as an icon: for those no DS or 3DS game of the player's has
// (Galar, Hisui, Paldea). Its 64 x 64 battle picture, trimmed to what is drawn and fitted to 32 x 32. The
// ROM is read once and kept (GbaDex reads it in place).
struct HackRom { ::GbaDex::Bytes bytes; ::GbaDex::Data data; };
inline bool HackIcon(const std::vector<std::string>& roms, int dex, std::vector<uint32_t>& out)
{
    static std::map<std::string, std::unique_ptr<HackRom>> loaded;
    for (const std::string& rom : roms)
    {
        auto it = loaded.find(rom);
        if (it == loaded.end())
        {
            auto h = std::make_unique<HackRom>();
            if (FILE* f = fopen(rom.c_str(), "rb"))
            {
                uint8_t buf[1 << 16]; size_t got;
                while ((got = fread(buf, 1, sizeof buf, f)) > 0) h->bytes.insert(h->bytes.end(), buf, buf + got);
                fclose(f);
            }
            if (!h->bytes.empty()) { h->data.rom = &h->bytes; h->data.Load(h->bytes); }
            fprintf(stderr, "[dex] icons from %s: %d pictures\n", rom.c_str(), h->data.pictureCount);
            it = loaded.emplace(rom, std::move(h)).first;
        }
        if (it->second->bytes.empty()) continue;
        const ::GbaDex::Data& d = it->second->data;
        const int sp = d.Species(dex);
        if (sp <= 0) continue;
        const ::GbaDex::Picture p = d.Front(sp, false);
        if (!p.Ready()) continue;
        int x0 = p.width, y0 = p.height, x1 = -1, y1 = -1; // (what is drawn)
        for (int y = 0; y < p.height; y++)
            for (int x = 0; x < p.width; x++)
                if (p.pixels[(size_t)y * p.width + x] >> 24) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
        if (x1 < 0) continue;
        const int w = x1 - x0 + 1, h = y1 - y0 + 1, s = std::max(w, h), fit = std::min(s, 30);
        const int sw = std::max(1, w * fit / s), sh = std::max(1, h * fit / s), ox = (32 - sw) / 2, oy = (32 - sh) / 2;
        out.assign(32 * 32, 0);
        for (int j = 0; j < sh; j++)
            for (int i = 0; i < sw; i++)
                out[(size_t)(oy + j) * 32 + ox + i] = p.pixels[(size_t)(y0 + j * s / fit) * p.width + x0 + i * s / fit];
        return true;
    }
    return false;
}
}
inline CombinedDex& DexNow()
{
    static CombinedDex d;
    // (Looked at again at most every two seconds: each save's time, then read only if one changed.)
    // (The standard clock, not SDL's: the Switch launcher has no SDL.)
    const uint32_t now = (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    if (d.checkedAt && now - d.checkedAt < 2000) return d;
    d.checkedAt = now ? now : 1;
    const std::vector<MoverGame> gs = MoverGames();
    std::string key;
    for (const MoverGame& g : gs)
    {
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(std::filesystem::u8path(g.path), ec);
        key += g.path + "|" + (ec ? std::string("?") : std::to_string((long long)t.time_since_epoch().count())) + ";";
    }
    if (key == d.key && !d.key.empty()) return d;
    d.key = key;
    d.maxSpecies = 0;
    d.seen.assign(1026, 0);   // (#1 to #1025: Radical Red's Pokédex reaches Pecharunt)
    d.caught.assign(1026, 0);
    d.hackRoms.clear();
    d.games.clear();
    d.skipped.clear();
    const std::vector<HubGame> hubGames = HubGames(); // (a hack's ROM, for its SHA-1)
    for (const MoverGame& g : gs)
    {
        const std::string name = g.name.substr(0, g.name.find("  \xC2\xB7  "));
        if (g.hack)
        {
            std::string rom, why = "its ROM wasn't found";
            for (const HubGame& h : hubGames)
                if (h.path == g.path && h.g) { if (h.g->platform == GBA) rom = h.g->rom; else why = "only GBA hacks' Pokedexes are read"; }
            int max = 0, any = 0;
            if (!rom.empty() && HackDex::Read(rom, g.path, d.seen, d.caught, max, any, why))
            {
                d.maxSpecies = std::max(d.maxSpecies, max);
                d.games.push_back(name);
                d.hackRoms.push_back(rom);
                fprintf(stderr, "[dex] %s (a ROM hack): %d of %d in its Pokedex\n", name.c_str(), any, max);
                continue;
            }
            fprintf(stderr, "[dex] %s (a ROM hack) left out: %s\n", name.c_str(), why.c_str());
            d.skipped.push_back(name + " (a ROM hack)");
            continue;
        }
        std::string err;
        std::unique_ptr<PokemonHub::Save> s = PokemonHub::Save::Open(g.path, err, false);
        if (!s) { d.skipped.push_back(name); continue; }
        const int max = std::min(s->MaxSpecies(), (int)d.seen.size() - 1);
        int any = 0;
        for (int sp = 1; sp <= max; sp++)
        {
            if (s->DexCaught(sp)) { d.caught[sp] = 1; d.seen[sp] = 1; any++; }
            else if (s->DexSeen(sp)) { d.seen[sp] = 1; any++; }
        }
        d.maxSpecies = std::max(d.maxSpecies, max);
        d.games.push_back(name);
        fprintf(stderr, "[dex] %s: %d of %d in its Pokedex\n", name.c_str(), any, max);
    }
    return d;
}
// The rows: the regions the saves' Pokédexes reach (all of them up to the highest number known).
inline std::vector<DexRegion> DexRows()
{
    const CombinedDex& d = DexNow();
    std::vector<DexRegion> out;
    for (const DexRegion& r : DexRegions())
    {
        if (r.last == 0) { out.push_back({ r.name, 1, std::max(d.maxSpecies, 151) }); continue; }
        if (r.first <= std::max(d.maxSpecies, 151)) out.push_back(r);
    }
    return out;
}
inline int DexPageRows() { return (int)DexRows().size(); }
inline void DexCount(const CombinedDex& d, const DexRegion& r, int& seen, int& caught)
{
    seen = caught = 0;
    for (int sp = r.first; sp <= r.last && sp < (int)d.seen.size(); sp++) { seen += d.seen[sp]; caught += d.caught[sp]; }
}
// Each Pokémon's icon, as Move Pokémon shows it, kept once made (empty: none in the ROM found).
// (Made again when the hacks read change, so a dot becomes a picture once a hack's save is read.)
inline const std::vector<uint32_t>& DexIcon(int species)
{
    static std::map<int, std::vector<uint32_t>> cache;
    static std::vector<std::string> cacheRoms;
    const std::vector<std::string>& roms = DexNow().hackRoms;
    if (roms != cacheRoms) { cache.clear(); cacheRoms = roms; }
    auto it = cache.find(species);
    if (it != cache.end()) return it->second;
    std::vector<uint32_t> ic;
    if (!MonIcon(species, false, ic) && !HackDex::HackIcon(roms, species, ic)) ic.clear();
    return cache.emplace(species, std::move(ic)).first->second;
}
// An icon as caught (as it is), seen (darker) or neither (a faint shape).
inline void DrawDexIcon(Canvas& c, const std::vector<uint32_t>& ic, int x, int y, int size, int state)
{
    if (ic.size() < 32 * 32 || size <= 0) return;
    for (int j = 0; j < size; j++)
    {
        const int yy = y + j;
        if (yy < 0 || yy >= c.h) continue;
        for (int i = 0; i < size; i++)
        {
            const int xx = x + i;
            if (xx < 0 || xx >= c.w) continue;
            uint32_t p = ic[(size_t)(j * 32 / size) * 32 + (i * 32 / size)];
            if (!(p >> 24)) continue;
            uint32_t& dst = c.px[(size_t)yy * c.w + xx];
            if (state == 2) dst = p | 0xFF000000u;
            else if (state == 1)
                dst = 0xFF000000u | (((p >> 16) & 0xFF) * 2 / 5) << 16 | (((p >> 8) & 0xFF) * 2 / 5) << 8 | ((p & 0xFF) * 2 / 5);
            else
            {
                // (a faint silhouette: the background lightened a little)
                const uint32_t d = dst;
                dst = 0xFF000000u | (((d >> 16) & 0xFF) * 3 / 4 + 0x18) << 16 | (((d >> 8) & 0xFF) * 3 / 4 + 0x18) << 8 | ((d & 0xFF) * 3 / 4 + 0x18);
            }
        }
    }
}

inline void DrawDexPage(Canvas& c, bool solid, float u, int L, int R, int top, int bottom)
{
    GlassFocus& F = Focus();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint, green = 0xFF8FE3A2u, blue = 0xFF8CC8FFu;
    const CombinedDex& d = DexNow();
    const std::vector<DexRegion> rows = DexRows();
    const int n = (int)rows.size();
    F.prow = std::max(0, std::min(F.prow, n - 1));
    F.pact = -1;
    const bool stk = PhoneLook() && c.h > c.w;
    const int gap = (int)(18 * u), pad = (int)(14 * u);
    const int lw = stk ? R - L : std::max((int)(280 * u), (int)((R - L - gap) * 0.32f));
    // (Rows sized to the panel: nine fill it, as the regions up to Alola did; past nine the list scrolls, with the
    // ROMs list's bar, so a new region or a hack's own row needs nothing here. Upright on a phone, at most 45%.)
    const int availH = stk ? (int)((bottom - top) * 0.45f) : bottom - top;
    const int step = std::max((int)(40 * u), std::min((int)(62 * u), (availH - 2 * pad) / 9));
    const int rg = std::max(2, step / 8), rowH = step - rg;
    const int vis = std::max(1, (availH - 2 * pad + rg) / step);
    const int lh = stk ? std::min(availH, 2 * pad + std::min(n, vis) * step - rg) : availH;
    if (!F.freeScroll) { if (F.prow < F.rScroll) F.rScroll = F.prow; if (F.prow >= F.rScroll + vis) F.rScroll = F.prow - vis + 1; } // (as the ROMs list: a finger's scroll stays put)
    F.rScroll = std::max(0, std::min(F.rScroll, std::max(0, n - vis)));
    Menu::FrostBox(c, solid, L, top, lw, lh, 18 * u);
    F.pX = L + pad; F.pY = top + pad; F.pW = lw - 2 * pad; F.pRow = step; F.rVis = vis; F.aW = 0;
    for (int i = F.rScroll; i < n && i < F.rScroll + vis; i++)
    {
        const int rx = L + pad, ry = top + pad + (i - F.rScroll) * step, rww = lw - 2 * pad, mid = ry + rowH / 2;
        if (i == F.prow)
        {
            if (F.side < 0) Glass::Glow(c, rx, ry, rww, rowH, 14 * u, u);
            Glass::Round(c, rx, ry, rww, rowH, 14 * u, Menu::FrostChosen, Glass::ChosenEdge(), 1.5f * u);
        }
        else Glass::Round(c, rx, ry, rww, rowH, 14 * u, SettingsArt::Row, 0x3DFFFFFF, 1.0f * u);
        int seen, caught;
        DexCount(d, rows[i], seen, caught);
        const int total = rows[i].last - rows[i].first + 1;
        GT(c, rx + (int)(16 * u), mid, rows[i].name, 16 * u, text, true);
        const std::string st = std::to_string(caught) + " / " + std::to_string(total);
        const int chipW = GW(st, 12 * u, true) + (int)(20 * u), chipX = rx + rww - (int)(14 * u) - chipW;
        Glass::Round(c, chipX, mid - (int)(11 * u), chipW, (int)(22 * u), 11 * u, 0x24FFFFFFu);
        GT(c, chipX + (int)(10 * u), mid, st, 12 * u, caught == total ? green : text, true);
    }
    if (n > vis) // (the ROMs list's bar)
    {
        const int tx = L + lw - (int)(7 * u), ty = top + (int)(16 * u), th = lh - (int)(32 * u);
        Glass::Round(c, tx, ty, (int)(3 * u), th, 1.5f * u, 0x26FFFFFFu);
        const int thumbH = std::max((int)(24 * u), th * vis / n), thumbY = ty + (th - thumbH) * F.rScroll / std::max(1, n - vis);
        Glass::Round(c, tx, thumbY, (int)(3 * u), thumbH, 1.5f * u, 0xCCFFFFFFu);
    }
    // The chosen region: its Pokémon, and how far along it is.
    const int dx = stk ? L : L + lw + gap, dTop = stk ? top + lh + gap : top, dw = stk ? R - L : R - dx, dh = bottom - dTop;
    if (dh < (int)(80 * u)) return;
    Menu::FrostBox(c, solid, dx, dTop, dw, dh, 18 * u);
    const DexRegion& r = rows[F.prow];
    int seen, caught;
    DexCount(d, r, seen, caught);
    const int total = r.last - r.first + 1, ix = dx + (int)(22 * u), iw = dw - (int)(44 * u);
    int y = dTop + (int)(22 * u);
    GT(c, ix, y + 12 * u, std::string(r.name) + " Pok\xC3\xA9" "dex", 22 * u, text, true);
    const std::string counts = std::to_string(caught) + " caught   \xC2\xB7   " + std::to_string(seen) + " seen   \xC2\xB7   " + std::to_string(total) + " in all";
    GTFit(c, ix, y + 42 * u, counts, 14 * u, iw, caught == total ? green : blue, true);
    y += (int)(62 * u);
    // (Who is counted, on one line under the grid.)
    std::string from = d.games.empty() ? std::string("No saves with a Pok\xC3\xA9" "dex yet: play a game and save it.") : "From: ";
    for (size_t k = 0; k < d.games.size(); k++) from += (k ? ", " : "") + d.games[k];
    if (!d.skipped.empty())
    {
        from += ".  Left out: ";
        for (size_t k = 0; k < d.skipped.size(); k++) from += (k ? ", " : "") + d.skipped[k];
    }
    const int footH = (int)(46 * u), gridTop = y, gridH = dTop + dh - footH - gridTop;
    // The largest icon that fits them all.
    int size = (int)(48 * u);
    while (size > 8)
    {
        const int cols = std::max(1, iw / size), rowsNeeded = (total + cols - 1) / cols;
        if (rowsNeeded * size <= gridH) break;
        size--;
    }
    const int cols = std::max(1, iw / size), x0 = ix + (iw - cols * size) / 2;
    for (int k = 0; k < total; k++)
    {
        const int sp = r.first + k;
        const int state = sp < (int)d.caught.size() && d.caught[sp] ? 2 : sp < (int)d.seen.size() && d.seen[sp] ? 1 : 0;
        const int x = x0 + (k % cols) * size, yy = gridTop + (k / cols) * size;
        const std::vector<uint32_t>& ic = DexIcon(sp);
        if (!ic.empty()) DrawDexIcon(c, ic, x, yy, size, state);
        else Glass::Round(c, x + size / 3, yy + size / 3, size / 3, size / 3, size / 6.0f, state == 2 ? 0xC0FFFFFFu : state == 1 ? 0x60FFFFFFu : 0x20FFFFFFu);
    }
    const std::vector<std::string> lines = WrapLines(from, 12 * u, iw, false);
    int fy = dTop + dh - footH + (int)(10 * u);
    for (size_t k = 0; k < lines.size() && k < 2; k++, fy += (int)(17 * u)) GT(c, ix, fy, lines[k], 12 * u, hint, false);
}
#endif
