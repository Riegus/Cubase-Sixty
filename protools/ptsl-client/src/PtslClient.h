#pragma once
//
// A small synchronous client for Pro Tools' scripting service (PTSL): gRPC on localhost:31416, one RPC
// (SendGrpcRequest) that carries a command id and a JSON body each way. Built from PTSL.proto of Avid's SDK.

#include <nlohmann/json.hpp>

#include <memory>
#include <string>

namespace ptsl {

struct CommandResult {
    bool ok = false;               // the command completed
    bool unavailable = false;      // no PTSL server (Pro Tools not running, or PTSL not enabled)
    nlohmann::json body;           // response_body_json, parsed (null when empty)
    std::string error;             // response_error_json or the gRPC error, for the log
};

class PtslClient {
public:
    struct Options {
        std::string address = "localhost:31416";
        std::string companyName = "Cubase-Sixty";
        std::string applicationName = "Pro Tools-Sixty";
        // The PTSL client API version we speak; SDK 2025.10 by default.
        int version = 2025;
        int versionMinor = 10;
        int versionRevision = 0;
        int timeoutMs = 2000;
        int pageSize = 500;            // items per GetTrackList / GetMemoryLocations page
    };

    explicit PtslClient(Options options);
    ~PtslClient();

    // RegisterConnection; keeps the session id for later calls. False if Pro Tools is not reachable.
    bool connect(std::string* error = nullptr);
    bool connected() const { return !sessionId_.empty(); }
    const std::string& sessionId() const { return sessionId_; }

    // Runs one command. `commandId` is ptsl::CommandId as a number (see PTSL.proto), body may be null.
    CommandResult call(int commandId, const nlohmann::json& body = nullptr);

    // GetTrackList / GetMemoryLocations, following pagination until everything has been read.
    CommandResult getTrackList();
    CommandResult getMemoryLocations();

private:
    CommandResult paged(int commandId, nlohmann::json body, const char* listKey);

    Options options_;
    std::string sessionId_;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ptsl
