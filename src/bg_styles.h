// bg_styles.h - MPCbeatGen: the instruments and the styles.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 transistor2441
//
// INSTRUMENTS. The first 19 are MPCtakt's GEN types in the same order (its "Keep" is "Off" here); the others are
// additions. The order is permanent: projects store the number.
//
// STYLES. One line per style: bpm and swing are the usual ones, then a pattern per main role. A pattern is 16 or 32
// steps; "a|b|c" gives alternatives, one is drawn at each generation. One character per step:
//     X  accent, always      x  hit, always
//     7 5 3 1  a hit with 70, 50, 30, 10 % of chance
//     g  soft ghost note, 60 % of chance
//     r  hit, always, played as a fast roll (2 to 4 repeats)
//     .  nothing
// The other roles (percussion, bass, chords ...) follow the numbers at the end of the line (see bg_engine.h).
// To add a style: append it at the END of its category block only if no project uses the plugin yet; otherwise append
// it at the very end of the table (projects store the style's number).
#pragma once

#include <cstdint>

namespace bg {

enum Type : uint8_t
{
    tOff = 0, tKick, tSnare, tClap, tHatC, tHatO, tRim, tTom, tPerc, tBassS, tBassL, tChord, tStab, tPad, tRiser, tFx,
    tCrash, tRide, tRumble,                                       // up to here: MPCtakt's GEN types
    tGhost, t808, tShaker, tTamb, tCowbell, tConga, tBongo, tClave, tTomLo, tTomHi, tClick, tVocal, tLead, tBreak,
    kNumTypes
};
inline const char* const kTypeNames[kNumTypes] = {
    "Off", "Kick", "Snare", "Clap", "HatC", "HatO", "Rim", "Tom", "Perc", "Bass Short", "Bass Long", "Chord", "Stab", "Pad",
    "Riser", "FX", "Crash", "Ride", "Rumble",
    "Ghost Snr", "808", "Shaker", "Tamb", "Cowbell", "Conga", "Bongo", "Clave", "Tom Low", "Tom High", "Click", "Vocal",
    "Lead", "Break Loop"};

// What a line does, whatever its sound: breaks and fills treat each class in its own way.
enum Class : uint8_t { cNone, cLow, cBack, cHat, cPerc, cTonal, cFx };
inline Class classOf(int t)
{
    switch (t)
    {
        case tKick: case tBassS: case tBassL: case tRumble: case t808: return cLow;
        case tSnare: case tClap: case tGhost: return cBack;
        case tHatC: case tHatO: case tRide: case tShaker: case tTamb: return cHat;
        case tRim: case tTom: case tPerc: case tCowbell: case tConga: case tBongo: case tClave: case tTomLo: case tTomHi: case tClick: return cPerc;
        case tChord: case tStab: case tPad: case tLead: return cTonal;
        case tRiser: case tFx: case tCrash: case tVocal: case tBreak: return cFx;
        default: return cNone;
    }
}

enum Bass : uint8_t { bOff8, bRoll, bKick, bSync, bLong, bDub };          // offbeat, rolling 16ths, with the kick, syncopated, held, dub
enum Chords : uint8_t { hSync, hOff, hHeld };                             // syncopated stabs, offbeat, held

struct Style
{
    const char* name;
    uint8_t cat;
    uint8_t bpm;                                  // the usual tempo (information only)
    uint8_t swing;                                // usual swing, 50 = straight
    const char *kick, *snare, *clap, *hat, *open;
    uint8_t perc;                                 // 0..100: how busy the percussion is
    uint8_t sync;                                 // 0..100: how syncopated stabs, basses and extra hits are
    uint8_t ghost;                                // 0..100: ghost notes around the snare
    Bass bass;
    Chords chords;
};

enum Cat : uint8_t { kTechno, kHouse, kTrance, kHard, kDnb, kBassUk, kElectro, kHipHop, kDubLatin, kDown, kNumCats };
inline const char* const kCatNames[kNumCats] = {"Techno", "House", "Trance", "Hard", "Drum & Bass", "UK Bass", "Electro", "Hip Hop",
                                                "Dub & Latin", "Downtempo"};

#define K44 "X...X...X...X..."
#define OFF8 "..x...x...x...x."
#define BACK "....X.......X..."
inline const Style kStyles[] = {
    // ---- Techno
    {"Peak Time",     kTechno, 134, 50, K44 "|X...X...X...X.3.|X...X...X..1X...", "............3...|................", BACK "|................|............X...", "x.x.x.x.x.x.x.x.|xx.xxx.xxx.xxx.x|..x...x...x...x.", OFF8, 50, 40, 10, bRoll, hSync},
    {"Deep Techno",   kTechno, 126, 52, K44 "|X...X...X...X...", "................|......3......3..", "....x.......x...|............x...", "..x...x...x...x.|x.5.x.5.x.5.x.5.", "..x.......x.....|......x.......x.", 45, 50, 15, bSync, hSync},
    {"Dub Techno",    kTechno, 122, 53, K44, "................|....5.......5...", "............x...|................", "..x.3.x...x.3.x.|5.x.5.x.5.x.5.x.", "......x.......x.|..x...x...x...x.", 35, 60, 10, bDub, hSync},
    {"Minimal",       kTechno, 128, 54, K44 "|X...X...X...X..1", "....3.......3...|................", "....x.......x...|............x..3", "..x..3x...x..3x.|.5x..5x..5x..5x.", "......x.........|..............x.", 60, 65, 20, bSync, hSync},
    {"Acid Techno",   kTechno, 138, 50, K44 "|X...X...X...X.5.", "................|....x.......x...", BACK "|....X.......X..3", "x.x.x.x.x.x.x.x.|xxx.xxx.xxx.xxx.", OFF8, 35, 45, 5, bRoll, hOff},
    {"Detroit",       kTechno, 130, 53, K44 "|X...X...X..5X...", "....x.......x...|............x..5", BACK, "x.xxx.xxx.xxx.xx|x.x5x.x5x.x5x.x5", OFF8 "|..x...x...x..5x.", 55, 60, 25, bSync, hSync},
    {"Hypnotic",      kTechno, 132, 50, K44, "................", "................|............x...", "xxxxxxxxxxxxxxxx|.xxx.xxx.xxx.xxx", "................|..x...x...x...x.", 70, 55, 5, bRoll, hSync},
    {"Raw Broken",    kTechno, 136, 50, "X..x..x...x.X...|X.....X..xX.....|X..X...X..X..5..", "....x..5....x...|....x.......x..5", BACK "|................", "x.x.x.x.x.x.x.x.|.x.x.x.x.x.x.x.x", "......x.......x.|..x.......x.....", 60, 70, 15, bKick, hSync},
    // ---- House
    {"Classic House", kHouse, 124, 54, K44 "|X...X...X...X..3", "....5.......5...|................", BACK, "x.x.x.x.x.x.x.x.|x5x.x5x.x5x.x5x.", OFF8, 45, 45, 15, bOff8, hSync},
    {"Deep House",    kHouse, 122, 56, K44 "|X...X...X.3.X...", "....x..g....x..g|............x...", "....x.......x...", "x.xgx.xgx.xgx.xg|..x...x...x...x.", OFF8 "|..x...x...x..5x.", 50, 55, 35, bSync, hSync},
    {"Tech House",    kHouse, 127, 54, K44 "|X...X...X...X.1.", "............5..3|.......3......5.", BACK, "x.x.x.x.x.x.x.x.|..x..5x...x..5x.", OFF8, 70, 60, 20, bSync, hSync},
    {"Afro House",    kHouse, 121, 55, K44 "|X...X..5X...X...", "................|...........5....", "............x...|....5.......5...", "x.xxx.xxx.xxx.xx|..xx..xx..xx..xx", "..x...x...x...x.|......x.......x.", 90, 70, 20, bSync, hSync},
    {"Jackin House",  kHouse, 125, 58, K44 "|X..3X...X.5.X...|X...X...X..xX...", "....x..g.g..x..g|....x..5....x.5.", BACK "|....X.......X.5.", "x.xxx.xxx.xxx.xx", OFF8, 60, 65, 40, bSync, hSync},
    {"Progressive",   kHouse, 124, 50, K44, "................|............x...", BACK "|............X...", "..x...x...x...x.|x.x.x.x.x.x.x.x.", OFF8, 45, 40, 10, bRoll, hHeld},
    {"Disco House",   kHouse, 122, 54, K44, "....X.......X...|....X..g....X..g", "....x.......x...", "x.xxx.xxx.xxx.xx|xxxxxxxxxxxxxxxx", OFF8, 55, 40, 30, bOff8, hOff},
    // ---- Trance
    {"Uplifting",     kTrance, 138, 50, K44, "................|....5.......5...", BACK, "x.x.x.x.x.x.x.x.|x.xxx.xxx.xxx.xx", OFF8, 30, 30, 5, bRoll, hHeld},
    {"Psytrance",     kTrance, 145, 50, K44, "................|............3.3.", "....x.......x...|................", "..x...x...x...x.|x.x.x.x.x.x.x.x.", OFF8, 45, 45, 5, bRoll, hSync},
    {"Goa",           kTrance, 142, 50, K44, "....3.......3...", BACK, "xxx.xxx.xxx.xxx.|x.x.x.x.x.x.x.x.", OFF8, 50, 50, 5, bRoll, hSync},
    {"Tech Trance",   kTrance, 140, 50, K44 "|X...X...X...X.3.", "............3..3|................", BACK, "x.x.x.x.x.x.x.x.|.xx..xx..xx..xx.", OFF8, 50, 50, 10, bRoll, hOff},
    {"Hard Trance",   kTrance, 144, 50, K44, "....x.......x...", BACK, "..x...x...x...x.|xxxxxxxxxxxxxxxx", OFF8, 25, 30, 5, bOff8, hOff},
    // ---- Hard
    {"Hard Techno",   kHard, 148, 50, K44 "|X...X...X...X.x.|X...X...X..xX...", "............x...|................", BACK "|................", "x.x.x.x.x.x.x.x.|xxxxxxxxxxxxxxxx", OFF8, 45, 45, 5, bRoll, hOff},
    {"Hardtek",       kHard, 175, 50, K44 "|X...X...X...X.x.|X...X.x.X...X...", "....x.......x...|............x.5.", BACK, "..x...x...x...x.|x.x.x.x.x.x.x.x.", OFF8, 40, 60, 10, bOff8, hOff},
    {"Tribe",         kHard, 180, 50, K44 "|X...X...X.x.X...|X.x.X...X.x.X...", "....x.......x..x|......x.......x.", "....x.......x...|................", "..x...x...x...x.", OFF8, 60, 70, 10, bOff8, hSync},
    {"Hardstyle",     kHard, 150, 50, K44 "|X...X...X...X..x", "................|............x.x.", BACK, "..x...x...x...x.", OFF8, 20, 30, 5, bOff8, hHeld},
    {"Gabber",        kHard, 180, 50, K44 "|X.x.X...X.x.X...|X...X...X.x.X.x.", "..x...x...x...x.|................", BACK "|................", "..x...x...x...x.|x.x.x.x.x.x.x.x.", OFF8, 15, 30, 0, bKick, hOff},
    {"Acidcore",      kHard, 165, 50, K44 "|X...X...X...X.x.", "....x.......x...", "................|....x.......x...", "x.x.x.x.x.x.x.x.|xxx.xxx.xxx.xxx.", OFF8, 30, 45, 5, bRoll, hOff},
    // ---- Drum & Bass
    {"Two-Step DnB",  kDnb, 174, 50, "X.........X.....|X.........X....3|X..5......X.....", "....X.......X...|....X..g.g..X..g", "................|....x.......x...", "x.x.x.x.x.x.x.x.|x.xxx.xxx.xxx.xx", "......x.........|..............x.", 40, 60, 45, bLong, hSync},
    {"Liquid",        kDnb, 173, 52, "X.........X.....|X.....5...X.....", "....X..g.g..X..g|....X....g..X...", "................", "xgxgxgxgxgxgxgxg|x.xxx.xxx.xxx.xx", "......x.......3.", 45, 55, 60, bLong, hHeld},
    {"Jungle",        kDnb, 165, 54, "X.x.......xx....|X.x.......x.....X.x.......x..x..|X..x......x..x..", "....X..x.x..X..x|....X..x.x....X.....X..x.x..X..5", "................", "x.x.x.x.x.x.x.x.|x.xxx.x.x.xxx.x.", "..........x.....|......x.........", 55, 80, 80, bDub, hOff},
    {"Neurofunk",     kDnb, 174, 50, "X.........X.....|X.....x...X..5..|X..x......x.....", "....X.......X...|....X.......X.g.", "................|....x.......x...", "x.x.x.x.x.x.x.x.|xx.xxx.xxx.xxx.x", "......x.........|................", 50, 75, 35, bSync, hSync},
    {"Halftime",      kDnb, 170, 50, "X.....x.........|X..x......x.....|X.....x...5.....", "........X.......|........X......g", "................|........x.......", "x.x.x.x.x.x.x.x.|x..x..x.x..x..x.", "......x.........|..............x.", 45, 75, 35, bLong, hSync},
    {"Breakbeat",     kDnb, 132, 53, "X.x.......x.....|X.....x...x.....|X..x......xx....", "....X..g.g..X...|....X.......X..x", "................|....x.......x...", "x.x.x.x.x.x.x.x.|x.xxx.xxx.xxx.xx", "......x.......x.|..............x.", 45, 65, 55, bSync, hSync},
    {"Big Beat",      kDnb, 118, 54, "X.x....x..x.....|X..x..x...x.....", "....X.......X...|....X..x....X...", "....x.......x...", "x.x.x.x.x.x.x.x.", "......x.......x.", 35, 55, 40, bKick, hSync},
    // ---- UK Bass
    {"2-Step Garage", kBassUk, 132, 62, "X.........x.....|X.....5...x..5..|X..5......x.....", "....X.......X...|....X..g....X..g", "....x.......x...", "x.xx..xxx.xx..xx|..x..xx...x..xx.", "......x.......x.|..x.......x.....", 55, 80, 50, bSync, hSync},
    {"4x4 Garage",    kBassUk, 132, 60, K44, "....x.......x...|....x..g....x.g.", BACK, "x.xxx.xxx.xxx.xx|..xx..xx..xx..xx", OFF8, 50, 70, 35, bSync, hOff},
    {"Dubstep",       kBassUk, 140, 54, "X.....x.........|X.........x.....|X..x......x.....", "........X.......", "........x.......", "x..x..x...x..x..|x.x5x.x5x.x5x.x5", "..............x.|......x.........", 40, 70, 30, bLong, hOff},
    {"Future Garage", kBassUk, 134, 62, "X.........x.....|X......5..x.....", "....x.......x..g|....X.......X...", "....g.......x...", "x.xg..xgx.xg..xg|..x..gx...x..gx.", "......x.........", 60, 80, 55, bLong, hHeld},
    {"Grime",         kBassUk, 140, 50, "X.....x...x.....|X..x..x.........|X.....x.....x...", "........X.......|....x.......X...", "........X.......", "x.x.x.x.x.x.x.x.|x...x.x.x...x.x.", "......x.........", 35, 75, 20, bSync, hSync},
    {"Footwork",      kBassUk, 160, 52, "X..x..x.X..x..x.|X..x..x...x..x..|X.....x.X..x..x.", "............X...|....x.......X..x", "....x.......x...|............x...", "..x...x...x...x.|x.x.x.x.x.x.x.x.", "..x.......x.....", 65, 90, 30, bSync, hSync},
    // ---- Electro
    {"Electro",       kElectro, 128, 50, "X.....x...x.....|X..x..x...x..x..|X.........x..x..", "....X.......X...", "....x.......x...|....x.......x.5.", "x.x.x.x.x.x.x.x.|xxxxxxxxxxxxxxxx", "......x.......x.|..............x.", 50, 70, 15, bSync, hSync},
    {"Electroclash",  kElectro, 126, 50, K44 "|X...X..xX...X...", "....X.......X...", "....x.......x...", "xxxxxxxxxxxxxxxx|x.x.x.x.x.x.x.x.", OFF8, 30, 40, 10, bRoll, hOff},
    {"EBM",           kElectro, 122, 50, K44, "....X.......X...", "................|....x.......x...", "x.x.x.x.x.x.x.x.|xxxxxxxxxxxxxxxx", "..............x.|..x...x...x...x.", 35, 40, 5, bRoll, hOff},
    {"Industrial",    kElectro, 130, 50, K44 "|X...X...X..xX.x.|X..X..X.X...X...", "....X.......X...|....X.......X..x", "................|....x.......x...", "x.x.x.x.x.x.x.x.|x.xxx.x.x.xxx.x.", "......x.......x.", 55, 55, 10, bRoll, hSync},
    {"Synthwave",     kElectro, 106, 50, K44 "|X.......X.x.....", "....X.......X...", "....5.......5...", "x.x.x.x.x.x.x.x.|xxxxxxxxxxxxxxxx", "..............x.", 20, 30, 5, bRoll, hHeld},
    {"IDM",           kElectro, 120, 50, "X..x...5..x.3...|X....x..5.x...3.|X.3...x...5x....", "....X..3..3.X.3.|....x.....x..5.r", "................|............3...", "x.x3xrx.x3x.x.r3|x..xx.x.r.xx.x.x", "......3.......x.", 70, 95, 55, bSync, hSync},
    // ---- Hip Hop
    {"Boom Bap",      kHipHop, 90, 60, "X.x.......x.....|X......x..x.....|X..5......xx....", "....X.......X...|....X..g....X..g", "................|....x.......x...", "x.x.x.x.x.x.x.x.|x.x.x.xgx.x.x.xg", "..............3.|................", 30, 55, 40, bKick, hSync},
    {"Lo-Fi",         kHipHop, 80, 62, "X......5..x.....|X.x.......x..3..", "....x.......x...|....x..g....x..g", "................", "x.x.x.x.x.x.x.x.|x.5.x.5.x.5.x.5.", "................|..............3.", 25, 50, 40, bKick, hHeld},
    {"Trap",          kHipHop, 142, 50, "X.....x...x.....|X.........x..x..|X..x......x.....", "........X.......", "........X.......", "x.x.x.r.x.x.x.x.|x.x.x.x.x.r.x.x.|x.xrx.x.x.x.xrx.", "......3.........|................", 30, 70, 15, bLong, hSync},
    {"Drill",         kHipHop, 142, 50, "X.....x.........|X.........x..x..|X......x..x.....", "......X.......X.......X.....X...|........X......5", "................|........x.......", "x..x..x.x..x..x.|x..x..xrx..x..x.", "................|..............3.", 35, 85, 25, bLong, hSync},
    {"Phonk",         kHipHop, 135, 50, "X.....x...x.....|X..x..x...x..x..", "....X.......X...|........X.......", "....X.......X...", "x.x.x.x.x.x.x.x.|xxxxxxxxxxxxxxxx", "......x.........", 55, 65, 10, bLong, hSync},
    // ---- Dub & Latin
    {"Dub",           kDubLatin, 75, 54, "........X.......|X...X...X...X...", "........x.......|........x..g..g.", "................", "x.x.x.x.x.x.x.x.|..x...x...x...x.", "......x.......3.|..............x.", 45, 60, 25, bDub, hOff},
    {"Dancehall",     kDubLatin, 98, 50, "X..x..x.X..x..x.|X.....x.X.....x.", "...x..x....x..x.|......X.......X.", "................|...x..x....x..x.", "x.x.x.x.x.x.x.x.", "..............x.", 50, 70, 15, bKick, hOff},
    {"Reggaeton",     kDubLatin, 94, 50, K44, "...X..X....X..X.", "...x..x....x..x.|................", "x.x.x.x.x.x.x.x.", "..............3.", 50, 55, 10, bKick, hSync},
    {"Baile Funk",    kDubLatin, 130, 50, "X..x....x..x....|X..x..x...x..x..", "......x...x.....|...x..x...x...x.", "...X..X....X..X.", "x.x.x.x.x.x.x.x.|................", "................", 70, 80, 15, bKick, hSync},
    {"Amapiano",      kDubLatin, 112, 56, K44 "|X...X...X...5...", "................|...3......3..3..", "............x...|....3.......x...", "..x...x...x...x.|x.xxx.xxx.xxx.xx", "......x.......x.", 85, 85, 20, bLong, hSync},
    // ---- Downtempo
    {"Trip Hop",      kDown, 88, 58, "X.x.......x.....|X......x..x.....", "....X.......X...|....X..g.g..X...", "................", "x.x.x.x.x.x.x.x.|x.xgx.xgx.xgx.xg", "......3.........|..............x.", 30, 50, 45, bLong, hHeld},
    {"Chillout",      kDown, 100, 54, "X.......x.......|X.....x...x.....", "....x.......x...", "................|....5.......5...", "x.x.x.x.x.x.x.x.|..x...x...x...x.", "......3.........", 40, 45, 25, bLong, hHeld},
    {"Ambient",       kDown, 90, 50, "X...............|X.........3.....", "............3...|................", "................", "....3.....3...3.|..3...3...3...3.", "................", 25, 60, 10, bLong, hHeld},
    {"Slow Tribal",   kDown, 105, 54, "X...X...X...X...|X.....x.X.....x.", "............3...", "....5.......x...", "..x...x...x...x.", "......x.......x.", 95, 75, 20, bSync, hHeld},
};
#undef K44
#undef OFF8
#undef BACK
constexpr int kNumStyles = (int)(sizeof kStyles / sizeof kStyles[0]);

// GIMMICKS: the lines that make a style recognisable outside the kick, snare and hats (skank, dembow, log drum, KBBB,
// organ stabs ...). "Type=pattern|pattern;Type=pattern", same characters as above. Their X and x are SIGNATURE hits:
// neither Random nor the variations remove or move them (only breaks and fills do).
struct Gimmick { const char* style; const char* lines; };
inline const Gimmick kGimmicks[] = {
    {"Peak Time",     "Bass Short=.xxx.xxx.xxx.xxx|..xx..xx..xx..xx;Ride=..x...x...x...x.;Stab=...x..x...x..3..|......x..x......"},
    {"Deep Techno",   "Stab=...x......x.....|......x.......5.;Bass Short=..x..x....x..x..|...x..x....x..3."},
    {"Dub Techno",    "Stab=...X..x.........|..X..x..........|......X..x......;Chord=..X...........................5.|...X......x....."},
    {"Minimal",       "Rim=...x..x....x..x.|......x..x....5.;Perc=.x....x..x....3.|...x.....x..x..."},
    {"Acid Techno",   "Bass Short=x.xxx.xxx.xx.xxx|xx.xx.xxx.xx.x.x|x.x.xx.xx.x.xx.x"},
    {"Detroit",       "Stab=x..x..x...x..x..|..x..x..x..x..x.;Chord=x..x..x.........|..x..x..x......."},
    {"Hypnotic",      "Perc=..x..x..x..x..x.|x..x..x..x..x..x..x..x..x..x..x.;Bass Short=.x.x.x.x.x.x.x.x|.xxx.xxx.xxx.xxx"},
    {"Classic House", "Chord=x..x..x...x..x..|x..x...x..x..x..;Stab=..x..x....x..x..;Bass Short=..x...x...x..xx.|..x..xx...x...x."},
    {"Deep House",    "Chord=..x..x....x..x..|...x..x.........;Stab=..x..x..........|......x..x......;Bass Long=X..x..x...x.....|X......x..x..x.."},
    {"Tech House",    "Bass Short=..xx..x...xx..x.|..x..xx...x..x.x;Perc=..x..x..x..x..x.|...x..x....x.xx."},
    {"Afro House",    "Conga=x..x..xx..x.x.x.|..xx..x.x.xx..x.;Perc=x..x..xx..x.x.x.|..xx..x.x.xx..x.;Rim=x..x...x..x.x...|x..x..x...x.x..."},
    {"Jackin House",  "Bass Short=x..x..x..x.x..x.|..xx..x..xx..x.x;Stab=..x..x..x..x..x."},
    {"Progressive",   "Bass Short=..xx..xx..xx..xx|.xxx.xxx.xxx.xxx"},
    {"Disco House",   "Bass Short=x.x.x.x.x.x.x.x.|x.xxx.x.x.xxx.x.;Tamb=....x.......x..."},
    {"Uplifting",     "Bass Short=..x...x...x...x.|.xxx.xxx.xxx.xxx;Stab=x..x..x..x..x.x."},
    {"Psytrance",     "Bass Short=.xxx.xxx.xxx.xxx;Bass Long=..............x."},
    {"Goa",           "Bass Short=.xxx.xxx.xxx.xxx|..xx..xx..xx..xx;Stab=x.xx.xx.x.xx.xx."},
    {"Tech Trance",   "Bass Short=.xxx.xxx.xxx.xxx|..x...x...x...x."},
    {"Hard Trance",   "Bass Short=..x...x...x...x.;Stab=x..x..x..x..x..."},
    {"Hard Techno",   "Bass Short=.xxx.xxx.xxx.xxx|..xx..xx..xx..xx"},
    {"Hardtek",       "Bass Short=..x...x...x...x.|..x...x...x..xx.;Stab=..x..x..x..x..x.|......x..x....x."},
    {"Tribe",         "Bass Short=..x...x...x...x.;Perc=x..x..x.x..x..x.|..x.xx.x..x.xx.x"},
    {"Hardstyle",     "Bass Short=..X...X...X...X.;Stab=x...x..x..x..x.."},
    {"Gabber",        "Stab=x..x..x.x..x..x.|x.x...x.x.x...x."},
    {"Acidcore",      "Bass Short=xxx.xxx.xxx.xx.x|x.xxx.xxx.xxx.xx"},
    {"Two-Step DnB",  "Bass Long=X.........x.....X.....x...x.....|X.........x.....;Ride=..x...x...x...x."},
    {"Liquid",        "Bass Long=X.........x.....|X.....x...x.....;Rim=...x..x....x..x."},
    {"Jungle",        "Bass Long=X.......x..x....|X..x............X.....x........."},
    {"Neurofunk",     "Bass Short=x..x..x...x..xx.|x..xx.....x..x..;Bass Long=X.....x...x....."},
    {"Halftime",      "Bass Long=X.....x........x|X..x............"},
    {"2-Step Garage", "Bass Short=x..x......x..x..|..xx..x....x..x.;Stab=..x..x.....x..x.|...x..x...x..x..;Rim=...x..x..x....x."},
    {"4x4 Garage",    "Stab=..x..x..x..x..x.|..x...x..xx...x.;Bass Short=..x..xx...x..x.x"},
    {"Dubstep",       "Bass Long=X.....x..x..x...|X..x..x....."
                      "....;Stab=....x.......x..."},
    {"Future Garage", "Rim=...x..x....x..x.;Bass Long=X.........x....."},
    {"Grime",         "Stab=x..x..x...x.x...|x..x..x.x..x..x.;Bass Short=x..x..x...x....."},
    {"Footwork",      "Tom=x..x..x..x..x.x.;Perc=x..x..x..x..x.x.;808=X..x..x.X..x..x.;Bass Short=x..x..x.x..x..x."},
    {"Electro",       "Bass Short=x..x..x.x..x..x.|x.x..x.xx..x..x.;Cowbell=x..x..x...x.x...|x.x.xx.x.x.x....;Perc=..x..x..x..x..x."},
    {"Electroclash",  "Bass Short=x.xxx.xxx.xxx.xx|..x...x...x...x."},
    {"EBM",           "Bass Short=xxxxxxxxxxxxxxxx|x.xxx.xxx.xxx.xx|xxx.xxx.xxx.xxx."},
    {"Synthwave",     "Bass Short=x.x.x.x.x.x.x.x.|xxxxxxxxxxxxxxxx;Tom=..............xx"},
    {"Boom Bap",      "Bass Short=x.x.......x..x..|x......x..x....."},
    {"Trap",          "808=X.....x...x.....|X.........x..x..;Bass Long=X.....x...x.....|X.........x..x..;Perc=..........x..x.."},
    {"Drill",         "808=X.....x....x..x.|X......x..x.....;Bass Long=X.....x....x..x.|X......x..x.....;Perc=..x..x..x..x..x.;Rim=...x..x....x..x."},
    {"Phonk",         "Cowbell=x..x..x.x.x..x..|x.xx.x.x..x.x...;Perc=x..x..x.x.x..x..|x.xx.x.x..x.x...;808=X..x..x...x....."},
    {"Dub",           "Stab=....X.......X...|....X.x.....X.x.;Chord=....X.......X...;Rim=........X.......|........X..x..x.;Bass Long=X..x..x.....x.x.|......x.x...x.x."},
    {"Dancehall",     "Bass Long=X..x..x.........|X.....x.x.....x.;Stab=...x..x....x..x.;Rim=...x..x....x..x."},
    {"Reggaeton",     "Bass Long=X..x..x.X..x..x.|X.....x.X.....x.;Perc=...x..x....x..x.;Rim=...x..x....x..x.;Stab=..x...x...x...x."},
    {"Baile Funk",    "Conga=x..x..x.x.x.x.x.|x..xx..x..xx..x.;Perc=x..x..x.x.x.x.x.|x..xx..x..xx..x.;Tom=x..x..x....x..x."},
    {"Amapiano",      "Bass Long=...x..x..x.x..x.|......x..x..x.xx...x..x.....x.x.;Bass Short=...x..x..x.x..x.|..x..x....xx..x.;Shaker=x.xxx.xxx.xxx.xx;Rim=...x..x....x..x."},
    {"Slow Tribal",   "Perc=x..xx.x.x..xx.x.|x..x..x.x..xx...;Conga=x..xx.x.x..xx.x."},
};

inline int firstStyleOf(int cat)
{
    for (int i = 0; i < kNumStyles; ++i) if (kStyles[i].cat == cat) return i;
    return 0;
}

// Pads 1..16 as MPCtakt's generated kits lay them out: 1-2 kick, 3-4 snare, 5-6 bass, 7 open hat, 8 closed hat, then a
// mix for the style's category. So a MPCtakt kit made with GEN plays the right sounds without any setting.
inline int kitType(int cat, int pad)
{
    static const uint8_t head[8] = {tKick, tKick, tSnare, tSnare, tBassS, tBassL, tHatO, tHatC};
    static const uint8_t mix[kNumCats][8] = {
        {tClap, tRumble, tPerc, tHatC, tStab, tRide, tFx, tRiser},        // Techno
        {tClap, tRim, tPerc, tChord, tStab, tRide, tCrash, tFx},          // House
        {tClap, tRide, tCrash, tChord, tPad, tRiser, tFx, tStab},         // Trance
        {tRumble, tClap, tPerc, tStab, tFx, tFx, tRiser, tCrash},         // Hard (MPCtakt: Hardtek)
        {tRim, tPerc, tRide, tCrash, tStab, tPad, tFx, tRiser},           // Drum & Bass
        {tRim, tPerc, tRide, tCrash, tStab, tPad, tFx, tRiser},           // UK Bass
        {tClap, tRim, tPerc, tTom, tStab, tFx, tFx, tCrash},              // Electro
        {tClap, tRim, tPerc, tChord, tStab, tFx, tCrash, tPerc},          // Hip Hop
        {tRim, tPerc, tChord, tStab, tFx, tFx, tPad, tRumble},            // Dub & Latin (MPCtakt: Dub)
        {tPerc, tPerc, tChord, tPad, tPad, tRiser, tFx, tRide},           // Downtempo (MPCtakt: Ambient)
    };
    if (pad < 8) return head[pad];
    return mix[cat < 0 || cat >= kNumCats ? 0 : cat][pad - 8];
}

} // namespace bg
