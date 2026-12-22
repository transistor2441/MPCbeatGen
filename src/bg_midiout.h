// bg_midiout.h - MPCbeatGen's own MIDI port (ALSA sequencer) and the thread that plays notes on it, each at its time.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 transistor2441
//
// Same route as MIDIsidechain and NTS-3 Layers: the MPC drops the MIDI a plugin returns, but lists the ALSA port that
// the plugin opens as a MIDI input. libasound is loaded at run time; without it the plugin only shows "No port".
//
// The audio thread never makes a system call: play() and panic() put a message in a lock-free queue. Every note carries
// the moment it must sound, so the notes keep their spacing inside an audio block instead of leaving in a burst.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <thread>
#include <vector>
#if defined(__linux__)
  #include <dlfcn.h>
  #include <pthread.h>
#endif

namespace bg {

inline int64_t nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

class AlsaPort
{
public:
    ~AlsaPort() { close(); }
    bool open(const char* name)
    {
#if defined(__linux__)
        lib_ = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
        if (!lib_) return false;
        int (*open)(void**, const char*, int, int) = nullptr;
        int (*label)(void*, const char*) = nullptr;
        int (*port)(void*, const char*, unsigned, unsigned) = nullptr;
        int (*id)(void*) = nullptr;
        if (!(get(open, "open") && get(close_, "close") && get(label, "set_client_name") && get(port, "create_simple_port")
              && get(out_, "event_output_direct") && get(id, "client_id"))) { close(); return false; }
        if (open(&seq_, "default", 1 /*OUTPUT*/, 1 /*NONBLOCK*/) < 0) { seq_ = nullptr; close(); return false; }
        label(seq_, name);
        port_ = port(seq_, name, (1u << 0) | (1u << 5) /*READ, SUBS_READ*/, (1u << 1) | (1u << 17) | (1u << 20) /*MIDI_GENERIC, SOFTWARE, APPLICATION*/);
        if (port_ < 0) { close(); return false; }
        client_ = id(seq_);
        return true;
#else
        (void)name; return false;
#endif
    }
    void close()
    {
#if defined(__linux__)
        if (seq_ && close_) close_(seq_);
        if (lib_) dlclose(lib_);
#endif
        seq_ = nullptr; lib_ = nullptr; port_ = -1; client_ = -1;
    }
    int client() const { return client_; }
    int port() const { return port_; }
    void note(int ch, int key, int vel)                          // vel 0 = note off
    {
        if (!seq_) return;
        Event e; std::memset(&e, 0, sizeof e);
        e.type = vel > 0 ? 6 : 7; e.queue = 253;                 // NOTEON / NOTEOFF, direct delivery
        e.srcPort = (uint8_t)port_; e.dstClient = 254; e.dstPort = 253;   // to every subscriber
        e.data[0] = (uint8_t)(ch & 15); e.data[1] = (uint8_t)(key & 127); e.data[2] = (uint8_t)std::min(127, std::max(0, vel));
        out_(seq_, &e);
    }

private:
    struct Event { uint8_t type, flags, tag, queue; uint32_t time[2]; uint8_t srcClient, srcPort, dstClient, dstPort; uint8_t data[12]; };
    static_assert(sizeof(Event) == 28, "snd_seq_event_t is 28 bytes");
    template <typename F> bool get(F& f, const char* name)
    {
#if defined(__linux__)
        char s[64]; std::snprintf(s, sizeof s, "snd_seq_%s", name);
        f = reinterpret_cast<F>(dlsym(lib_, s));
#else
        (void)name;
#endif
        return f != nullptr;
    }
    void *lib_ = nullptr, *seq_ = nullptr;
    int port_ = -1, client_ = -1;
    int (*close_)(void*) = nullptr;
    int (*out_)(void*, Event*) = nullptr;
};

class MidiOut
{
public:
    enum { kOpening = -2, kNoPort = -1 };

    void start()
    {
        static std::atomic<unsigned> used{0};                    // several instances: "MPCbeatGen", "MPCbeatGen 2" ...
        used_ = &used;
        for (slot_ = 0; slot_ < 16; ++slot_)
        {
            const unsigned bit = 1u << slot_;
            if (!(used.fetch_or(bit) & bit)) break;
        }
        running_.store(true);
        thread_ = std::thread([this] { run(); });
    }
    void stop()
    {
        if (!running_.exchange(false)) return;
        thread_.join();
        if (slot_ < 16) used_->fetch_and(~(1u << slot_));
    }
    ~MidiOut() { stop(); }

    int client() const { return client_.load(); }                // kOpening, kNoPort or the ALSA client number
    int port() const { return port_.load(); }

    // ---- audio thread
    void play(int64_t atNs, int64_t lenNs, int ch, int key, int vel) { push({atNs, lenNs, (uint8_t)ch, (uint8_t)key, (uint8_t)vel, 0}); }
    void panic() { push({0, 0, 0, 0, 0, 1}); }                   // forget what is waiting, end what sounds

private:
    struct Msg { int64_t at, len; uint8_t ch, key, vel, kind; };
    static constexpr unsigned kSize = 2048;
    void push(const Msg& m)
    {
        const unsigned w = w_.load(std::memory_order_relaxed);
        if (w - r_.load(std::memory_order_acquire) >= kSize) return;
        q_[w % kSize] = m;
        w_.store(w + 1, std::memory_order_release);
    }

    void run()
    {
#if defined(__linux__)
        { sched_param p{}; p.sched_priority = 20; pthread_setschedparam(pthread_self(), SCHED_FIFO, &p); }   // steadier timing where allowed; if refused, normal priority
#endif
        char name[32];
        if (slot_ == 0) std::snprintf(name, sizeof name, "MPCbeatGen"); else std::snprintf(name, sizeof name, "MPCbeatGen %d", slot_ + 1);
        if (alsa_.open(name)) { port_.store(alsa_.port()); client_.store(alsa_.client()); } else client_.store(kNoPort);

        std::vector<Msg> wait, sound;
        wait.reserve(kSize); sound.reserve(256);
        auto silence = [&] { for (const Msg& s : sound) alsa_.note(s.ch, s.key, 0); sound.clear(); };
        while (running_.load(std::memory_order_acquire))
        {
            for (unsigned r = r_.load(std::memory_order_relaxed); r != w_.load(std::memory_order_acquire); ++r)
            {
                const Msg m = q_[r % kSize];
                r_.store(r + 1, std::memory_order_release);
                if (m.kind == 1) { wait.clear(); silence(); }
                else wait.insert(std::upper_bound(wait.begin(), wait.end(), m, [](const Msg& a, const Msg& b) { return a.at < b.at; }), m);
            }
            const int64_t now = nowNs();
            for (size_t i = 0; i < sound.size();)
                if (sound[i].at + sound[i].len <= now) { alsa_.note(sound[i].ch, sound[i].key, 0); sound[i] = sound.back(); sound.pop_back(); } else ++i;
            size_t n = 0;
            for (; n < wait.size() && wait[n].at <= now; ++n)
            {
                const Msg& m = wait[n];
                for (size_t i = 0; i < sound.size(); ++i)        // the same note still sounds: end it first
                    if (sound[i].ch == m.ch && sound[i].key == m.key) { alsa_.note(m.ch, m.key, 0); sound[i] = sound.back(); sound.pop_back(); break; }
                alsa_.note(m.ch, m.key, m.vel);
                sound.push_back(m); sound.back().at = now;
            }
            wait.erase(wait.begin(), wait.begin() + (std::ptrdiff_t)n);
            int64_t next = now + 500000;                         // look at the queue at least every 0.5 ms
            if (!wait.empty()) next = std::min(next, wait.front().at);
            const int64_t left = next - nowNs();
            if (left > 0) std::this_thread::sleep_for(std::chrono::nanoseconds(left));
        }
        silence();
        alsa_.close();
    }

    AlsaPort alsa_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<int> client_{kOpening}, port_{-1};
    std::atomic<unsigned> w_{0}, r_{0};
    std::atomic<unsigned>* used_ = nullptr;
    Msg q_[kSize];
    int slot_ = 0;
};

} // namespace bg
