// Plays the plugin offline: a made-up transport, and a stand-in for libasound that records what reaches the MIDI port.
//   g++ -std=c++17 -O2 -shared -fPIC -DFAKE_ALSA tests/plugin_test.cpp -o /tmp/fake/libasound.so.2
//   g++ -std=c++17 -O2 -DBG_TEST -Isrc -I../../framework tests/plugin_test.cpp -o /tmp/plugin_test -ldl -lpthread
//   LD_LIBRARY_PATH=/tmp/fake MPC_PLUGIN_FOLDER=/tmp/bgtest /tmp/plugin_test
#ifdef FAKE_ALSA
#include <cstdint>
#include <chrono>
struct Rec { int64_t ns; uint8_t type, ch, key, vel; };
extern "C" {
Rec fake_log[1 << 20]; int fake_count = 0;
int snd_seq_open(void** h, const char*, int, int) { *h = (void*)1; return 0; }
int snd_seq_close(void*) { return 0; }
int snd_seq_set_client_name(void*, const char*) { return 0; }
int snd_seq_create_simple_port(void*, const char*, unsigned, unsigned) { return 0; }
int snd_seq_client_id(void*) { return 130; }
int snd_seq_event_output_direct(void*, void* e)
{
    const uint8_t* b = (const uint8_t*)e;
    fake_log[fake_count++] = {std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(), b[0], b[16], b[17], b[18]};
    return 28;
}
}
#else
#include "../src/MPCbeatGen.cpp"
#include <map>

struct Rec { int64_t ns; uint8_t type, ch, key, vel; };
struct Hit { int64_t at; int step, section, pad, vel; };
static std::vector<Hit> hits;
static int fails = 0, checks = 0;
static void check(bool ok, const char* what, long a = -1, long b = -1) { ++checks; if (!ok) { ++fails; if (fails < 30) std::printf("FAIL %s (%ld, %ld)\n", what, a, b); } }

struct Host
{
    MPCbeatGen p; float l[512], r[512]; double ppq = 0, bpm = 120; int block = 128; double loopFrom = 0, loopTo = 0;
    Host() { p.internalSetSampleRate(44100); p.internalSetBlockSize(512); p.internalResume(); p.hook = [](int64_t at, int k, int s, int pad, int v) { hits.push_back({at, k, s, pad, v}); }; }
    void run(double beats, bool playing = true, bool realTime = false)
    {
        const double per = bpm / 60 / 44100; auto next = std::chrono::steady_clock::now();
        for (double done = 0; done < beats - 1e-9; done += block * per)
        {
            for (int i = 0; i < block; ++i) l[i] = r[i] = (float)i;
            float* io[2] = {l, r};
            mpc::ProcessContext c; c.inputs = io; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = block; c.sampleRate = 44100;
            c.transport.valid = c.transport.tempoValid = c.transport.ppqValid = true; c.transport.playing = playing; c.transport.bpm = bpm; c.transport.ppqPos = ppq;
            c.transport.cycling = loopTo > loopFrom; c.transport.cycleStartPpq = loopFrom; c.transport.cycleEndPpq = loopTo;
            p.process(c);
            check(l[5] == 5.0f && r[100 % block] == (float)(100 % block), "the audio goes through");
            if (playing) { ppq += block * per; if (loopTo > loopFrom && ppq >= loopTo) ppq -= loopTo - loopFrom; }
            if (realTime) { next += std::chrono::nanoseconds((int64_t)(block * 1e9 / 44100)); std::this_thread::sleep_until(next); }
        }
    }
    void set(int i, float v) { p.set(i, v); }
};
static void wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// Every hit of the bank exactly once, at its sample
static void exact(Host& h, int bars, double beats, int section, const char* what)
{
    std::map<std::pair<int, int>, int> seen;
    const Bank b = h.p.bankCopy();
    int expected = 0;
    for (int k = 0; k < (int)std::lround(beats * 4); ++k) for (int p = 0; p < kPads; ++p) { const Cell& c = b.l[section][p].s[k % (16 * bars)]; if (c.vel) expected += c.rat; }
    check((int)hits.size() == expected, what, (long)hits.size(), expected);
    for (const Hit& x : hits) if (b.l[section][x.pad].s[x.step % (16 * bars)].rat == 1)
    {
        const double at = x.step * 0.25 * 60 / h.bpm * 44100;
        check(std::fabs((double)x.at - at) <= 2, "on its sample", (long)x.at, (long)at);
        check(++seen[{x.step, x.pad}] == 1, "played once", x.step, x.pad);
    }
}

int main()
{
    for (int block : {32, 128, 441, 512}) for (double bpm : {75.0, 133.7, 180.0})
    {
        Host h; h.block = block; h.bpm = bpm; h.set(pHumVel, 0); h.set(pSwing, 50); hits.clear();
        h.run(31.9); exact(h, 2, 32, sMain, "MAIN: every hit once");
    }
    {   // stop and start again: back from the top, nothing twice
        Host h; h.set(pSwing, 50); h.run(5.3); h.run(1, false); h.ppq = 0; h.p.clockSamples = 0; hits.clear(); h.run(15.9); exact(h, 2, 16, sMain, "after a stop");
    }
    for (int advance : {0, 7, 30})
    {   // a loop of 2 bars: 4 rounds, each step 4 times, also with notes sent ahead
        Host h; h.set(pSwing, 50); h.loopTo = 8; h.set(pAdvance, (float)advance); h.block = 256; hits.clear(); h.run(31.8);
        std::map<std::pair<int, int>, int> n; for (const Hit& x : hits) ++n[{x.step % 32, x.pad}];
        const Bank b = h.p.bankCopy();
        for (int k = 0; k < 32; ++k) for (int p = 0; p < kPads; ++p) { const Cell& c = b.l[sMain][p].s[k]; const int want = c.vel ? 4 * c.rat : 0, got = n.count({k, p}) ? n[{k, p}] : 0;
            check(got == want || (advance && k == 0 && got == want + c.rat), "loop: each step at each round", k * 100 + p, got); }   // advance: the 5th round may already have started
    }
    {   // Change At Bar: the new section waits for the bar; Auto Fill: bar 4 of 4 is a fill
        Host h; hits.clear(); h.run(1.5); h.set(pSection, sBreak1); h.run(6);
        for (const Hit& x : hits) check(x.section == (x.step < 16 ? sMain : sBreak1), "Change At Bar", x.step, x.section);
        Host g; g.set(pAutoFill, 2); g.set(pFillType, 2); hits.clear(); g.run(63.9);
        for (const Hit& x : hits) { const int bar = x.step / 16; check(x.section == (bar % 4 == 3 ? (bar / 4 % 2 ? sFill2 : sFill1) : sMain), "Auto Fill", x.step, x.section); }
    }
    {   // GENERATE, Keep, UNDO through the buttons; the project's state
        Host h; const Bank a = h.p.bankCopy();
        for (int p = 1; p < kPads; ++p) h.set(pKeepPad + p, 1);
        h.set(pKeepSec + sMain, 1);
        h.set(pGenerate, 1); h.set(pGenerate, 0); wait(80);
        const Bank b = h.p.bankCopy();
        for (int s = 0; s < kSections; ++s) for (int p = 0; p < kPads; ++p) if (p || s == sMain) check(!std::memcmp(&a.l[s][p], &b.l[s][p], sizeof(Line)), "Keep, from the screen", s, p);
        check(std::memcmp(&a.l[sFill1][0], &b.l[sFill1][0], sizeof(Line)) != 0, "GENERATE changes what is on Change");
        const std::vector<uint8_t> state = h.p.internalSaveState();
        h.set(pUndo, 1); h.set(pUndo, 0); wait(80);
        check(!std::memcmp(a.l, h.p.bankCopy().l, sizeof a.l), "UNDO");
        Host k; k.p.internalLoadState(state.data(), state.size()); wait(50);
        check(!std::memcmp(b.l, k.p.bankCopy().l, sizeof b.l), "the project keeps the beat"); check(k.p.getInt(pKeepPad + 3) == 1, "the project keeps Keep");
        // Style and Category follow each other
        k.set(pCategory, kDnb); wait(60); check(kStyles[k.p.getInt(pStyle)].cat == kDnb, "Category sets the style");
        k.set(pStyle, 0); wait(60); check(k.p.getInt(pCategory) == kTechno, "Style sets the category");
        k.run(0.1, false); k.set(pExport, 1); wait(300); std::string msg; k.p.formatValue(pMessage, 0, msg); std::printf("export: %s\n", msg.c_str()); check(msg.rfind("Saved", 0) == 0, "export");
    }
    {   // In real time, through the MIDI thread: spacing, and no note left on
        void* lib = dlopen("libasound.so.2", RTLD_NOW); int* count = lib ? (int*)dlsym(lib, "fake_count") : nullptr; Rec* log = lib ? (Rec*)dlsym(lib, "fake_log") : nullptr;
        if (!count) { std::printf("no stand-in libasound: MIDI port not tested\n"); }
        else
        {
            Host h; h.set(pSwing, 50); h.set(pHumVel, 0); wait(50); *count = 0; hits.clear(); h.p.clockSamples = 0;
            h.run(16, true, true); h.run(0.2, false, true); wait(30);
            int on = 0, off = 0, open[128] = {}; std::vector<int64_t> t;
            for (int i = 0; i < *count; ++i) { if (log[i].type == 6) { ++on; ++open[log[i].key]; t.push_back(log[i].ns); } else { ++off; --open[log[i].key]; } }
            check(on == off, "every note ends", on, off); for (int o : open) check(o == 0, "no note left on");
            check(std::abs(on - (int)hits.size()) <= 4, "the port gets every hit", on, (long)hits.size());
            std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.at < b.at; });
            double worst = 0, sum = 0; const size_t n = std::min(t.size(), hits.size()); std::vector<double> d;
            for (size_t i = 0; i < n; ++i) d.push_back((double)(t[i] - t[0]) * 1e-6 - (double)(hits[i].at - hits[0].at) / 44.1);
            std::vector<double> m = d; std::sort(m.begin(), m.end()); for (double x : d) { worst = std::max(worst, std::fabs(x - m[m.size() / 2])); sum += std::fabs(x - m[m.size() / 2]); }
            std::printf("MIDI port: %d notes, mean deviation %.2f ms, worst %.2f ms (this computer)\n", on, sum / (double)n, worst);
        }
    }
    std::printf("%s: %d checks, %d failures\n", fails ? "FAILED" : "PASSED", checks, fails);
    return fails != 0;
}
#endif
