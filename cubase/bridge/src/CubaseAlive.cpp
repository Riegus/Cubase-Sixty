#include "CubaseAlive.h"

#include <atomic>
#include <chrono>
#include <mutex>

namespace cs::alive {
namespace {

constexpr int kSources = 5;                // 1 UF8, 2 UF1, 3 UC1, 4 Helper (0 unused)
constexpr long long kSilentMs = 20000;     // 10 missed messages: well past Cubase's longest measured pauses (~1 s)
const char* const kNames[kSources] = {"?", "UF8", "UF1", "UC1", "Helper"};

std::mutex g_mx;
bool g_sent[kSources] = {};        // has sent the alive message since it was activated (older scripts never do)
bool g_active[kSources] = {};      // its driver is active (a project is open), as far as the bridge knows
long long g_lastMs[kSources] = {};
std::atomic<bool> g_lost{false};

long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

bool sysex(int source, const unsigned char* m, size_t len)
{
    if (len < 7 || m[0] != 0xF0 || m[1] != 0x7D || m[2] != 0x52 || m[3] != 0x36) return false;
    if (source < 1 || source >= kSources) return false;
    if (m[4] == 0x7F && m[5] == 0x04) {
        std::lock_guard<std::mutex> lk(g_mx);
        g_sent[source] = true;
        g_active[source] = true;
        g_lastMs[source] = nowMs();
        return true;
    }
    if (m[4] == 0x7C) {
        std::lock_guard<std::mutex> lk(g_mx);
        if (m[5] == 0) {
            // The project closed: every script goes inactive with it (the Helper says nothing then).
            for (int s = 1; s < kSources; ++s) { g_active[s] = false; g_sent[s] = false; }
        } else {
            g_active[source] = true;
            g_lastMs[source] = nowMs();   // counted from here; its first alive message follows within 2 s
        }
    }
    return false;
}

void tick(bool cubaseRunning, bool projectOpen, const std::function<void(bool, const std::string&, long long)>& changed)
{
    std::string who;
    long long silent = 0;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        const long long now = nowMs();
        if (!cubaseRunning || !projectOpen) for (int s = 1; s < kSources; ++s) { g_active[s] = false; g_sent[s] = false; }
        for (int s = 1; s < kSources; ++s) {
            if (!g_sent[s] || !g_active[s] || now - g_lastMs[s] <= kSilentMs) continue;
            if (!who.empty()) who += ", ";
            who += kNames[s];
            if (silent == 0 || now - g_lastMs[s] < silent) silent = now - g_lastMs[s];
        }
    }
    const bool lostNow = !who.empty();
    if (lostNow == g_lost.load()) return;
    g_lost = lostNow;
    changed(lostNow, who, silent);
}

bool lost() { return g_lost.load(); }

} // namespace cs::alive
