#include "PtslClient.h"

#include "PTSL.grpc.pb.h"

#include <grpcpp/grpcpp.h>

#include <algorithm>
#include <chrono>

using nlohmann::json;

namespace ptsl {

struct PtslClient::Impl {
    std::shared_ptr<grpc::Channel> channel;
    std::unique_ptr<ptsl::PTSL::Stub> stub;
};

PtslClient::PtslClient(Options options) : options_(std::move(options)), impl_(std::make_unique<Impl>())
{
    impl_->channel = grpc::CreateChannel(options_.address, grpc::InsecureChannelCredentials());
    impl_->stub = ptsl::PTSL::NewStub(impl_->channel);
}

PtslClient::~PtslClient() = default;

CommandResult PtslClient::call(int commandId, const json& body)
{
    ptsl::Request request;
    auto* header = request.mutable_header();
    header->set_command(static_cast<ptsl::CommandId>(commandId));
    header->set_session_id(sessionId_);
    header->set_version(options_.version);
    header->set_version_minor(options_.versionMinor);
    header->set_version_revision(options_.versionRevision);
    if (!body.is_null()) request.set_request_body_json(body.dump());

    grpc::ClientContext context;
    context.set_deadline(std::chrono::system_clock::now() + std::chrono::milliseconds(options_.timeoutMs));
    ptsl::Response response;
    grpc::Status status = impl_->stub->SendGrpcRequest(&context, request, &response);

    CommandResult result;
    if (!status.ok()) {
        result.unavailable = status.error_code() == grpc::StatusCode::UNAVAILABLE ||
                             status.error_code() == grpc::StatusCode::DEADLINE_EXCEEDED;
        result.error = "gRPC " + std::to_string(int(status.error_code())) + ": " + status.error_message();
        return result;
    }
    if (response.header().status() != ptsl::TaskStatus::Completed) {
        result.error = "status " + std::to_string(int(response.header().status())) + ": " +
                       response.response_error_json();
        return result;
    }
    result.ok = true;
    if (!response.response_body_json().empty()) {
        result.body = json::parse(response.response_body_json(), nullptr, false);
        if (result.body.is_discarded()) {
            result.ok = false;
            result.error = "response body is not JSON";
        }
    }
    return result;
}

bool PtslClient::connect(std::string* error)
{
    sessionId_.clear();
    CommandResult r = call(ptsl::CommandId::CId_RegisterConnection,
                           {{"company_name", options_.companyName}, {"application_name", options_.applicationName}});
    if (r.ok && r.body.is_object()) sessionId_ = r.body.value("session_id", "");
    if (sessionId_.empty() && error) *error = r.ok ? "no session id in the response" : r.error;
    return !sessionId_.empty();
}

CommandResult PtslClient::paged(int commandId, json body, const char* listKey)
{
    const int kPage = std::max(1, options_.pageSize);
    json all = json::array();
    CommandResult last;
    for (int offset = 0;;) {
        body["pagination_request"] = {{"limit", kPage}, {"offset", offset}};
        last = call(commandId, body);
        if (!last.ok) return last;
        const json page = last.body.is_object() ? last.body.value(listKey, json::array()) : json::array();
        for (const json& item : page) all.push_back(item);
        const json pr = last.body.is_object() ? last.body.value("pagination_response", json::object()) : json::object();
        const int total = pr.value("total", 0);
        offset += int(page.size());
        if (page.empty() || offset >= total) break;
    }
    last.body = json::object();
    last.body[listKey] = all;
    return last;
}

CommandResult PtslClient::getTrackList()
{
    // All tracks, hidden ones included: the surface decides what to show.
    json body = {{"page_limit", options_.pageSize},
                 {"track_filter_list", json::array({{{"filter", "All"}, {"is_inverted", false}}})}};
    return paged(ptsl::CommandId::CId_GetTrackList, body, "track_list");
}

CommandResult PtslClient::getMemoryLocations()
{
    return paged(ptsl::CommandId::CId_GetMemoryLocations, json::object(), "memory_locations");
}

} // namespace ptsl
