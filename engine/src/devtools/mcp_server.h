#pragma once
// MCP "streamable HTTP" transport on 127.0.0.1. The HTTP thread never touches engine
// state: tool calls are queued and executed on the main thread by pump().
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

    // Call once per frame from the main thread.
    void pump(const ToolInvoker& executor);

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
};

} // namespace dangine::mcp
