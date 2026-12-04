#include "SessionModel.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>
#include <set>

using nlohmann::json;

namespace ptsl {

namespace {

std::string str(const json& j, const char* key)
{
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return {};
    if (it->is_string()) return it->get<std::string>();
    return it->dump();
}

int integer(const json& j, const char* key)
{
    auto it = j.find(key);
    if (it == j.end()) return 0;
    if (it->is_number_integer()) return it->get<int>();
    if (it->is_string()) {
        try { return std::stoi(it->get<std::string>()); } catch (...) { return 0; }
    }
    return 0;
}

bool boolean(const json& j, const char* key)
{
    auto it = j.find(key);
    if (it == j.end()) return false;
    if (it->is_boolean()) return it->get<bool>();
    if (it->is_number()) return it->get<double>() != 0;
    return false;
}

// TrackAttributeState: 0 Unknown, 1 None, 2 SetExplicitly, 3 SetImplicitly, 4 SetExplicitlyAndImplicitly.
// PTSL may spell it "SetExplicitly" or "TAState_SetExplicitly", or send the number.
bool attributeSet(const json& attrs, const char* key)
{
    auto it = attrs.find(key);
    if (it == attrs.end()) return false;
    if (it->is_number_integer()) return it->get<int>() >= 2;
    if (it->is_boolean()) return it->get<bool>();
    if (it->is_string()) return it->get<std::string>().find("Set") != std::string::npos;
    return false;
}

// TrackType: "AudioTrack" / "TT_Audio" / "TType_Audio" / 2 all become "Audio".
std::string trackType(const json& track)
{
    static const char* byNumber[] = {"Unknown", "Midi", "Audio", "Aux", "Video", "Vca", "Tempo", "Markers",
                                     "Meter", "KeySignature", "ChordSymbols", "Instrument", "Master", "Heat"};
    auto it = track.find("type");
    if (it == track.end()) return "Unknown";
    if (it->is_number_integer()) {
        int n = it->get<int>();
        return n >= 0 && n < int(std::size(byNumber)) ? byNumber[n] : "Unknown";
    }
    std::string s = it->is_string() ? it->get<std::string>() : "";
    for (const char* prefix : {"TType_", "TT_"})
        if (s.rfind(prefix, 0) == 0) s = s.substr(std::strlen(prefix));
    if (s == "AudioTrack") s = "Audio";
    if (s == "VideoTrack") s = "Video";
    return s.empty() ? "Unknown" : s;
}

} // namespace

std::string normaliseColor(const std::string& ptslColor)
{
    std::string hex;
    for (char c : ptslColor)
        if (std::isxdigit(static_cast<unsigned char>(c))) hex += char(std::toupper(static_cast<unsigned char>(c)));
    if (ptslColor.rfind("0x", 0) == 0 || ptslColor.rfind("0X", 0) == 0) hex = hex.substr(1);  // the 0 of "0x"
    if (hex.size() == 8) hex = hex.substr(2);  // drop alpha (AARRGGBB)
    if (hex.size() != 6) return {};
    return "#" + hex;
}

TrackInfo parseTrack(const json& track)
{
    TrackInfo t;
    t.id = str(track, "id");
    t.name = str(track, "name");
    t.type = trackType(track);
    t.index = integer(track, "index");
    t.color = normaliseColor(str(track, "color"));
    t.parentFolderId = str(track, "parent_folder_id");
    const json attrs = track.value("track_attributes", json::object());
    t.selected = attributeSet(attrs, "is_selected");
    t.hidden = attributeSet(attrs, "is_hidden");
    t.inactive = attributeSet(attrs, "is_inactive");
    t.muted = boolean(attrs, "is_muted");
    t.soloed = boolean(attrs, "is_soloed");
    t.recordArmed = boolean(attrs, "is_record_enabled");
    return t;
}

std::vector<TrackInfo> parseTrackList(const json& response)
{
    std::vector<TrackInfo> out;
    for (const json& t : response.value("track_list", json::array())) out.push_back(parseTrack(t));
    std::stable_sort(out.begin(), out.end(), [](const TrackInfo& a, const TrackInfo& b) { return a.index < b.index; });
    return out;
}

std::vector<MarkerInfo> parseMemoryLocations(const json& response)
{
    std::vector<MarkerInfo> out;
    for (const json& m : response.value("memory_locations", json::array())) {
        MarkerInfo info;
        info.number = integer(m, "number");
        info.name = str(m, "name");
        info.startTime = str(m, "start_time");
        info.endTime = str(m, "end_time");
        info.colorIndex = integer(m, "color_index");
        out.push_back(info);
    }
    std::stable_sort(out.begin(), out.end(), [](const MarkerInfo& a, const MarkerInfo& b) { return a.number < b.number; });
    return out;
}

json toJson(const TrackInfo& t)
{
    return {{"id", t.id},          {"name", t.name},         {"type", t.type},
            {"index", t.index},    {"color", t.color},       {"parent_folder_id", t.parentFolderId},
            {"selected", t.selected}, {"muted", t.muted},    {"soloed", t.soloed},
            {"record_armed", t.recordArmed}, {"hidden", t.hidden}, {"inactive", t.inactive}};
}

json toJson(const MarkerInfo& m)
{
    return {{"number", m.number}, {"name", m.name}, {"start_time", m.startTime},
            {"end_time", m.endTime}, {"color_index", m.colorIndex}};
}

namespace {

std::vector<std::string> changedFields(const TrackInfo& a, const TrackInfo& b)
{
    std::vector<std::string> out;
    if (a.name != b.name) out.push_back("name");
    if (a.type != b.type) out.push_back("type");
    if (a.index != b.index) out.push_back("index");
    if (a.color != b.color) out.push_back("color");
    if (a.parentFolderId != b.parentFolderId) out.push_back("parent_folder_id");
    if (a.selected != b.selected) out.push_back("selected");
    if (a.muted != b.muted) out.push_back("muted");
    if (a.soloed != b.soloed) out.push_back("soloed");
    if (a.recordArmed != b.recordArmed) out.push_back("record_armed");
    if (a.hidden != b.hidden) out.push_back("hidden");
    if (a.inactive != b.inactive) out.push_back("inactive");
    return out;
}

std::vector<std::string> changedFields(const MarkerInfo& a, const MarkerInfo& b)
{
    std::vector<std::string> out;
    if (a.name != b.name) out.push_back("name");
    if (a.startTime != b.startTime) out.push_back("start_time");
    if (a.endTime != b.endTime) out.push_back("end_time");
    if (a.colorIndex != b.colorIndex) out.push_back("color_index");
    return out;
}

} // namespace

std::vector<json> SessionModel::updateTracks(const std::vector<TrackInfo>& tracks)
{
    std::vector<json> events;
    std::map<std::string, const TrackInfo*> before;
    for (const TrackInfo& t : tracks_) before[t.id] = &t;
    std::set<std::string> now;

    for (const TrackInfo& t : tracks) {
        now.insert(t.id);
        auto it = before.find(t.id);
        if (it == before.end()) {
            events.push_back({{"event", "track_added"}, {"track", toJson(t)}});
        } else {
            auto fields = changedFields(*it->second, t);
            // A moved track changes index; the order event covers that, so leave index-only changes out.
            fields.erase(std::remove(fields.begin(), fields.end(), "index"), fields.end());
            if (!fields.empty())
                events.push_back({{"event", "track_changed"}, {"track", toJson(t)}, {"changed", fields}});
        }
    }
    for (const TrackInfo& t : tracks_)
        if (!now.count(t.id)) events.push_back({{"event", "track_removed"}, {"id", t.id}});

    std::vector<std::string> oldOrder, newOrder;
    for (const TrackInfo& t : tracks_) oldOrder.push_back(t.id);
    for (const TrackInfo& t : tracks) newOrder.push_back(t.id);
    if (oldOrder != newOrder) events.push_back({{"event", "track_order"}, {"ids", newOrder}});

    tracks_ = tracks;
    return events;
}

std::vector<json> SessionModel::updateMarkers(const std::vector<MarkerInfo>& markers)
{
    std::vector<json> events;
    std::map<int, const MarkerInfo*> before;
    for (const MarkerInfo& m : markers_) before[m.number] = &m;
    std::set<int> now;

    for (const MarkerInfo& m : markers) {
        now.insert(m.number);
        auto it = before.find(m.number);
        if (it == before.end()) {
            events.push_back({{"event", "marker_added"}, {"marker", toJson(m)}});
        } else if (auto fields = changedFields(*it->second, m); !fields.empty()) {
            events.push_back({{"event", "marker_changed"}, {"marker", toJson(m)}, {"changed", fields}});
        }
    }
    for (const MarkerInfo& m : markers_)
        if (!now.count(m.number)) events.push_back({{"event", "marker_removed"}, {"number", m.number}});

    markers_ = markers;
    return events;
}

json SessionModel::snapshot() const
{
    json t = json::array(), m = json::array();
    for (const TrackInfo& x : tracks_) t.push_back(toJson(x));
    for (const MarkerInfo& x : markers_) m.push_back(toJson(x));
    return {{"event", "snapshot"}, {"tracks", t}, {"markers", m}};
}

} // namespace ptsl
