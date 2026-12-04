// fake_ptsl_server: a stand-in for Pro Tools' PTSL service, to test ptsl_probe without Pro Tools.
//
//   fake_ptsl_server [--address host:port]     (default localhost:31417, so it never clashes with Pro Tools)
//
// It answers RegisterConnection, GetTrackList and GetMemoryLocations with a small scripted session that changes as
// it is polled: from the 3rd track-list poll "Kick" is renamed "Kick In" and turns red, from the 4th a track
// "Vox" is added and "Snare" is selected and muted. Pagination honours the client's limit, and every call after
// registration must carry the session id it was given. Responses mimic PTSL's JSON (enum names, "#AARRGGBB").

#include "PTSL.grpc.pb.h"

#include <grpcpp/grpcpp.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

using nlohmann::json;

namespace {

constexpr const char* kSession = "fake-session-0001";

json track(const char* id, const char* name, int index, const char* color, bool selected = false, bool muted = false)
{
    return {{"name", name},
            {"type", "TT_Audio"},
            {"id", id},
            {"index", index},
            {"color", color},
            {"track_attributes",
             {{"is_inactive", "TAState_None"},
              {"is_hidden", "TAState_None"},
              {"is_selected", selected ? "TAState_SetExplicitly" : "TAState_None"},
              {"is_muted", muted},
              {"is_soloed", false},
              {"is_record_enabled", false}}}};
}

json page(const json& all, const json& request, const char* key)
{
    const json pr = request.value("pagination_request", json::object());
    const int limit = std::max(1, pr.value("limit", 1000));
    const int offset = std::max(0, pr.value("offset", 0));
    json items = json::array();
    for (int i = offset; i < int(all.size()) && i < offset + limit; ++i) items.push_back(all[i]);
    return {{key, items}, {"pagination_response", {{"total", int(all.size())}, {"limit", limit}, {"offset", offset}}}};
}

class FakePtsl final : public ptsl::PTSL::Service {
public:
    grpc::Status SendGrpcRequest(grpc::ServerContext*, const ptsl::Request* request, ptsl::Response* response) override
    {
        const auto command = request->header().command();
        response->mutable_header()->set_command(command);
        response->mutable_header()->set_task_id(std::to_string(++tasks_));

        if (command != ptsl::CommandId::CId_RegisterConnection && request->header().session_id() != kSession)
            return fail(response, "wrong or missing session id");

        const json body = request->request_body_json().empty()
                              ? json::object()
                              : json::parse(request->request_body_json(), nullptr, false);
        if (body.is_discarded()) return fail(response, "request body is not JSON");

        json out;
        switch (command) {
        case ptsl::CommandId::CId_RegisterConnection:
            if (body.value("company_name", "").empty() || body.value("application_name", "").empty())
                return fail(response, "company_name and application_name are required");
            out = {{"session_id", kSession}};
            break;
        case ptsl::CommandId::CId_GetTrackList: {
            // Count a poll once per first page, so paging does not advance the script.
            const int poll = body.value("pagination_request", json::object()).value("offset", 0) == 0 ? ++trackPolls_
                                                                                                         : trackPolls_.load();
            json tracks = json::array();
            tracks.push_back(poll >= 3 ? track("1001", "Kick In", 1, "#FFFF0000") : track("1001", "Kick", 1, "#FF4A90E2"));
            tracks.push_back(track("1002", "Snare", 2, "#FF7ED321", poll >= 4, poll >= 4));
            tracks.push_back(track("1003", "Bass", 3, "#FFF5A623"));
            if (poll >= 4) tracks.push_back(track("1004", "Vox", 4, "#FFBD10E0"));
            out = page(tracks, body, "track_list");
            break;
        }
        case ptsl::CommandId::CId_GetMemoryLocations: {
            json markers = json::array(
                {{{"number", 1}, {"name", "Verse"}, {"start_time", "1|1|000"}, {"end_time", ""}, {"color_index", 3}},
                 {{"number", 2}, {"name", "Chorus"}, {"start_time", "17|1|000"}, {"end_time", ""}, {"color_index", 5}}});
            out = page(markers, body, "memory_locations");
            break;
        }
        default:
            return fail(response, "command not supported by the fake server");
        }
        response->mutable_header()->set_status(ptsl::TaskStatus::Completed);
        response->set_response_body_json(out.dump());
        return grpc::Status::OK;
    }

private:
    static grpc::Status fail(ptsl::Response* response, const std::string& message)
    {
        response->mutable_header()->set_status(ptsl::TaskStatus::Failed);
        response->set_response_error_json(json{{"errors", {{{"command_error_message", message}}}}}.dump());
        return grpc::Status::OK;
    }

    std::atomic<int> tasks_{0};
    std::atomic<int> trackPolls_{0};
};

} // namespace

int main(int argc, char** argv)
{
    std::string address = "localhost:31417";
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--address") && i + 1 < argc) address = argv[++i];

    FakePtsl service;
    grpc::ServerBuilder builder;
    builder.AddListeningPort(address, grpc::InsecureServerCredentials());
    builder.RegisterService(&service);
    std::unique_ptr<grpc::Server> server = builder.BuildAndStart();
    if (!server) {
        std::fprintf(stderr, "could not listen on %s\n", address.c_str());
        return 1;
    }
    std::fprintf(stderr, "fake PTSL server on %s\n", address.c_str());
    server->Wait();
    return 0;
}
