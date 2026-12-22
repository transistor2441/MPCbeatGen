// MPCbeatGen - rhythm generator for the MPC, made for MPCtakt. An insert effect: the audio goes through untouched.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 transistor2441
//
//   GEN button ──► service thread: bg_engine.h writes a new bank (7 sections x 16 pads x 4 bars) ──► published
//   audio block ─► process(): host position ─► section (Section, Change At, Auto Fill) ─► steps due ─► bg_midiout.h ─► ALSA port
//
// Threads: the audio thread reads the published bank and never waits; the service thread generates, exports .mid files
// and updates the screen; the MIDI thread (bg_midiout.h) sends the notes at their time.
//
// Parameter ids and order are permanent once a project uses the plugin: add new ones at the end.

#include "mpc_plugin.h"

#include "bg_engine.h"
#include "bg_midiout.h"

#include <mutex>
#if defined(_WIN32)
  #include <direct.h>
#else
  #include <dirent.h>
  #include <sys/stat.h>
#endif

using namespace bg;

namespace {

enum P
{
    pFormat = 0,                                                  // the host nudges parameter 0 at every load: it does nothing
    pCategory, pStyle, pDensity, pRandom, pVariation, pBars,
    pSwing, pHumVel, pHumTime, pLevel,
    pSection, pChangeAt, pAutoFill, pFillType,
    pPlay, pAdvance, pExpSwing, pMap,
    pGenerate, pUndo, pExport, pApplyMap, pKit, pCatPrev, pCatNext, pStylePrev, pStyleNext, pAllChange, pAllKeep,   // push buttons
    pViewBar,
    pInst,                                                        // 16 each
    pKeepPad = pInst + kPads,
    pKeepSec = pKeepPad + kPads,                                  // 7
    pNote = pKeepSec + kSections,
    pChan = pNote + kPads,
    pPlaying = pChan + kPads, pStep, pPort, pMessage, pGrid,      // display only
    kNumParams = pGrid + 64
};
constexpr int kFirstButton = pGenerate, kNumButtons = pAllKeep - pGenerate + 1;
constexpr int kSwingStyle = 49;                                   // "Style": the usual swing of the style
constexpr int kFillEvery[] = {0, 2, 4, 8, 16};

// General MIDI drum notes, for the "GM Drums" map
int gmNote(int t)
{
    static const uint8_t n[kNumTypes] = {36, 36, 38, 39, 42, 46, 37, 45, 63, 48, 47, 60, 62, 64, 57, 55, 49, 51, 35,
                                         40, 35, 70, 54, 56, 64, 60, 75, 41, 50, 76, 58, 65, 52};
    return n[t < 0 || t >= kNumTypes ? 0 : t];
}
bool held(int t)                                                  // sounds that last: their notes keep their length
{
    const int c = classOf(t);
    return c == cTonal || c == cFx || (c == cLow && t != tKick);
}
std::string two(const char* s, int k) { char b[32]; std::snprintf(b, sizeof b, "%s %02d", s, k); return b; }
std::string idOf(const char* s, int k) { char b[32]; std::snprintf(b, sizeof b, "%s%02d", s, k); return b; }

} // namespace

class MPCbeatGen : public mpc::Plugin
{
public:
    MPCbeatGen() : mpc::Plugin(makeInfo())
    {
        auto hidden = [this](mpc::Param p) { p.automatable = false; addParam(p); };
        std::vector<std::string> cats(kCatNames, kCatNames + kNumCats), styles, types(kTypeNames, kTypeNames + kNumTypes), secs(kSectionNames, kSectionNames + kSections);
        for (const Style& s : kStyles) styles.push_back(s.name);

        hidden(mpc::intParam("fmt", "Format", 1, 9, 1));
        addParam(mpc::choiceParam("cat", "Category", cats, 0));
        addParam(mpc::choiceParam("style", "Style", styles, 0));
        addParam(mpc::floatParam("density", "Density", -100, 100, 0, "", 0));
        addParam(mpc::floatParam("random", "Random", 0, 100, 25, "", 0));
        addParam(mpc::floatParam("vary", "Variation", 0, 100, 50, "", 0));
        addParam(mpc::choiceParam("bars", "Bars", {"1", "2", "4"}, 1));
        addParam(mpc::intParam("swing", "Swing", kSwingStyle, 75, kSwingStyle));
        addParam(mpc::floatParam("humvel", "Hum Vel", 0, 100, 15, "", 0));
        addParam(mpc::floatParam("humtime", "Hum Time", 0, 20, 0, "", 0));
        addParam(mpc::floatParam("level", "Vel Level", 20, 150, 100, "", 0));
        addParam(mpc::choiceParam("section", "Section", secs, 0));
        addParam(mpc::choiceParam("change", "Change At", {"Now", "Beat", "Bar"}, 2));
        addParam(mpc::choiceParam("autofill", "Auto Fill", {"Off", "2 bars", "4 bars", "8 bars", "16 bars"}, 0));
        addParam(mpc::choiceParam("filltype", "Fill Type", {"FILL1", "FILL2", "Both"}, 0));
        addParam(mpc::boolParam("play", "MIDI Play", true));
        addParam(mpc::floatParam("advance", "Advance", 0, 30, 0, "", 0));
        addParam(mpc::choiceParam("expswing", "Export As", {"Grid", "Swing"}, 0));
        addParam(mpc::choiceParam("map", "Note Map", {"MPCtakt", "GM Drums", "From C1", "Channels"}, 0));
        static const char* const buttons[kNumButtons][2] = {{"gen", "Generate"}, {"undo", "Undo"}, {"export", "Export MIDI"}, {"applymap", "Apply Map"}, {"kit", "Style Kit"},
            {"catprev", "Cat Prev"}, {"catnext", "Cat Next"}, {"styprev", "Style Prev"}, {"stynext", "Style Next"}, {"allchg", "All Change"}, {"allkeep", "All Keep"}};
        for (auto& b : buttons) hidden(mpc::boolParam(b[0], b[1], false));
        hidden(mpc::choiceParam("viewbar", "View Bar", {"Bar 1", "Bar 2", "Bar 3", "Bar 4"}, 0));
        for (int k = 0; k < kPads; ++k) addParam(mpc::choiceParam(idOf("inst", k + 1).c_str(), two("Inst", k + 1).c_str(), types, kitType(0, k)));
        for (int k = 0; k < kPads; ++k) hidden(mpc::choiceParam(idOf("keep", k + 1).c_str(), two("Keep", k + 1).c_str(), {"Change", "Keep"}, 0));
        for (int k = 0; k < kSections; ++k) hidden(mpc::choiceParam(idOf("keepsec", k + 1).c_str(), (std::string("Keep ") + kSectionNames[k]).c_str(), {"Change", "Keep"}, 0));
        for (int k = 0; k < kPads; ++k) hidden(mpc::intParam(idOf("note", k + 1).c_str(), two("Note", k + 1).c_str(), 0, 127, k));
        for (int k = 0; k < kPads; ++k) hidden(mpc::intParam(idOf("chan", k + 1).c_str(), two("Channel", k + 1).c_str(), 1, 16, 1));
        hidden(mpc::intParam("playing", "Playing", 0, kSections, kSections));
        hidden(mpc::intParam("step", "Step", 0, 16, 16));
        hidden(mpc::intParam("port", "Port", 0, 2, 0));
        hidden(mpc::intParam("message", "Message", 0, 999, 0));
        banks_.resize(16);
        Engine::generate(banks_[0], settings(true), 20261222u);  // a first beat, so that a new instance plays at once
        for (int k = 0; k < 64; ++k) hidden(mpc::intParam(idOf("grid", k).c_str(), two("Grid", k).c_str(), 0, 80, gridCell(banks_[0], 0, 0, k)));
        lastCat_ = getInt(pCategory); lastStyle_ = getInt(pStyle);
        genStyle_.store(banks_[0].style);
        midi_.start();
        running_.store(true);
        service_ = std::thread([this] { serviceMain(); });
    }
    ~MPCbeatGen() override
    {
        running_.store(false);
        service_.join();
        midi_.stop();
    }

    // ---- audio thread ------------------------------------------------------------------------------------------------
    void reset() override { run_ = false; clock_ = 0; }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        alive_.store(true, std::memory_order_relaxed);
        for (int c = 0; c < ctx.numOutputs; ++c)                 // the sound goes through as it came
            if (c < ctx.numInputs && ctx.inputs[c] && ctx.outputs[c] && ctx.inputs[c] != ctx.outputs[c]) std::memcpy(ctx.outputs[c], ctx.inputs[c], sizeof(float) * (size_t)n);

        const mpc::Transport& t = ctx.transport;
        const double bpm = t.tempoValid && t.bpm > 1.0 ? t.bpm : 120.0;
        bpm_.store((float)bpm, std::memory_order_relaxed);

        // When this block started: the calls arrive unevenly, so the measured time is smoothed.
        const int64_t now = nowNs();
        if (clock_ == 0 || std::llabs(now - clock_) > 15000000) clock_ = now; else clock_ += (now - clock_) / 16;
        const int64_t blockNs = clock_;
        clock_ += (int64_t)(n * 1e9 / ctx.sampleRate);

        if (!t.valid || !t.playing || !t.ppqValid || !getBool(pPlay))
        {
            if (run_) { midi_.panic(); run_ = false; }
            showSection_.store(kSections, std::memory_order_relaxed); showStep_.store(-1, std::memory_order_relaxed);
            return;
        }

        const Bank& bank = banks_[(size_t)current_.load(std::memory_order_acquire)];
        const double perSample = bpm / 60.0 / ctx.sampleRate;    // quarter notes
        const double advance = get(pAdvance) * 0.001 * ctx.sampleRate;
        const double pos = t.ppqPos, block = n * perSample;
        const double loop = t.cycling && t.cycleEndPpq > t.cycleStartPpq ? t.cycleEndPpq - t.cycleStartPpq : 0.0;

        if (!run_) { next_ = pos - 0.002; lastK_ = kNever; run_ = true; }
        else if (std::fabs(pos - expect_) > 0.01)
        {
            if (loop > 0 && std::fabs(expect_ - pos - loop) < 2 * block + 0.02)   // the loop came round: the notes sent ahead count
            {
                next_ -= loop;
                if (lastK_ != kNever) lastK_ -= (int)std::lround(loop * 4);
            }
            else { midi_.panic(); next_ = pos - 0.002; lastK_ = kNever; }         // the user moved
        }
        const double end = pos + block + advance * perSample;
        const int swingSet = getInt(pSwing);
        const double swing = (swingSet == kSwingStyle ? kStyles[std::min<int>(bank.style, kNumStyles - 1)].swing : swingSet) * 0.01 * 0.5 - 0.25;
        const int bars = 1 << getInt(pBars);

        for (int k = (int)std::floor(next_ * 4) - 1; k * 0.25 < end; ++k)
        {
            int song = k;
            if (loop > 0 && pos < t.cycleEndPpq && k * 0.25 >= t.cycleEndPpq - 1e-6) song -= (int)std::lround(loop * 4);
            if (song < 0) continue;
            const double at = k * 0.25 + (song & 1 ? swing : 0.0);
            if (at + 0.25 < next_) continue;
            const Played w = sectionAt(k, song);
            const int step = w.fillBar >= 0 ? w.fillBar * 16 + song % 16 : song % (16 * bars);
            for (int p = 0; p < kPads; ++p)
            {
                const Cell c = bank.l[w.section][p].s[step];
                if (!c.vel || getInt(pInst + p) == tOff) continue;
                for (int j = 0; j < c.rat; ++j)
                {
                    const double hit = at + j * 0.25 / c.rat;
                    if (hit < next_ || hit >= end) continue;
                    double wait = std::max(0.0, (hit - pos) / perSample - advance);
                    const float humT = get(pHumTime);
                    if (humT > 0) wait += rnd() * humT * 0.001 * ctx.sampleRate;
                    const float vel = c.vel * get(pLevel) * 0.01f * (1.0f + (rnd() - 0.5f) * get(pHumVel) * 0.008f) * (1.0f - 0.12f * (float)j);
                    const double len = held(getInt(pInst + p)) && c.rat == 1 ? c.len * 0.25 * 0.95 : 0.125 / c.rat;
                    const int v = mpc::clamp((int)std::lround(vel), 1, 127);
                    midi_.play(blockNs + (int64_t)(wait * 1e9 / ctx.sampleRate) + 1000000, (int64_t)(len / perSample * 1e9 / ctx.sampleRate), getInt(pChan + p) - 1, getInt(pNote + p), v);
#ifdef BG_TEST
                    if (hook) hook(clockSamples + (int64_t)std::llround(wait), k, w.section, p, v);
#endif
                }
            }
        }
        next_ = end;
        expect_ = pos + block;
#ifdef BG_TEST
        clockSamples += n;
#endif
        const int here = (int)std::floor(pos * 4 + 1e-6);
        showSection_.store(memo_[(size_t)(here & 7)].section, std::memory_order_relaxed);
        showStep_.store(here < 0 ? -1 : here, std::memory_order_relaxed);
    }

    // ---- any thread
    void parameterChanged(int index, float plain) override
    {
        if (index < kFirstButton || index >= kFirstButton + kNumButtons) return;
        const int b = index - kFirstButton;
        const bool down = plain >= 0.5f;
        if (down && !wasDown_[b].exchange(true)) presses_[b].fetch_add(1, std::memory_order_release);
        if (!down) wasDown_[b].store(false);
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        const int v = (int)std::lround(plain);
        if (index == pSwing) { out = v == kSwingStyle ? "Style " + std::to_string(kStyles[std::min(genStyle_.load(), kNumStyles - 1)].swing) + " %" : std::to_string(v) + " %"; return true; }
        if (index >= pNote && index < pNote + kPads)
        {
            static const char* const n[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            out = std::to_string(v) + "  " + n[v % 12] + std::to_string(v / 12 - 2);              // the MPC's names: note 0 = C-2
            return true;
        }
        if (index >= pChan && index < pChan + kPads) { out = "Ch " + std::to_string(v); return true; }
        if (index == pPort)
        {
            const int c = midi_.client();
            out = c == MidiOut::kOpening ? "Port: opening" : c < 0 ? "No MIDI port" : "Port OK  " + std::to_string(c) + ":" + std::to_string(midi_.port());
            return true;
        }
        if (index == pMessage) { std::lock_guard<std::mutex> g(lock_); out = message_; return true; }
        if (index == pPlaying) { out = v >= kSections ? "Stopped" : kSectionNames[v]; return true; }
        if (index == pDensity || index == pRandom || index == pVariation || index == pHumVel || index == pLevel) { out = std::to_string(v) + " %"; return true; }
        if (index == pHumTime || index == pAdvance) { out = std::to_string(v) + " ms"; return true; }
        return false;
    }

    // ---- the patterns in the project: only the hits
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        std::lock_guard<std::mutex> g(lock_);
        const Bank& b = banks_[(size_t)current_.load()];
        out = {'B', 'G', '0', '1', b.style};
        for (int i = 0; i < 4; ++i) out.push_back((uint8_t)(b.shape >> (8 * i)));
        for (const auto& sec : b.l)
            for (const Line& l : sec)
            {
                const size_t at = out.size(); out.push_back(0);
                for (int i = 0; i < kSteps; ++i)
                    if (l.s[i].vel) { ++out[at]; out.push_back((uint8_t)i); out.push_back(l.s[i].vel); out.push_back((uint8_t)(l.s[i].rat | (l.s[i].sig << 4))); out.push_back(l.s[i].len); }
            }
    }
    void loadExtraState(const uint8_t* d, size_t size) override
    {
        if (size < 9 || std::memcmp(d, "BG01", 4) != 0) return;
        Bank b;
        b.style = (uint8_t)std::min<int>(d[4], kNumStyles - 1);
        b.shape = d[5] | (uint32_t)d[6] << 8 | (uint32_t)d[7] << 16 | (uint32_t)d[8] << 24;
        size_t at = 9;
        for (auto& sec : b.l)
            for (Line& l : sec)
            {
                if (at >= size) return;
                const int n = d[at++];
                if (at + (size_t)n * 4 > size) return;           // damaged: keep the beat we have
                for (int i = 0; i < n; ++i, at += 4)
                {
                    Cell& c = l.s[d[at] % kSteps];
                    c.vel = std::min<uint8_t>(d[at + 1], 127); c.rat = (uint8_t)mpc::clamp(d[at + 2] & 15, 1, 4); c.sig = (d[at + 2] >> 4) & 1; c.len = (uint8_t)mpc::clamp<int>(d[at + 3], 1, 64);
                }
            }
        std::lock_guard<std::mutex> g(lock_);
        undo_.clear();
        publish(b);
    }

#ifdef BG_TEST
    void (*hook)(int64_t sample, int step, int section, int pad, int vel) = nullptr;
    int64_t clockSamples = 0;
    Bank bankCopy() { std::lock_guard<std::mutex> g(lock_); return banks_[(size_t)current_.load()]; }
#endif

private:
    static constexpr int kNever = -1000000000;
    struct Played { uint8_t section = 0; int8_t fillBar = -1; };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "MPCbeatGen"; i.vendor = "transistor2441"; i.uniqueId = MPC_FOURCC('T', 'z', 'b', 'G'); i.version = 100;
        i.isInstrument = false; i.numInputs = 2; i.numOutputs = 2; i.tailSamples = 1;
        return i;
    }

    float rnd() { seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5; return (float)(seed_ >> 8) * (1.0f / 16777216.0f); }

    // The section a step plays. Decided once per step, so a roll never changes section halfway.
    Played sectionAt(int k, int song)
    {
        if (k <= lastK_ && lastK_ != kNever) return memo_[(size_t)(k & 7)];
        const int when = getInt(pChangeAt);
        if (lastK_ == kNever || when == 0 || song % (when == 1 ? 4 : 16) == 0) section_ = getInt(pSection);
        lastK_ = k;
        Played w; w.section = (uint8_t)section_;
        const int every = kFillEvery[getInt(pAutoFill)], bar = song / 16;
        if (every && section_ <= sVar2 && bar % every == every - 1)
        {
            const int turn = bar / every, type = getInt(pFillType);
            w.section = (uint8_t)(type == 2 ? (turn % 2 ? sFill2 : sFill1) : type == 1 ? sFill2 : sFill1);
            w.fillBar = (int8_t)((type == 2 ? turn / 2 : turn) % kBars);
        }
        return memo_[(size_t)(k & 7)] = w;
    }

    // ---- service thread ------------------------------------------------------------------------------------------------
    Settings settings(bool everything = false) const
    {
        Settings s;
        s.style = getInt(pStyle); s.density = get(pDensity) * 0.01f; s.random = get(pRandom) * 0.01f; s.variation = get(pVariation) * 0.01f; s.bars = 1 << getInt(pBars);
        for (int p = 0; p < kPads; ++p) { s.type[p] = getInt(pInst + p); s.changePad[p] = everything || getInt(pKeepPad + p) == 0; }
        for (int q = 0; q < kSections; ++q) s.changeSection[q] = everything || getInt(pKeepSec + q) == 0;
        return s;
    }

    void publish(const Bank& b)                                   // with lock_ held. 16 slots: the audio thread is done with the oldest
    {
        const int n = (current_.load() + 1) % (int)banks_.size();
        banks_[(size_t)n] = b;
        current_.store(n, std::memory_order_release);
        genStyle_.store(b.style);
    }
    void put(int i, float v) { if (get(i) != v) { set(i, v); notifyHostParameterChanged(i); } }
    void say(const std::string& s)
    {
        { std::lock_guard<std::mutex> g(lock_); message_ = s; }
        put(pMessage, (float)((getInt(pMessage) + 1) % 1000));   // the MPC reads a text again when its value changes
    }

    void press(int button)
    {
        switch (button)
        {
            case pGenerate:
            {
                const Settings s = settings();
                int n;
                {
                    std::lock_guard<std::mutex> g(lock_);
                    const Bank old = banks_[(size_t)current_.load()];
                    Bank b = old;
                    n = Engine::generate(b, s, (uint32_t)(nowNs() / 1000) ^ (++count_ * 2654435761u));
                    if (n > 0) { undo_.push_back(old); if (undo_.size() > 32) undo_.erase(undo_.begin()); publish(b); }
                }
                say(n ? std::string(kStyles[s.style].name) + ": " + std::to_string(n) + " lines" : "Everything is on Keep");
                break;
            }
            case pUndo:
            {
                size_t left = 0; bool done = false;
                {
                    std::lock_guard<std::mutex> g(lock_);
                    if (!undo_.empty()) { const Bank b = undo_.back(); undo_.pop_back(); publish(b); done = true; left = undo_.size(); }
                }
                say(done ? "Undone (" + std::to_string(left) + " left)" : "Nothing to undo");
                break;
            }
            case pExport: if (alive_.load()) exportMidi(); break;    // not while a tool only probes the parameters
            case pApplyMap:
                for (int p = 0; p < kPads; ++p)
                {
                    const int m = getInt(pMap);                   // MPCtakt: Base Note 0 + pad, one channel
                    put(pNote + p, (float)(m == 0 ? p : m == 1 ? gmNote(getInt(pInst + p)) : m == 2 ? 36 + p : 60));
                    put(pChan + p, (float)(m == 1 ? 10 : m == 3 ? p + 1 : 1));
                }
                say("Notes and channels set");
                break;
            case pKit:
                for (int p = 0; p < kPads; ++p) if (getInt(pKeepPad + p) == 0) put(pInst + p, (float)kitType(getInt(pCategory), p));
                say(std::string("Pads: ") + kCatNames[getInt(pCategory)] + " kit");
                break;
            case pCatPrev: case pCatNext:   put(pCategory, (float)((getInt(pCategory) + (button == pCatNext ? 1 : kNumCats - 1)) % kNumCats)); break;
            case pStylePrev: case pStyleNext: put(pStyle, (float)((getInt(pStyle) + (button == pStyleNext ? 1 : kNumStyles - 1)) % kNumStyles)); break;
            case pAllChange: case pAllKeep:
                for (int p = 0; p < kPads; ++p) put(pKeepPad + p, button == pAllKeep ? 1.0f : 0.0f);
                say(button == pAllKeep ? "All pads on Keep" : "All pads on Change");
                break;
            default: break;
        }
    }

    void serviceMain()
    {
        int64_t downSince[kNumButtons] = {};
        int shownPort = 99;
        while (running_.load(std::memory_order_acquire))
        {
            for (int b = 0; b < kNumButtons; ++b)
            {
                for (int n = presses_[b].exchange(0, std::memory_order_acq_rel); n > 0; --n) press(kFirstButton + b);
                // The screen's buttons come back by themselves; one set by a Q-Link is let go here.
                if (!getBool(kFirstButton + b)) downSince[b] = 0;
                else if (!downSince[b]) downSince[b] = nowNs();
                else if (nowNs() - downSince[b] > 1500000000) { put(kFirstButton + b, 0.0f); downSince[b] = 0; }
            }
            // Style and Category follow each other. After a project load both changed: the style wins.
            const int cat = getInt(pCategory), style = getInt(pStyle);
            if (style != lastStyle_) { lastStyle_ = style; put(pCategory, (float)kStyles[style].cat); lastCat_ = getInt(pCategory); }
            else if (cat != lastCat_) { lastCat_ = cat; if (kStyles[style].cat != cat) { put(pStyle, (float)firstStyleOf(cat)); lastStyle_ = getInt(pStyle); } }

            const int port = midi_.client() == MidiOut::kOpening ? 0 : midi_.client() < 0 ? 1 : 2;
            if (port != shownPort) { shownPort = port; put(pPort, (float)port); }
            put(pPlaying, (float)showSection_.load(std::memory_order_relaxed));
            const int step = showStep_.load(std::memory_order_relaxed);
            put(pStep, (float)(step < 0 ? 16 : step % 16));
            showGrid();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    // The PATTERN page: 16 lines x 16 steps of the chosen section and bar. A parameter holds 4 steps, 3 levels each.
    int gridCell(const Bank& b, int sec, int bar, int k) const
    {
        const int p = k / 4;
        if (getInt(pInst + p) == tOff) return 0;
        int v = 0;
        for (int i = 3; i >= 0; --i) { const int vel = b.l[sec][p].s[bar * 16 + (k % 4) * 4 + i].vel; v = v * 3 + (vel == 0 ? 0 : vel < 100 ? 1 : 2); }
        return v;
    }
    void showGrid()
    {
        const int sec = getInt(pSection), bar = getInt(pViewBar);
        int sent = 0;
        std::unique_lock<std::mutex> g(lock_);
        const Bank& b = banks_[(size_t)current_.load()];
        int want[64];
        for (int i = 0; i < 64; ++i) want[i] = gridCell(b, sec, bar, i);
        g.unlock();
        for (int i = 0; i < 64 && sent < 24; ++i) if (getInt(pGrid + i) != want[i]) { put(pGrid + i, (float)want[i]); ++sent; }   // a few at a time
    }

    // ---- .mid files: one per section, and one with all of them in a row
    static void put32(std::vector<uint8_t>& o, uint32_t v) { for (int s = 24; s >= 0; s -= 8) o.push_back((uint8_t)(v >> s)); }
    static void varLen(std::vector<uint8_t>& o, uint32_t v) { uint8_t b[5]; int n = 0; do { b[n++] = v & 127; v >>= 7; } while (v); while (n--) o.push_back((uint8_t)(b[n] | (n ? 128 : 0))); }

    bool writeMid(const std::string& path, const std::string& title, const Bank& b, int first, int last, bool swung)
    {
        struct Ev { uint32_t t; uint8_t on, ch, key, vel; };
        std::vector<Ev> ev;
        const int bars = 1 << getInt(pBars), swingSet = getInt(pSwing);
        const double sw = swung ? (swingSet == kSwingStyle ? kStyles[b.style].swing : swingSet) * 0.01 * 0.5 - 0.25 : 0.0;
        uint32_t from = 0;
        for (int q = first; q <= last; ++q)
        {
            const int steps = 16 * (q >= sFill1 ? kBars : bars);  // the four fills are four different ones
            for (int p = 0; p < kPads; ++p)
            {
                const int type = getInt(pInst + p);
                if (type == tOff) continue;
                const uint8_t ch = (uint8_t)(getInt(pChan + p) - 1), key = (uint8_t)getInt(pNote + p);
                for (int i = 0; i < steps; ++i)
                {
                    const Cell& c = b.l[q][p].s[i];
                    if (!c.vel) continue;
                    for (int j = 0; j < c.rat; ++j)
                    {
                        const uint32_t t = from + (uint32_t)std::lround((i * 0.25 + (i & 1 ? sw : 0.0) + j * 0.25 / c.rat) * 480);
                        int len = held(type) && c.rat == 1 ? c.len * 120 - 6 : 60 / c.rat;
                        for (int k = i + 1; k < std::min(steps, i + c.len); ++k) if (b.l[q][p].s[k].vel) { len = std::min(len, (k - i) * 120 - 6); break; }
                        len = std::min(len, (steps - i) * 120 - 1);
                        const int v = mpc::clamp((int)std::lround(c.vel * get(pLevel) * 0.01f * (1.0f - 0.12f * (float)j)), 1, 127);
                        ev.push_back({t, 1, ch, key, (uint8_t)v});
                        ev.push_back({t + (uint32_t)std::max(1, len), 0, ch, key, 0});
                    }
                }
            }
            from += (uint32_t)steps * 120;
        }
        std::stable_sort(ev.begin(), ev.end(), [](const Ev& x, const Ev& y) { return x.t != y.t ? x.t < y.t : x.on < y.on; });
        std::vector<uint8_t> trk;
        auto meta = [&](uint8_t type, const std::vector<uint8_t>& d) { trk.push_back(0); trk.push_back(0xFF); trk.push_back(type); varLen(trk, (uint32_t)d.size()); trk.insert(trk.end(), d.begin(), d.end()); };
        meta(3, std::vector<uint8_t>(title.begin(), title.end()));
        const uint32_t us = (uint32_t)(60000000.0 / std::max(20.0f, bpm_.load()));
        meta(0x51, {(uint8_t)(us >> 16), (uint8_t)(us >> 8), (uint8_t)us});
        meta(0x58, {4, 2, 24, 8});
        uint32_t at = 0;
        for (const Ev& e : ev) { varLen(trk, e.t - at); at = e.t; trk.push_back((uint8_t)((e.on ? 0x90 : 0x80) | e.ch)); trk.push_back(e.key); trk.push_back(e.vel); }
        varLen(trk, from > at ? from - at : 0); trk.push_back(0xFF); trk.push_back(0x2F); trk.push_back(0);
        std::vector<uint8_t> f = {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 480 >> 8, 480 & 255, 'M', 'T', 'r', 'k'};
        put32(f, (uint32_t)trk.size());
        f.insert(f.end(), trk.begin(), trk.end());
        FILE* h = std::fopen(path.c_str(), "wb");
        if (!h) return false;
        const bool ok = std::fwrite(f.data(), 1, f.size(), h) == f.size();
        return std::fclose(h) == 0 && ok;
    }

    static void makeDir(const std::string& p)
    {
#if defined(_WIN32)
        _mkdir(p.c_str());
#else
        mkdir(p.c_str(), 0775);
#endif
    }
    void exportMidi()
    {
        Bank b; { std::lock_guard<std::mutex> g(lock_); b = banks_[(size_t)current_.load()]; }
        const std::string root = mpc::contentPath("Patterns");
        makeDir(mpc::contentPath("")); makeDir(root);
        int number = 0;                                          // the next free number, so nothing is overwritten
#if !defined(_WIN32)
        if (DIR* d = opendir(root.c_str())) { while (dirent* e = readdir(d)) number = std::max(number, std::atoi(e->d_name)); closedir(d); }
#endif
        ++number;
        std::string style;
        for (const char* s = kStyles[b.style].name; *s; ++s) if (std::strchr("&/\\:*?\"<>|", *s) == nullptr) style += *s;
        char head[80]; std::snprintf(head, sizeof head, "%03d %s", number, style.c_str());
        const std::string dir = root + "/" + head;
        makeDir(dir);
        const bool swung = getInt(pExpSwing) == 1;
        bool ok = true;
        for (int q = 0; q < kSections; ++q) { const std::string t = std::string(head) + " " + kSectionNames[q]; ok = writeMid(dir + "/" + t + ".mid", t, b, q, q, swung) && ok; }
        ok = writeMid(dir + "/" + head + " ALL.mid", std::string(head) + " ALL", b, 0, kSections - 1, swung) && ok;
        say(ok ? std::string("Saved ") + head : "Export failed: cannot write");
    }

    // audio thread
    bool run_ = false;
    int64_t clock_ = 0;
    double next_ = 0, expect_ = 0;
    int lastK_ = kNever, section_ = 0;
    Played memo_[8];
    uint32_t seed_ = 0x2545F491u;

    // shared
    std::vector<Bank> banks_;
    std::atomic<int> current_{0}, genStyle_{0}, showSection_{kSections}, showStep_{-1};
    std::atomic<float> bpm_{120.0f};
    std::atomic<bool> running_{false}, alive_{false};            // alive_: the host has played at least one block
    std::atomic<int> presses_[kNumButtons] = {};
    std::atomic<bool> wasDown_[kNumButtons] = {};
    std::mutex lock_;                                            // banks_ (writing), undo_, message_; never taken by the audio thread
    std::vector<Bank> undo_;
    std::string message_ = "Press GENERATE";

    // service thread
    int lastCat_ = 0, lastStyle_ = 0;
    uint32_t count_ = 0;
    MidiOut midi_;
    std::thread service_;
};

#ifndef BG_TEST
MPC_PLUGIN_ENTRY(MPCbeatGen)
#endif
