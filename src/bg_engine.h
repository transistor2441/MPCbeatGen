// bg_engine.h - MPCbeatGen: makes the rhythms. No audio, no MIDI, no host: plain data in, plain data out.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 transistor2441
//
// A BANK holds 7 sections (MAIN, VAR1, VAR2, BREAK1, BREAK2, FILL1, FILL2) x 16 pads x 4 bars of 16 steps.
//
//   MAIN     drawn from the style's patterns and rules; bars 2 to 4 repeat bar 1 with small changes.
//   VAR1/2   MAIN's lines, changed a little (VAR1) or more (VAR2).
//   BREAK1   MAIN without its low end, thinned out.
//   BREAK2   a build-up: starts empty, comes back bar after bar, snare roll at the end.
//   FILL1/2  MAIN, then a fill in the last beat(s) (FILL1) or on most of the bar (FILL2). Each bar is another fill.
//
// generate() rewrites only the cells whose section AND pad are both on Change. The sections other than MAIN always
// start from the MAIN lines present in the bank, so "MAIN on Keep, VAR1 on Change" gives a new variation of the same beat.
#pragma once

#include "bg_styles.h"

#include <algorithm>
#include <cstring>
#include <string>

namespace bg {

constexpr int kPads = 16, kBars = 4, kSteps = 16 * kBars;
enum Section : uint8_t { sMain, sVar1, sVar2, sBreak1, sBreak2, sFill1, sFill2, kSections };
inline const char* const kSectionNames[kSections] = {"MAIN", "VAR1", "VAR2", "BREAK1", "BREAK2", "FILL1", "FILL2"};

struct Cell { uint8_t vel = 0, rat = 1, len = 1, sig = 0; };   // velocity (0 = rest), repeats inside the step, length in steps, signature hit
struct Line { Cell s[kSteps]; };
struct Bank { Line l[kSections][kPads]; uint32_t shape = 1; uint8_t style = 0; };   // shape: seeds what the pads share (where a fill starts)

struct Settings
{
    int   style = 0;
    int   type[kPads] = {};
    float density = 0.0f;       // -1..1
    float random = 0.3f;        // 0..1: how far from the style's patterns
    float variation = 0.5f;     // 0..1: how far VAR1 / VAR2 go from MAIN
    int   bars = 2;             // 1, 2 or 4: the length that plays (BREAK2 builds up over it)
    bool  changePad[kPads] = {};
    bool  changeSection[kSections] = {};
};

struct Rng
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u ^ 0x9e3779b9u) { if (!s) s = 1; for (int i = 0; i < 4; ++i) next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
    int   pick(int n) { return n > 1 ? (int)(next() % (uint32_t)n) : 0; }
    int   range(int a, int b) { return a + pick(b - a + 1); }
    bool  chance(float p) { return uni() < p; }
};

class Engine
{
public:
    // Returns how many lines (section x pad) were written.
    static int generate(Bank& b, const Settings& set, uint32_t seed)
    {
        const Settings& c = set;
        Rng seeds(seed);
        bool all = true;
        for (bool x : c.changePad) all = all && x;
        if (all) b.shape = seeds.next();                       // new fills everywhere; otherwise they stay together with the kept pads
        b.style = (uint8_t)c.style;
        int written = 0;

        if (c.changeSection[sMain])
        {
            // Kicks first, then the backbeat, then the rest: basses and percussion listen to them.
            for (int pass = 0; pass < 3; ++pass)
                for (int p = 0; p < kPads; ++p)
                {
                    const int t = c.type[p];
                    const int when = t == tKick ? 0 : classOf(t) == cBack ? 1 : 2;
                    const uint32_t sd = when == pass ? seeds.next() : 0;
                    if (when != pass || !c.changePad[p]) continue;
                    Rng r(sd);
                    b.l[sMain][p] = mainLine(b, c, p, r);
                    ++written;
                }
        }
        for (int s = sVar1; s < kSections; ++s)
            for (int p = 0; p < kPads; ++p)
            {
                Rng r(seeds.next());
                if (!c.changeSection[s] || !c.changePad[p]) continue;
                const Line& m = b.l[sMain][p];
                Line& out = b.l[s][p];
                switch (s)
                {
                    case sVar1:   out = varLine(m, c, p, 0.25f + 0.5f * c.variation, false, r); break;
                    case sVar2:   out = varLine(m, c, p, 0.45f + 0.7f * c.variation, true, r); break;
                    case sBreak1: out = breakLine(m, c, p, r); break;
                    case sBreak2: out = buildLine(m, c, p, r); break;
                    default:      out = fillLine(m, c, p, s == sFill2, b.shape, r); break;
                }
                ++written;
            }
        return written;
    }

private:
    static const Style& st(const Settings& c) { return kStyles[c.style < 0 || c.style >= kNumStyles ? 0 : c.style]; }
    static uint8_t vel(float v) { return (uint8_t)std::min(127, std::max(1, (int)(v + 0.5f))); }
    static void hit(Cell& c, float v, int len = 1, int rat = 1) { c.vel = vel(v); c.len = (uint8_t)std::min(64, std::max(1, len)); c.rat = (uint8_t)rat; }
    static bool on(const Cell& c) { return c.vel > 0; }

    // The rank of a pad among the pads of the same type (0 = first): the second kick must not double the first.
    static int rankOf(const Settings& c, int p) { int n = 0; for (int q = 0; q < p; ++q) n += c.type[q] == c.type[p]; return n; }

    // The kicks of the bank's MAIN, all kick pads together.
    static void collect(const Bank& b, const Settings& c, int type, int skip, bool out[kSteps])
    {
        std::memset(out, 0, sizeof(bool) * kSteps);
        for (int p = 0; p < kPads; ++p)
            if (c.type[p] == type && p != skip) for (int i = 0; i < kSteps; ++i) out[i] = out[i] || on(b.l[sMain][p].s[i]);
    }

    // ---- density: p is the chance the style gives to an optional hit
    static float dens(const Settings& c, float p) { return c.density >= 0 ? p + (1.0f - p) * c.density * 0.6f : p * (1.0f + c.density); }

    // ---- a pattern string -> bars 1 and 2
    static int alternatives(const char* s) { int n = 1; for (; *s; ++s) n += *s == '|'; return n; }
    static void fromPattern(Line& l, const char* text, int alt, const Settings& c, Rng& r, float base, bool optionalAnchors, bool signature = false)
    {
        while (alt > 0) { while (*text && *text != '|') ++text; if (*text) ++text; --alt; }
        int n = 0; while (text[n] && text[n] != '|') ++n;
        if (n < 16) return;
        for (int i = 0; i < 32; ++i)
        {
            const char ch = text[i % n];
            Cell& x = l.s[i];
            const float jitter = (r.uni() - 0.5f) * 10.0f;
            // Below half density the plain hits off the beat start to go; accents stay.
            const float keep = optionalAnchors && c.density < 0 ? 1.0f + c.density * (i % 4 ? 0.9f : 0.5f) : 1.0f;
            if (ch == 'X') { hit(x, base + 14 + jitter * 0.5f); x.sig = 1; }
            else if (ch == 'x') { if (r.chance(keep)) hit(x, base + jitter); x.sig = on(x) && signature; }
            else if (ch == 'r') { if (r.chance(keep)) hit(x, base - 6 + jitter, 1, r.range(2, 4)); }
            else if (ch == 'g') { if (r.chance(dens(c, 0.6f))) hit(x, 38 + r.uni() * 16); }
            else if (ch >= '1' && ch <= '9') { if (r.chance(dens(c, (float)(ch - '0') * 0.1f))) hit(x, base - 14 + jitter); }
        }
    }

    // The style's own line for this instrument, if it has one.
    static bool gimmick(Line& l, const Style& y, int type, const Settings& c, Rng& r)
    {
        for (const Gimmick& g : kGimmicks)
        {
            if (std::strcmp(g.style, y.name) != 0) continue;
            const std::string all(g.lines), key = std::string(kTypeNames[type]) + "=";
            size_t a = 0;
            while (a < all.size())
            {
                size_t e = all.find(';', a); if (e == std::string::npos) e = all.size();
                if (all.compare(a, key.size(), key) == 0)
                {
                    const std::string text = all.substr(a + key.size(), e - a - key.size());
                    fromPattern(l, text.c_str(), r.pick(alternatives(text.c_str())), c, r, classOf(type) == cPerc || classOf(type) == cHat ? 82.0f : 94.0f, false, true);
                    return true;
                }
                a = e + 1;
            }
        }
        return false;
    }

    // ---- evenly spread hits (Euclid / Bjorklund by rounding), rotated
    static bool euclid(int step, int hits, int len, int rot) { const int i = ((step + rot) % len + len) % len; return (i * hits) % len < hits; }

    // ---- one step off the pattern here and there. strong = how much (0..1)
    static void mutate(Line& l, int from, int to, float strong, const Settings& c, int cls, bool keepBeats, Rng& r)
    {
        for (int i = from; i < to; ++i)
        {
            Cell& x = l.s[i];
            const bool beat = i % 4 == 0;
            if (on(x))
            {
                if (x.sig || (keepBeats && beat)) continue;                   // the gimmick of the style stays
                const float p = strong * (x.vel > 105 ? 0.08f : 0.3f);
                if (r.chance(p))
                {
                    const int to2 = i + (r.chance(0.5f) ? 1 : -1);             // move it, or drop it
                    if (r.chance(0.6f) && to2 >= from && to2 < to && !on(l.s[to2])) l.s[to2] = x;
                    x = Cell();
                }
            }
            else if (!beat)
            {
                const float add = cls == cHat ? 0.16f : cls == cPerc ? 0.10f : cls == cLow ? 0.05f : 0.05f;
                if (r.chance(strong * add * (1.0f + c.density * 0.8f))) hit(x, cls == cBack ? 40 + r.uni() * 18 : 66 + r.uni() * 26);
            }
        }
    }

    static void copyBar(Line& l, int from, int to) { for (int i = 0; i < 16; ++i) l.s[to * 16 + i] = l.s[from * 16 + i]; }
    static bool empty(const Line& l) { for (const Cell& x : l.s) if (on(x)) return false; return true; }

    // Bars 1 and 2 are written: repeat them as 3 and 4, with something new at the turn.
    static void phrase(Line& l, const Settings& c, int cls, bool keepBeats, Rng& r)
    {
        copyBar(l, 0, 2); copyBar(l, 1, 3);
        const float k = 0.15f + c.random * 0.6f;
        mutate(l, 16 + 8, 32, k, c, cls, keepBeats, r);
        mutate(l, 48 + 4, 64, k * 1.5f, c, cls, keepBeats, r);
    }

    // ---- MAIN ---------------------------------------------------------------------------------------------------------
    static Line mainLine(const Bank& b, const Settings& c, int p, Rng& r)
    {
        Line l;
        const Style& y = st(c);
        const int t = c.type[p], rank = rankOf(c, p), cls = classOf(t);
        if (t == tOff) return l;
        const float sync = y.sync * 0.01f, perc = y.perc * 0.01f, ghost = y.ghost * 0.01f;
        bool kick[kSteps], back[kSteps], same[kSteps];
        collect(b, c, tKick, t == tKick ? p : -1, kick);
        collect(b, c, tSnare, t == tSnare ? p : -1, back);
        {
            bool clap[kSteps]; collect(b, c, tClap, t == tClap ? p : -1, clap);
            for (int i = 0; i < kSteps; ++i) back[i] = back[i] || clap[i];
        }
        collect(b, c, t, p, same);
        const bool fourFloor = kick[0] && kick[4] && kick[8] && kick[12];
        bool keepBeats = false, phrased = true;

        auto pat = [&](const char* text, float base, bool optional) { fromPattern(l, text, r.pick(alternatives(text)), c, r, base, optional); };
        // Free hits: euclidean or drawn, away from the kick and the snare.
        auto spread = [&](int lo, int hi, float base, bool avoid)
        {
            const float d = std::min(1.0f, std::max(0.0f, perc * (1.0f + c.density * 0.8f)));
            const int n = std::max(1, (int)(lo + (hi - lo) * d * (0.6f + 0.4f * r.uni()) + 0.5f));
            const int rot = r.pick(16), len = r.chance(0.25f + 0.3f * c.random) ? (r.chance(0.5f) ? 12 : 32) : 16;
            for (int i = 0; i < 32; ++i)
            {
                if (!euclid(i, len == 32 ? n * 2 - 1 : n, len, rot)) continue;
                if (avoid && (kick[i] || back[i]) && r.chance(0.75f)) continue;
                if (same[i] && r.chance(0.8f)) continue;
                hit(l.s[i], base + (i % 4 == 2 ? 10 : 0) + (r.uni() - 0.5f) * 26);
            }
        };
        const int rotatedOff = 2;                                          // the offbeat 8th

        if (rank == 0 && gimmick(l, y, t, c, r))
        {
            if (t == tBassL || t == t808) stretch(l, 32, 6); else if (t == tChord) stretch(l, 32, 3);
        }
        else switch (t)
        {
            case tKick:
                if (rank == 0) { fromPattern(l, y.kick, r.pick(alternatives(y.kick)), c, r, 106, false, true); keepBeats = on(l.s[0]) && on(l.s[4]) && on(l.s[8]) && on(l.s[12]); }
                else                                                       // the second kick answers the first
                {
                    static const uint8_t where[] = {3, 6, 7, 10, 11, 13, 14, 15};
                    for (int i = 0; i < 32; ++i)
                        for (uint8_t w : where) if (i % 16 == w && !kick[i] && !same[i] && r.chance(dens(c, 0.06f + 0.14f * sync))) hit(l.s[i], 74 + r.uni() * 22);
                }
                break;
            case tSnare:
                if (rank == 0)
                {
                    fromPattern(l, y.snare, r.pick(alternatives(y.snare)), c, r, 104, false, true);
                    for (int i = 1; i < 32; ++i) if (!on(l.s[i]) && !kick[i] && i % 4 && r.chance(dens(c, ghost * 0.18f))) hit(l.s[i], 34 + r.uni() * 18);
                }
                else                                                       // the second snare: ghosts and pick-ups
                    for (int i = 0; i < 32; ++i) if (i % 4 && !back[i] && !kick[i] && r.chance(dens(c, 0.05f + ghost * 0.22f))) hit(l.s[i], 36 + r.uni() * 30);
                break;
            case tGhost:
                for (int i = 1; i < 32; ++i) if (i % 4 && !back[i] && !kick[i] && r.chance(dens(c, 0.1f + ghost * 0.35f))) hit(l.s[i], 30 + r.uni() * 24);
                break;
            case tClap:
                fromPattern(l, y.clap, r.pick(alternatives(y.clap)), c, r, 104, false, true);
                if (rank > 0) for (int i = 0; i < 32; ++i) if (same[i] || i % 8 == 4) l.s[i] = Cell();
                if (empty(l) && back[4] == false && back[8] == false && back[12] == false) hit(l.s[r.chance(0.5f) ? 12 : 28], 102);
                break;
            case tHatC:
                if (rank == 0) pat(y.hat, 82, true);
                else spread(3, 9, 62, false);                              // a second, lighter hat
                for (int i = 0; i < 32; ++i) if (on(l.s[i]) && i % 4 == rotatedOff) l.s[i].vel = vel(l.s[i].vel + 12.0f);
                break;
            case tHatO: pat(y.open, 92, true); break;
            case tRide:
                if (r.chance(0.55f)) { for (int i = rotatedOff; i < 32; i += 4) hit(l.s[i], 84 + r.uni() * 10); }
                else for (int i = 0; i < 32; i += r.chance(0.5f) ? 4 : 2) hit(l.s[i], (i % 4 ? 66 : 86) + r.uni() * 8);
                break;
            case tShaker:
                for (int i = 0; i < 32; ++i) if (r.chance(dens(c, i % 2 ? 0.75f : 0.95f))) hit(l.s[i], (i % 4 == 2 ? 88.0f : i % 2 ? 50.0f : 68.0f) + r.uni() * 10);
                break;
            case tTamb:
                { const bool two = r.chance(0.4f); for (int i = 0; i < 32; ++i) if (two ? i % 8 == 4 : i % 4 == 2) hit(l.s[i], 84 + r.uni() * 12); }
                break;
            case tRim:   spread(2, 6, 78, true); break;
            case tPerc:  spread(2, 9, 78, true); break;
            case tConga: spread(4, 9, 82, true); break;
            case tBongo: spread(4, 10, 74, true); break;
            case tClick: spread(3, 9, 56, false); break;
            case tCowbell: spread(2, 5, 80, true); break;
            case tClave:
            {
                static const char* k[4] = {"X..x..x...x.x...", "X..x...x..x.x...", "..x.x...X..x..x.", "X..x..x..x..x..."};   // son, rumba, 2-3, bossa
                fromPattern(l, k[r.pick(4)], 0, c, r, 88, false);
                break;
            }
            case tTom: case tTomLo: case tTomHi: spread(1, 5, 82, true); for (int i = 0; i < 8; ++i) if (r.chance(0.6f)) l.s[i] = Cell(); break;
            case tBassS: bassLine(l, y, kick, false, c, r); break;
            case tBassL: bassLine(l, y, kick, true, c, r); break;
            case t808:
                for (int i = 0; i < 32; ++i) if (kick[i] && r.chance(i % 16 ? 0.85f : 1.0f)) hit(l.s[i], 104, 2);
                if (empty(l)) hit(l.s[0], 108, 6);
                stretch(l, 32, 8);
                break;
            case tRumble:                                                  // the tail between the kicks
                for (int i = 0; i < 32; ++i) if (!kick[i] && (fourFloor ? i % 4 == 2 : (i % 4 && kick[(i + 30) % 32]))) hit(l.s[i], 88 + r.uni() * 10, 2);
                break;
            case tChord: case tStab: chordLine(l, y, kick, t == tChord, same, c, r); break;
            case tLead:
                { const int n = r.range(3, 5 + (int)(6 * sync)), rot = r.pick(16); for (int i = 0; i < 32; ++i) if (euclid(i, n, 16, rot) && r.chance(dens(c, 0.85f))) hit(l.s[i], 78 + r.uni() * 26); }
                break;
            case tPad:  hit(l.s[0], 84, 32); if (r.chance(0.4f)) { l.s[0].len = 16; hit(l.s[16], 80, 16); } break;
            case tBreak: hit(l.s[0], 100, 16); hit(l.s[16], 100, 16); if (r.chance(0.4f)) { l.s[16].len = 8; hit(l.s[24], 96, 8); } break;
            case tCrash: hit(l.s[0], 104, 8); phrased = false; break;      // once, on the first beat of the loop
            case tRiser: { const int bar = std::max(0, c.bars - 1); hit(l.s[bar * 16], 90, 16); phrased = false; break; }   // the last bar
            case tVocal: { const int n = r.range(1, 3); for (int k = 0; k < n; ++k) { const int i = 2 * r.pick(16) + (r.chance(sync * 0.5f) ? 1 : 0); if (!same[i]) hit(l.s[i], 88 + r.uni() * 16, 2); } break; }
            case tFx: { const int i = 16 * r.pick(2) + 2 * r.range(1, 7); hit(l.s[i], 84 + r.uni() * 16, 4); if (r.chance(0.35f)) hit(l.s[(i + 11) % 32], 72, 2); break; }
            default: break;
        }
        if (phrased && t != tPad && t != tBreak)
        {
            if (c.random > 0.05f) mutate(l, 0, 32, c.random * c.random * 1.2f, c, cls, keepBeats && c.random < 0.8f, r);
            const bool rare = cls == cTonal || cls == cFx;
            if (rare) { copyBar(l, 0, 2); copyBar(l, 1, 3); mutate(l, 48, 64, c.random * 0.4f, c, cls, false, r); }
            else phrase(l, c, cls, keepBeats, r);
        }
        else if (t == tPad || t == tBreak) { copyBar(l, 0, 2); copyBar(l, 1, 3); }
        return l;
    }

    // Makes each note last until the next one (at most maxLen steps); bars 1..n/16 only.
    static void stretch(Line& l, int n, int maxLen)
    {
        for (int i = 0; i < n; ++i)
        {
            if (!on(l.s[i])) continue;
            int k = 1; while (k < maxLen && i + k < n && !on(l.s[i + k])) ++k;
            l.s[i].len = (uint8_t)k;
        }
    }

    static void bassLine(Line& l, const Style& y, const bool kick[kSteps], bool lng, const Settings& c, Rng& r)
    {
        const float sync = y.sync * 0.01f;
        Bass mode = y.bass;
        if (lng && (mode == bRoll || mode == bOff8)) mode = bLong;                // two basses do not play the same thing
        if (!lng && mode == bLong) mode = bSync;
        const int cell = r.pick(3);
        for (int i = 0; i < 32; ++i)
        {
            const int q = i % 4;
            float p = 0;
            switch (mode)
            {
                case bOff8: p = q == 2 ? 0.95f : q == 3 ? 0.15f * sync : 0; break;
                case bRoll: p = q == 0 ? 0 : cell == 0 ? 0.97f : cell == 1 ? (q == 1 ? 0.35f : 0.95f) : (q == 2 ? 0.97f : 0.6f); break;
                case bKick: p = kick[i] ? 0.85f : q ? 0.10f + 0.12f * sync : 0; break;
                case bSync: p = kick[i] ? (i % 16 ? 0.15f : 0.35f) : q == 3 ? 0.18f + 0.3f * sync : q == 2 ? 0.34f : q == 1 ? 0.12f * (1 + sync) : 0.12f; break;
                case bDub:  { static const uint8_t d[8] = {85, 0, 15, 45, 10, 0, 60, 20}; p = d[(i / 2) % 8] * 0.01f * (i % 2 ? 0.25f : 1.0f); break; }
                case bLong: p = i % 16 == 0 ? 0.9f : kick[i] ? 0.45f : q == 2 ? 0.12f : q == 3 ? 0.10f + 0.14f * sync : 0; break;
            }
            if (mode != bRoll && mode != bOff8) p = dens(c, p); else if (c.density < 0) p *= 1.0f + c.density * 0.7f;
            if (p > 0 && r.chance(p)) hit(l.s[i], (kick[i] ? 100.0f : q == 2 ? 98.0f : 84.0f) + r.uni() * 10);
        }
        if (empty(l)) hit(l.s[kick[2] ? 3 : 2], 96);
        for (int i = 0; i < 16; ++i) if (r.chance(0.8f)) l.s[16 + i] = l.s[i];   // bar 2 answers bar 1
        if (lng) stretch(l, 32, mode == bLong ? 12 : 6); else if (mode == bDub) stretch(l, 32, 3);
    }

    static void chordLine(Line& l, const Style& y, const bool kick[kSteps], bool chord, const bool same[kSteps], const Settings& c, Rng& r)
    {
        const float sync = y.sync * 0.01f;
        const Chords mode = y.chords == hHeld && !chord ? hSync : y.chords;
        if (mode == hHeld) { hit(l.s[0], 86, 12); if (r.chance(0.5f)) hit(l.s[16 + 2 * r.pick(4)], 82, 10); return; }
        if (mode == hOff && !(chord && r.chance(0.3f)))
        {
            for (int i = 2; i < 32; i += 4) if (r.chance(dens(c, chord ? 0.95f : 0.7f))) hit(l.s[i], 88 + r.uni() * 10);
            return;
        }
        const int n = r.range(1, 2 + (int)(3 * sync));                         // a short motif, repeated
        for (int k = 0; k < n; ++k)
        {
            int i = r.chance(0.35f + 0.5f * sync) ? 2 * r.pick(8) + 1 : 2 * r.pick(8);
            if ((kick[i] && r.chance(0.5f)) || same[i]) i = (i + 3) % 16;
            hit(l.s[i], 84 + r.uni() * 24, chord ? 2 : 1);
        }
        for (int i = 0; i < 16; ++i) if (r.chance(0.9f)) l.s[16 + i] = l.s[i];
    }

    // ---- VAR1 / VAR2 --------------------------------------------------------------------------------------------------
    static Line varLine(const Line& m, const Settings& c, int p, float amount, bool second, Rng& r)
    {
        Line l = m;
        const int t = c.type[p], cls = classOf(t);
        if (t == tPad || t == tBreak || t == tCrash || t == tRiser || t == tOff) return l;
        bool signature = false; for (const Cell& x : m.s) signature = signature || x.sig;
        const bool four = on(m.s[0]) && on(m.s[4]) && on(m.s[8]) && on(m.s[12]);
        const float role = cls == cLow ? 0.5f : cls == cBack ? 0.45f : cls == cHat ? 1.0f : cls == cPerc ? 1.3f : 0.7f;
        for (int bar = 0; bar < 2; ++bar) mutate(l, bar * 16, bar * 16 + 16, amount * role, c, cls, t == tKick && four, r);
        if (second && !signature && cls == cPerc && r.chance(0.6f))                          // the whole line turned round
        {
            const int k = 2 * r.range(1, 7); const Line o = l;
            for (int bar = 0; bar < 2; ++bar) for (int i = 0; i < 16; ++i) l.s[bar * 16 + i] = o.s[bar * 16 + (i + k) % 16];
        }
        if (second && t == tHatC && r.chance(0.6f))                            // busier or lighter hats
        {
            const bool more = r.chance(0.6f);
            for (int i = 0; i < 32; ++i) { if (more && !on(l.s[i]) && r.chance(0.5f)) hit(l.s[i], 52 + r.uni() * 18); if (!more && i % 2 && r.chance(0.7f)) l.s[i] = Cell(); }
        }
        if (second && !signature && cls == cTonal && r.chance(0.5f)) for (int i = 8; i < 16; ++i) { std::swap(l.s[i], l.s[i + 16]); }
        copyBar(l, 0, 2); copyBar(l, 1, 3);
        mutate(l, 48 + 8, 64, amount * role, c, cls, t == tKick && four, r);
        if (std::memcmp(l.s, m.s, sizeof l.s) == 0 && !empty(m) && t != tKick) // never the same thing twice
            for (int tries = 0; tries < 32; ++tries) { const int i = r.pick(32); if (i % 4 && !on(l.s[i])) { hit(l.s[i], 62 + r.uni() * 20); l.s[i + 32] = l.s[i]; break; } }
        return l;
    }

    // ---- BREAK1: the low end leaves -----------------------------------------------------------------------------------
    static Line breakLine(const Line& m, const Settings& c, int p, Rng& r)
    {
        Line l;
        const int t = c.type[p];
        float keep = 0;                                                        // chance that a hit of MAIN stays
        switch (classOf(t))
        {
            case cLow:   keep = t == tBassL || t == t808 ? 0.4f : 0.0f; break;
            case cBack:  keep = r.chance(0.45f) ? 0.0f : 0.5f; break;
            case cHat:   keep = t == tHatO || t == tRide ? 0.0f : 0.5f; break;
            case cPerc:  keep = 0.85f; break;
            case cTonal: keep = 1.0f; break;
            case cFx:    keep = 1.0f; break;
            default: break;
        }
        for (int i = 0; i < 16; ++i)                                           // the same choice in every bar: a groove, not holes
            if (r.chance(keep)) for (int bar = 0; bar < kBars; ++bar) { l.s[bar * 16 + i] = m.s[bar * 16 + i]; if (on(l.s[bar * 16 + i])) l.s[bar * 16 + i].vel = vel(l.s[bar * 16 + i].vel * 0.92f); }
        if (t == tKick) { hit(l.s[0], 104); }                                  // one kick, to land on
        return l;
    }

    // ---- BREAK2: the build-up, over the length that plays ----------------------------------------------------------------
    static Line buildLine(const Line& m, const Settings& c, int p, Rng& r)
    {
        Line l;
        const int t = c.type[p], cls = classOf(t), rank = rankOf(c, p);
        const int len = 16 * std::max(1, std::min(c.bars, kBars));
        const float enter = cls == cTonal || cls == cFx ? 0.0f : cls == cHat ? 0.25f + 0.25f * r.uni() : cls == cPerc ? 0.1f + 0.4f * r.uni() : 0.5f;
        for (int i = 0; i < kSteps; ++i)
        {
            const float x = (float)(i % len) / (float)len;                     // 0..1 along the build
            Cell& o = l.s[i];
            if (t == tRiser) { if (i % len == 0) hit(o, 96, len); continue; }
            if (t == tCrash) continue;
            if (t == tSnare && rank == 0)                                      // quarter notes, 8ths, 16ths, rolls
            {
                const int every = x < 0.5f ? 4 : x < 0.75f ? 2 : 1;
                if (i % every == 0) hit(o, 48 + 70 * x, 1, x >= 0.875f ? 2 : 1);
                continue;
            }
            if (t == tClap && rank == 0) { if (x >= 0.5f && i % 4 == 0) hit(o, 60 + 55 * x); continue; }
            if (t == tKick) { if (rank == 0 && x < 0.75f && i % 4 == 0) hit(o, 70 + 40 * x); continue; }
            if (cls == cLow) continue;
            if (x >= enter && x < (cls == cTonal || cls == cFx ? 2.0f : 0.94f)) { o = m.s[i]; if (on(o)) o.vel = vel(o.vel * (0.7f + 0.35f * x)); }
        }
        return l;
    }

    // ---- FILL1 / FILL2 -------------------------------------------------------------------------------------------------
    static Line fillLine(const Line& m, const Settings& c, int p, bool big, uint32_t shape, Rng& r)
    {
        Line l = m;
        const int t = c.type[p], cls = classOf(t), rank = rankOf(c, p);
        for (int bar = 0; bar < kBars; ++bar)
        {
            Rng all(shape + (uint32_t)bar * 977u + (big ? 131u : 0u));         // the same for every pad: they fill together
            const int start = big ? (all.chance(0.4f) ? 0 : 4 * all.range(1, 2)) : (all.chance(0.55f) ? 12 : 8);
            const int leader = all.pick(3);                                    // who rolls: snares, toms / percussion, kick
            const bool drop = leader != 2 && all.chance(0.35f);                           // the kick leaves during the fill
            const int o = bar * 16;
            for (int i = start; i < 16; ++i)
            {
                Cell& x = l.s[o + i];
                const float rise = (float)(i - start + 1) / (float)(16 - start);
                const bool last = i >= 14;
                switch (cls)
                {
                    case cBack:
                    {
                        if (rank > 0 && t != tGhost) { x = Cell(); break; }
                        const float pr = t == tSnare ? (leader == 0 ? 0.55f + 0.4f * rise : 0.25f) : t == tClap ? 0.18f : 0.3f;
                        x = Cell();
                        if (r.chance(pr) || (t == tSnare && i == 15 && leader == 0)) hit(x, 58 + 56 * rise, 1, big && last && leader == 0 ? r.range(2, 3) : 1);
                        break;
                    }
                    case cLow:
                        if (t == tKick) { if (drop && rank == 0) x = Cell(); else if (rank == 0 && leader == 2 && i % 4 && r.chance(big ? 0.45f : 0.3f)) hit(x, 100); }
                        else if (drop || r.chance(0.4f)) x = Cell();
                        break;
                    case cPerc:
                    {
                        const bool tom = t == tTom || t == tTomLo || t == tTomHi;
                        // toms run down: high at the start of the fill, low at its end
                        const float zone = t == tTomHi ? (rise < 0.45f ? 1.f : 0.1f) : t == tTomLo ? (rise > 0.6f ? 1.f : 0.1f) : t == tTom ? (rise > 0.3f && rise < 0.8f ? 1.f : 0.3f) : 0.55f;
                        x = Cell();
                        if (r.chance((leader == 1 ? 0.75f : tom ? 0.4f : 0.25f) * zone)) hit(x, 74 + 40 * rise, 1, big && last && leader == 1 && r.chance(0.5f) ? 2 : 1);
                        break;
                    }
                    case cHat:
                        if (t == tHatO) { x = Cell(); if (i == 14 && r.chance(0.5f)) hit(x, 104, 2); }
                        else if (drop || r.chance(0.3f)) x = Cell();
                        else if (big && on(x) && r.chance(0.2f)) x.rat = 2;
                        break;
                    case cTonal: if (t != tPad && r.chance(0.5f)) x = Cell(); break;
                    case cFx:    if (t == tFx || t == tVocal) { x = Cell(); if (i == start && r.chance(0.5f)) hit(x, 96, 4); } else if (t == tBreak) x = Cell(); break;
                    default: break;
                }
            }
            // A crash is for the bar after the fill; notes held from before the fill stop where it starts.
            if (t == tCrash) for (int i = 0; i < 16; ++i) l.s[o + i] = Cell();
            if (cls == cLow || t == tBreak) for (int i = 0; i < start; ++i) if (on(l.s[o + i]) && i + l.s[o + i].len > start) l.s[o + i].len = (uint8_t)(start - i);
        }
        return l;
    }
};

} // namespace bg
