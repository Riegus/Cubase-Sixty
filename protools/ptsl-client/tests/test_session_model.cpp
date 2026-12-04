// Unit tests for SessionModel: parsing PTSL's JSON and turning two polls into change events. No Pro Tools needed.

#include "SessionModel.h"

#include <cstdio>
#include <string>

using nlohmann::json;
using namespace ptsl;

static int failures = 0;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

static json track(const std::string& id, const std::string& name, int index, json attrs = json::object(),
                  const std::string& color = "#FF4A90E2", const char* type = "TT_Audio")
{
    return {{"id", id}, {"name", name}, {"index", index}, {"type", type}, {"color", color},
            {"track_attributes", attrs}};
}

static void testColours()
{
    CHECK(normaliseColor("#FF4A90E2") == "#4A90E2");
    CHECK(normaliseColor("#4a90e2") == "#4A90E2");
    CHECK(normaliseColor("ff4a90e2") == "#4A90E2");
    CHECK(normaliseColor("0x4A90E2") == "#4A90E2");
    CHECK(normaliseColor("") == "");
    CHECK(normaliseColor("#123") == "");
}

static void testParseTrack()
{
    json t = track("a1", "Kick", 1,
                   {{"is_selected", "TAState_SetExplicitly"}, {"is_hidden", "None"}, {"is_inactive", 1},
                    {"is_muted", true}, {"is_soloed", false}, {"is_record_enabled", true}});
    t["parent_folder_id"] = "f0";
    TrackInfo info = parseTrack(t);
    CHECK(info.id == "a1");
    CHECK(info.name == "Kick");
    CHECK(info.type == "Audio");
    CHECK(info.color == "#4A90E2");
    CHECK(info.parentFolderId == "f0");
    CHECK(info.selected);
    CHECK(!info.hidden);
    CHECK(!info.inactive);  // 1 = None
    CHECK(info.muted);
    CHECK(!info.soloed);
    CHECK(info.recordArmed);

    CHECK(parseTrack({{"type", "AudioTrack"}}).type == "Audio");
    CHECK(parseTrack({{"type", 5}}).type == "Vca");
    CHECK(parseTrack({{"type", "TType_Master"}}).type == "Master");
    CHECK(parseTrack({{"track_attributes", {{"is_selected", 3}}}}).selected);  // selected implicitly
}

static void testTrackListSortedByIndex()
{
    json resp = {{"track_list", {track("b", "Snare", 2), track("a", "Kick", 1)}}};
    auto list = parseTrackList(resp);
    CHECK(list.size() == 2);
    CHECK(list[0].name == "Kick");
    CHECK(list[1].name == "Snare");
    CHECK(parseTrackList(json::object()).empty());
}

static void testTrackDiff()
{
    SessionModel model;
    auto first = model.updateTracks(parseTrackList({{"track_list", {track("a", "Kick", 1), track("b", "Snare", 2)}}}));
    CHECK(first.size() == 3);  // two added + order
    CHECK(first[0]["event"] == "track_added");
    CHECK(first[2]["event"] == "track_order");

    // Nothing changed: no events.
    CHECK(model.updateTracks(model.tracks()).empty());

    // Rename + colour + mute on one track.
    auto changed = model.updateTracks(parseTrackList(
        {{"track_list", {track("a", "Kick In", 1, {{"is_muted", true}}, "#FFFF0000"), track("b", "Snare", 2)}}}));
    CHECK(changed.size() == 1);
    CHECK(changed[0]["event"] == "track_changed");
    CHECK(changed[0]["track"]["id"] == "a");
    CHECK((changed[0]["changed"] == json{"name", "color", "muted"}));

    // Swap order: no track_changed for the index alone, one track_order.
    auto moved = model.updateTracks(parseTrackList(
        {{"track_list", {track("b", "Snare", 1), track("a", "Kick In", 2, {{"is_muted", true}}, "#FFFF0000")}}}));
    CHECK(moved.size() == 1);
    CHECK(moved[0]["event"] == "track_order");
    CHECK((moved[0]["ids"] == json{"b", "a"}));

    // Remove one.
    auto removed = model.updateTracks(parseTrackList({{"track_list", {track("b", "Snare", 1)}}}));
    CHECK(removed.size() == 2);
    CHECK(removed[0]["event"] == "track_removed");
    CHECK(removed[0]["id"] == "a");
    CHECK(removed[1]["event"] == "track_order");
}

static void testMarkers()
{
    SessionModel model;
    json resp = {{"memory_locations",
                  {{{"number", 2}, {"name", "Chorus"}, {"start_time", "17|1|000"}},
                   {{"number", 1}, {"name", "Verse"}, {"start_time", "1|1|000"}, {"color_index", 4}}}}};
    auto list = parseMemoryLocations(resp);
    CHECK(list.size() == 2);
    CHECK(list[0].name == "Verse");
    CHECK(list[0].colorIndex == 4);

    auto added = model.updateMarkers(list);
    CHECK(added.size() == 2);
    CHECK(added[0]["event"] == "marker_added");

    list[1].name = "Chorus 1";
    auto changed = model.updateMarkers(list);
    CHECK(changed.size() == 1);
    CHECK(changed[0]["event"] == "marker_changed");
    CHECK((changed[0]["changed"] == json{"name"}));

    list.erase(list.begin());
    auto removed = model.updateMarkers(list);
    CHECK(removed.size() == 1);
    CHECK(removed[0]["event"] == "marker_removed");
    CHECK(removed[0]["number"] == 1);

    json snap = model.snapshot();
    CHECK(snap["markers"].size() == 1);
    CHECK(snap["tracks"].empty());
}

int main()
{
    testColours();
    testParseTrack();
    testTrackListSortedByIndex();
    testTrackDiff();
    testMarkers();
    if (failures) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("session model: all checks passed\n");
    return 0;
}
