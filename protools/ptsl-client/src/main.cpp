// ptsl_probe: reads tracks and markers from Pro Tools through PTSL and prints them as JSON lines.
//
//   ptsl_probe tracks              print the track list once
//   ptsl_probe markers             print the memory locations once
//   ptsl_probe watch               print a snapshot, then one line per change (polling)
//
// Options: --address host:port (default localhost:31416), --interval ms (watch; default 250),
//          --count n (watch: stop after n polls; for tests), --page-size n (default 500),
//          --version yyyy.mm (PTSL client version; default 2025.10)
//
// The JSON lines are what the Pro Tools side will send to ORC's local protocol once that is settled; until then
// they go to stdout. Diagnostics go to stderr.

#include "PtslClient.h"
#include "SessionModel.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

using nlohmann::json;

namespace {

void emit(const json& j)
{
    std::printf("%s\n", j.dump().c_str());
    std::fflush(stdout);
}

int usage()
{
    std::fprintf(stderr,
                 "usage: ptsl_probe [--address host:port] [--interval ms] [--count n] [--page-size n] [--version yyyy.mm] "
                 "tracks|markers|watch\n");
    return 2;
}

bool poll(ptsl::PtslClient& client, ptsl::SessionModel& model, std::vector<json>* events)
{
    auto tracks = client.getTrackList();
    if (!tracks.ok) {
        std::fprintf(stderr, "GetTrackList failed: %s\n", tracks.error.c_str());
        return false;
    }
    auto markers = client.getMemoryLocations();
    if (!markers.ok) {
        std::fprintf(stderr, "GetMemoryLocations failed: %s\n", markers.error.c_str());
        return false;
    }
    auto t = model.updateTracks(ptsl::parseTrackList(tracks.body));
    auto m = model.updateMarkers(ptsl::parseMemoryLocations(markers.body));
    if (events) {
        events->insert(events->end(), t.begin(), t.end());
        events->insert(events->end(), m.begin(), m.end());
    }
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    ptsl::PtslClient::Options options;
    int intervalMs = 250;
    long count = -1;
    std::string mode;

    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if (!std::strcmp(a, "--address")) {
            const char* v = next();
            if (!v) return usage();
            options.address = v;
        } else if (!std::strcmp(a, "--interval")) {
            const char* v = next();
            if (!v) return usage();
            intervalMs = std::max(20, std::atoi(v));
        } else if (!std::strcmp(a, "--count")) {
            const char* v = next();
            if (!v) return usage();
            count = std::atol(v);
        } else if (!std::strcmp(a, "--page-size")) {
            const char* v = next();
            if (!v) return usage();
            options.pageSize = std::max(1, std::atoi(v));
        } else if (!std::strcmp(a, "--version")) {
            const char* v = next();
            if (!v || std::sscanf(v, "%d.%d", &options.version, &options.versionMinor) != 2) return usage();
        } else if (a[0] == '-') {
            return usage();
        } else {
            mode = a;
        }
    }
    if (mode != "tracks" && mode != "markers" && mode != "watch") return usage();

    ptsl::PtslClient client(options);
    std::string error;
    if (!client.connect(&error)) {
        std::fprintf(stderr, "Could not register with PTSL at %s: %s\n"
                             "Is Pro Tools running, with a session open?\n",
                     options.address.c_str(), error.c_str());
        return 1;
    }
    std::fprintf(stderr, "Connected to PTSL at %s\n", options.address.c_str());

    if (mode == "tracks") {
        auto r = client.getTrackList();
        if (!r.ok) return std::fprintf(stderr, "GetTrackList failed: %s\n", r.error.c_str()), 1;
        for (const auto& t : ptsl::parseTrackList(r.body)) emit(ptsl::toJson(t));
        return 0;
    }
    if (mode == "markers") {
        auto r = client.getMemoryLocations();
        if (!r.ok) return std::fprintf(stderr, "GetMemoryLocations failed: %s\n", r.error.c_str()), 1;
        for (const auto& m : ptsl::parseMemoryLocations(r.body)) emit(ptsl::toJson(m));
        return 0;
    }

    // watch
    ptsl::SessionModel model;
    if (!poll(client, model, nullptr)) return 1;
    emit(model.snapshot());
    for (long n = 1; count < 0 || n < count; ++n) {
        std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
        const auto started = std::chrono::steady_clock::now();
        std::vector<json> events;
        if (!poll(client, model, &events)) {
            // Pro Tools closed or restarted: register again and carry on.
            std::this_thread::sleep_for(std::chrono::seconds(1));
            client.connect();
            continue;
        }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - started).count();
        for (auto& e : events) {
            e["poll_ms"] = ms;
            emit(e);
        }
    }
    return 0;
}
