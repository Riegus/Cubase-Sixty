#pragma once
//
// What the surfaces need to know about a Pro Tools session, read through PTSL: the tracks (name, colour, folder,
// mute / solo / arm / selection) and the memory locations (markers). Pure logic: it takes PTSL's JSON response
// bodies and gives back the changes as JSON events, so it can be tested without Pro Tools or gRPC.
//
// PTSL sends no events for names, colours, selection or volume (only solo, mute, record arm and input monitor), so
// the client polls GetTrackList and GetMemoryLocations and this model turns two polls into a list of changes.

#include <nlohmann/json.hpp>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ptsl {

struct TrackInfo {
    std::string id;           // PTSL's track id (hex string), stable across renames
    std::string name;
    std::string type;         // "Audio", "Aux", "Midi", "Vca", "Master", ... (PTSL's enum, either spelling)
    int index = 0;            // position in the session
    std::string color;        // "#RRGGBB", or "" when Pro Tools gives none
    std::string parentFolderId;
    bool selected = false;
    bool muted = false;
    bool soloed = false;
    bool recordArmed = false;
    bool hidden = false;
    bool inactive = false;

    bool operator==(const TrackInfo&) const = default;
};

struct MarkerInfo {
    int number = 0;           // Pro Tools' memory location number
    std::string name;
    std::string startTime;    // as PTSL gives it (the session's main counter format)
    std::string endTime;
    int colorIndex = 0;

    bool operator==(const MarkerInfo&) const = default;
};

// PTSL's "#AARRGGBB" / "#RRGGBB" / "AARRGGBB" colour to "#RRGGBB"; "" if it cannot be read.
std::string normaliseColor(const std::string& ptslColor);

// Reads one track from GetTrackList's track_list. Accepts enum values as names or numbers.
TrackInfo parseTrack(const nlohmann::json& track);
std::vector<TrackInfo> parseTrackList(const nlohmann::json& getTrackListResponse);
std::vector<MarkerInfo> parseMemoryLocations(const nlohmann::json& getMemoryLocationsResponse);

nlohmann::json toJson(const TrackInfo& t);
nlohmann::json toJson(const MarkerInfo& m);

class SessionModel {
public:
    // Apply a fresh track list. Returns one event per change, in session order:
    //   {"event":"track_added","track":{...}}
    //   {"event":"track_changed","track":{...},"changed":["name","color",...]}
    //   {"event":"track_removed","id":"..."}
    //   {"event":"track_order","ids":[...]}   when tracks were added, removed or moved
    std::vector<nlohmann::json> updateTracks(const std::vector<TrackInfo>& tracks);

    // Apply a fresh marker list. Same pattern, with "marker_added" / "marker_changed" / "marker_removed",
    // keyed by the memory location number.
    std::vector<nlohmann::json> updateMarkers(const std::vector<MarkerInfo>& markers);

    // The whole state, for a client that connects later.
    nlohmann::json snapshot() const;

    const std::vector<TrackInfo>& tracks() const { return tracks_; }
    const std::vector<MarkerInfo>& markers() const { return markers_; }

private:
    std::vector<TrackInfo> tracks_;
    std::vector<MarkerInfo> markers_;
};

} // namespace ptsl
