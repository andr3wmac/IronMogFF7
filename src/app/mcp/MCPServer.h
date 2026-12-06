#pragma once

#include "nlohmann/json_fwd.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace httplib
{
    class Server;
    struct Request;
    struct Response;
}

// A minimal, tools-only Model Context Protocol server over Streamable HTTP, bound to localhost.
//
// Responses are plain JSON (no SSE streams or sessions), which covers both protocol eras:
//  - Legacy (2025-03-26 to 2025-11-25) clients open with an initialize handshake.
//  - Modern (2026-07-28) clients are stateless and carry their protocol version in each request's _meta.
//
// Tool handlers run on the HTTP server's worker threads, never the GUI or game manager threads.
class MCPServer
{
public:
    struct ToolResult
    {
        std::string text;
        bool isError = false;
    };

    using ToolHandler = std::function<ToolResult(const nlohmann::json& arguments)>;

    MCPServer();
    ~MCPServer();

    // Info reported to clients. Instructions are optional and describe the server to the model.
    void setServerInfo(const std::string& name, const std::string& version, const std::string& instructions);

    // Tools must be registered before start(). inputSchema is a JSON Schema object describing the arguments.
    void registerTool(const std::string& name, const std::string& description, const nlohmann::json& inputSchema, ToolHandler handler);

    // Starts listening on 127.0.0.1:port at /mcp. Returns false if the port couldn't be bound.
    bool start(int port);

    // Stops the server and waits for in-flight requests to finish.
    void stop();

    bool isRunning() const { return running.load(); }
    int getPort() const { return port; }

private:
    struct Tool;

    void handlePost(const httplib::Request& request, httplib::Response& response);
    void handleToolsList(nlohmann::json& result);
    bool handleToolsCall(const nlohmann::json& params, nlohmann::json& result, std::string& errorMessage);

    std::string serverName;
    std::string serverVersion;
    std::string serverInstructions;
    std::vector<std::unique_ptr<Tool>> tools;

    std::unique_ptr<httplib::Server> server;
    std::thread listenThread;
    std::atomic<bool> running = false;
    int port = 0;
};
