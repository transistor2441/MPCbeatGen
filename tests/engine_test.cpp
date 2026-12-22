// Offline tests of the rhythm engine. Build and run from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -Isrc tests/engine_test.cpp -o /tmp/engine_test && /tmp/engine_test [style number to print]
#include "bg_engine.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace bg;
static int fails = 0, checks = 0;
static void check(bool ok, const char* what, int a = -1, int b = -1) { ++checks; if (!ok) { ++fails; std::printf("FAIL %s (%d, %d)\n", what, a, b); } }
static bool same(const Line& a, const Line& b) { return std::memcmp(&a, &b, sizeof a) == 0; }
static int count(const Line& l, int from = 0, int to = kSteps) { int n = 0; for (int i = from; i < to; ++i) n += l.s[i].vel > 0; return n; }

static Settings all(int style)
{
    Settings s; s.style = style;
    for (int p = 0; p < kPads; ++p) { s.type[p] = kitType(kStyles[style].cat, p); s.changePad[p] = true; }
    for (bool& x : s.changeSection) x = true;
    return s;
}
static void print(const Bank& b, const Settings& s, int bars)
{
    for (int sec = 0; sec < kSections; ++sec)
    {
        std::printf("%s\n", kSectionNames[sec]);
        for (int p = 0; p < kPads; ++p)
        {
            std::printf("  %2d %-10s ", p + 1, kTypeNames[s.type[p]]);
            for (int i = 0; i < 16 * bars; ++i) { const Cell& c = b.l[sec][p].s[i]; std::printf("%s%c", i && i % 16 == 0 ? "|" : "", !c.vel ? '.' : c.rat > 1 ? 'r' : c.vel > 105 ? 'X' : c.vel < 60 ? 'g' : 'x'); }
            std::printf("\n");
        }
    }
}

int main(int argc, char** argv)
{
    if (argc > 1) { Settings s = all(std::atoi(argv[1])); Bank b; Engine::generate(b, s, argc > 2 ? (uint32_t)std::atoi(argv[2]) : 7u); std::printf("%s\n", kStyles[s.style].name); print(b, s, 4); return 0; }

    // The table: patterns of 16 or 32 known characters, categories in order and none empty
    for (int i = 0; i < kNumStyles; ++i)
    {
        const Style& y = kStyles[i];
        for (const char* t : {y.kick, y.snare, y.clap, y.hat, y.open})
        {
            std::string x(t); size_t a = 0;
            while (a <= x.size()) { size_t e = x.find('|', a); if (e == std::string::npos) e = x.size(); check(e - a == 16 || e - a == 32, y.name, (int)(e - a), (int)a); a = e + 1; }
            check(x.find_first_not_of("Xx13579gr.|") == std::string::npos, y.name);
        }
        check(i == 0 || kStyles[i - 1].cat <= y.cat, "categories in order", i);
    }
    for (int c = 0; c < kNumCats; ++c) check(kStyles[firstStyleOf(c)].cat == c, "category not empty", c);

    // The gimmicks: known style and instrument names, patterns of 16 or 32 steps
    for (const Gimmick& g : kGimmicks)
    {
        bool known = false; for (const Style& y : kStyles) known = known || std::string(y.name) == g.style;
        check(known, g.style);
        std::string x(g.lines); size_t a = 0;
        while (a < x.size())
        {
            size_t e = x.find(';', a); if (e == std::string::npos) e = x.size();
            const std::string one = x.substr(a, e - a); const size_t eq = one.find('=');
            bool type = false; for (const char* n : kTypeNames) type = type || one.substr(0, eq) == n;
            check(type, one.c_str());
            size_t q = eq + 1;
            while (q <= one.size()) { size_t f = one.find('|', q); if (f == std::string::npos) f = one.size(); check(f - q == 16 || f - q == 32, (std::string(g.style) + " " + one).c_str(), (int)(f - q)); q = f + 1; }
            a = e + 1;
        }
    }

    int kickSame = 0, mainSame = 0, runs = 0;
    for (int style = 0; style < kNumStyles; ++style)
        for (uint32_t seed = 1; seed <= 60; ++seed)
        {
            Settings s = all(style);
            s.random = (seed % 5) * 0.25f; s.density = ((int)(seed % 7) - 3) / 3.0f; s.variation = (seed % 3) * 0.5f; s.bars = 1 << (seed % 3);
            if (seed % 4 == 0) for (int p = 0; p < kPads; ++p) s.type[p] = (int)((seed * 7 + (uint32_t)p * 5) % kNumTypes);
            Bank b; const int n = Engine::generate(b, s, seed);
            check(n == kSections * kPads, "everything written", n);
            for (auto& sec : b.l) for (Line& l : sec) for (Cell& c : l.s) check(c.vel <= 127 && c.rat >= 1 && c.rat <= 4 && c.len >= 1 && c.len <= 64, "cell in range", style, (int)seed);
            // same seed, same beat
            Bank again; Engine::generate(again, s, seed); check(std::memcmp(&b, &again, sizeof b) == 0, "repeatable", style);

            // Off pads are silent; a kick pad plays (MAIN, first kick)
            bool firstKick = true, firstSnare = true;
            for (int p = 0; p < kPads; ++p)
            {
                if (s.type[p] == tOff) for (auto& sec : b.l) check(count(sec[p]) == 0, "Off is silent", p);
                if (s.type[p] == tKick && firstKick)
                {
                    firstKick = false;
                    check(count(b.l[sMain][p]) >= 2, "kick plays", style, (int)seed);
                    check(count(b.l[sBreak1][p]) <= 4, "break without kick", style);
                    if (s.random <= 0.5f && std::string(kStyles[style].kick).size() == 16) for (int i = 0; i < 64; i += 4) if (kStyles[style].kick[i % 16] == 'X') check(b.l[sMain][p].s[i].vel > 0, "four on the floor stays", style, i);
                }
                if (s.type[p] == tSnare && firstSnare)
                {
                    firstSnare = false; const int len = 16 * s.bars;
                    check(count(b.l[sBreak2][p], len / 2, len) > count(b.l[sBreak2][p], 0, len / 2), "the build-up builds", style, s.bars);
                }
            }
            // Signature hits of MAIN survive in VAR1 and VAR2
            for (int p = 0; p < kPads; ++p) for (int i = 0; i < 32; ++i) if (b.l[sMain][p].s[i].sig) { check(b.l[sVar1][p].s[i].vel > 0, "signature kept in VAR1", style, i); check(b.l[sVar2][p].s[i].vel > 0, "signature kept in VAR2", style, i); }
            // Keep: nothing else moves
            Settings k = s; Bank c = b;
            for (int p = 0; p < kPads; ++p) k.changePad[p] = p % 3 == 0;
            for (int q = 0; q < kSections; ++q) k.changeSection[q] = q % 2 == (int)(seed % 2);
            Engine::generate(c, k, seed + 1000);
            for (int q = 0; q < kSections; ++q) for (int p = 0; p < kPads; ++p) if (!(k.changePad[p] && k.changeSection[q])) check(same(b.l[q][p], c.l[q][p]), "Keep keeps", q, p);
            // Variations differ from MAIN; a new press gives another beat
            Settings d = all(style); d.random = 0.3f; Bank e, f; Engine::generate(e, d, seed); Engine::generate(f, d, seed + 5000);
            int diff = 0; for (int p = 0; p < kPads; ++p) diff += !same(e.l[sMain][p], e.l[sVar2][p]);
            check(diff >= 2, "VAR2 differs from MAIN", style, diff);
            int alike = 0; for (int p = 0; p < kPads; ++p) alike += same(e.l[sMain][p], f.l[sMain][p]);
            mainSame += alike == kPads; kickSame += same(e.l[sMain][0], f.l[sMain][0]); ++runs;
            for (int q = sFill1; q <= sFill2; ++q) { int fd = 0; for (int p = 0; p < kPads; ++p) fd += !same(e.l[sMain][p], e.l[q][p]); check(fd >= 4, "a fill differs from MAIN", style, fd); }
        }
    check(mainSame == 0, "two presses never give the same MAIN", mainSame);
    std::printf("%d styles, %d types, %d beats compared (kick line identical in %d %%)\n%s: %d checks, %d failures\n", kNumStyles, (int)kNumTypes, runs, 100 * kickSame / runs, fails ? "FAILED" : "PASSED", checks, fails);
    return fails != 0;
}
