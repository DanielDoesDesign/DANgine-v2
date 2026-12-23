#pragma once
// MCP "streamable HTTP" transport on 127.0.0.1. The HTTP thread never touches engine
// state: tool calls are queued and handed to the main thread by pump(). A tool may reply
// immediately or later (e.g. a script that runs over many frames).
#include "devtools/mcp_protocol.h"

#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <thread>

namespace httplib {
class Server;
}

namespace dangine::mcp {

class Server {
public:
    Server();
    ~Server();

    // `tools` are executed on the main thread via pump(executor).
    bool start(int port, std::vector<ToolDef> tools);
    void stop();
    bool running() const { return running_; }

    using Reply = std::function<void(json result)>;
    using AsyncInvoker = std::function<void(const std::string& name, const json& arguments, Reply reply)>;

    // Call once per frame from the main thread. Each reply must be called exactly once.
    void pump(const AsyncInvoker& executor);

private:
    struct Job {
        std::string name;
        json arguments;
        std::promise<json> result;
    };

    json enqueue(const std::string& name, const json& arguments); // HTTP thread

    std::unique_ptr<httplib::Server> http_;
    std::unique_ptr<Protocol> protocol_;
    std::thread thread_;
    std::mutex mutex_;
    std::deque<std::shared_ptr<Job>> jobs_;
    bool running_ = false;
    bool stopping_ = false;
};

} // namespace dangine::mcp
