// httplib pulls in winsock2.h, which has to come before anything that includes windows.h.
#include "cpp-httplib/httplib.h"

#include "app/mcp/MCPServer.h"
#include "LiveModFF7Core/utilities/Logging.h"
#include "nlohmann/json.hpp"

using json = nlohmann::json;

// Exceptions are off, so nlohmann aborts on misuse instead of throwing. Everything below only touches
// members it has type checked first, and never calls at(), value(), or get<T>() on unchecked input.

struct MCPServer::Tool
{
    std::string name;
    std::string description;
    json inputSchema;
    ToolHandler handler;
};

namespace
{
    // The stateless protocol revision. Requests in this era carry their version in params._meta.
    const char* ModernProtocolVersion = "2026-07-28";

    // Handshake era revisions, newest first. An initialize asking for anything else gets the newest.
    const char* LegacyProtocolVersions[] = { "2025-11-25", "2025-06-18", "2025-03-26" };

    const char* ProtocolVersionMetaKey = "io.modelcontextprotocol/protocolVersion";
    const char* ServerInfoMetaKey      = "io.modelcontextprotocol/serverInfo";

    // JSON-RPC and MCP error codes.
    const int ParseError         = -32700;
    const int InvalidRequest     = -32600;
    const int MethodNotFound     = -32601;
    const int InvalidParams      = -32602;
    const int HeaderMismatch     = -32020;
    const int UnsupportedVersion = -32022;

    // Tool arguments are small, so this is generous.
    const size_t MaxRequestSize = 1024 * 1024;

    bool isLegacyVersion(const std::string& version)
    {
        for (const char* legacyVersion : LegacyProtocolVersions)
        {
            if (version == legacyVersion)
            {
                return true;
            }
        }
        return false;
    }

    bool isSupportedVersion(const std::string& version)
    {
        return version == ModernProtocolVersion || isLegacyVersion(version);
    }

    json getSupportedVersions()
    {
        json versions = json::array();
        versions.push_back(ModernProtocolVersion);
        for (const char* legacyVersion : LegacyProtocolVersions)
        {
            versions.push_back(legacyVersion);
        }
        return versions;
    }

    // Use this instead of dump(). By default dump() aborts on invalid UTF-8, which game text can easily contain.
    std::string toString(const json& value)
    {
        return value.dump(-1, ' ', false, json::error_handler_t::replace);
    }

    // Returns the member, or nullptr if value isn't an object or doesn't have it.
    const json* findMember(const json& value, const char* key)
    {
        if (!value.is_object())
        {
            return nullptr;
        }

        json::const_iterator it = value.find(key);
        return it != value.end() ? &(*it) : nullptr;
    }

    std::string getString(const json& value, const char* key)
    {
        const json* member = findMember(value, key);
        return (member != nullptr && member->is_string()) ? member->get<std::string>() : std::string();
    }

    // Browsers send an Origin header, and a web page from another site must never reach the server
    // (DNS rebinding). Other clients don't send one.
    bool isOriginAllowed(const std::string& origin)
    {
        if (origin.empty())
        {
            return true;
        }

        size_t hostStart = origin.find("://");
        if (hostStart == std::string::npos || hostStart + 3 >= origin.size())
        {
            return false;
        }
        hostStart += 3;

        std::string host;
        if (origin[hostStart] == '[')
        {
            size_t hostEnd = origin.find(']', hostStart);
            if (hostEnd == std::string::npos)
            {
                return false;
            }
            host = origin.substr(hostStart, hostEnd - hostStart + 1);
        }
        else
        {
            size_t hostEnd = origin.find_first_of(":/", hostStart);
            host = origin.substr(hostStart, hostEnd == std::string::npos ? std::string::npos : hostEnd - hostStart);
        }

        return host == "localhost" || host == "127.0.0.1" || host == "[::1]";
    }

    json makeError(const json& id, int code, const std::string& message)
    {
        json error = json::object();
        error["code"] = code;
        error["message"] = message;

        json response = json::object();
        response["jsonrpc"] = "2.0";
        response["id"] = id;
        response["error"] = error;
        return response;
    }

    // Modern clients expect an HTTP status that matches the error. Legacy clients treat any non-2xx as a
    // transport failure, so errors about a valid request go to them as 200 with the JSON-RPC error inside.
    int getErrorStatus(int code, bool modern)
    {
        if (code == MethodNotFound)
        {
            return modern ? 404 : 200;
        }
        if (code == InvalidParams)
        {
            return modern ? 400 : 200;
        }
        return 400;
    }

    void sendJSON(httplib::Response& response, int status, const json& body)
    {
        response.status = status;
        response.set_content(toString(body), "application/json");
    }
}

MCPServer::MCPServer() = default;

MCPServer::~MCPServer()
{
    stop();
}

void MCPServer::setServerInfo(const std::string& name, const std::string& version, const std::string& instructions)
{
    serverName = name;
    serverVersion = version;
    serverInstructions = instructions;
}

void MCPServer::registerTool(const std::string& name, const std::string& description, const json& inputSchema, ToolHandler handler)
{
    std::unique_ptr<Tool> tool = std::make_unique<Tool>();
    tool->name = name;
    tool->description = description;
    tool->inputSchema = inputSchema;
    tool->handler = std::move(handler);
    tools.push_back(std::move(tool));
}

bool MCPServer::start(int newPort)
{
    stop();

    server = std::make_unique<httplib::Server>();
    server->set_payload_max_length(MaxRequestSize);

#ifdef _WIN32
    // httplib sets SO_REUSEADDR, which on Windows lets a second process bind a port that's already in use.
    // Asking for exclusive use makes start() fail instead, so a second copy of the app can't steal requests.
    server->set_socket_options([](socket_t sock)
    {
        int enable = 1;
        setsockopt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&enable), sizeof(enable));
    });
#endif

    server->Post("/mcp", [this](const httplib::Request& request, httplib::Response& response)
    {
        handlePost(request, response);
    });

    // There are no server to client streams or sessions to open or close.
    auto methodNotAllowed = [](const httplib::Request&, httplib::Response& response)
    {
        response.status = 405;
        response.set_header("Allow", "POST");
    };
    server->Get("/mcp", methodNotAllowed);
    server->Delete("/mcp", methodNotAllowed);

    if (!server->bind_to_port("127.0.0.1", newPort))
    {
        LOG("MCP server failed to bind to port %d.", newPort);
        server.reset();
        return false;
    }

    port = newPort;
    running = true;
    listenThread = std::thread([this]()
    {
        server->listen_after_bind();
        running = false;
    });

    // stop() is a no-op until the server is listening, so don't return until it is.
    server->wait_until_ready();

    LOG("MCP server listening on http://127.0.0.1:%d/mcp", port);
    return true;
}

void MCPServer::stop()
{
    if (server == nullptr)
    {
        return;
    }

    server->stop();
    if (listenThread.joinable())
    {
        listenThread.join();
    }
    server.reset();
    running = false;

    LOG("MCP server stopped.");
}

void MCPServer::handlePost(const httplib::Request& request, httplib::Response& response)
{
    if (!isOriginAllowed(request.get_header_value("Origin")))
    {
        sendJSON(response, 403, makeError(nullptr, InvalidRequest, "Origin not allowed."));
        return;
    }

    json message = json::parse(request.body, nullptr, false);
    if (message.is_discarded())
    {
        sendJSON(response, 400, makeError(nullptr, ParseError, "Parse error."));
        return;
    }

    // Batches were only ever allowed by 2025-03-26 and no client we care about sends them.
    if (!message.is_object())
    {
        sendJSON(response, 400, makeError(nullptr, InvalidRequest, "Expected a single JSON-RPC message."));
        return;
    }

    const json* idMember = findMember(message, "id");
    const json* methodMember = findMember(message, "method");
    if (methodMember == nullptr || !methodMember->is_string())
    {
        // A client response to a server request. We never send any, so just acknowledge it.
        if (idMember != nullptr && (findMember(message, "result") != nullptr || findMember(message, "error") != nullptr))
        {
            response.status = 202;
            return;
        }

        sendJSON(response, 400, makeError(nullptr, InvalidRequest, "Missing method."));
        return;
    }

    // Notifications (notifications/initialized, notifications/cancelled, ...) need nothing from a tools-only server.
    if (idMember == nullptr)
    {
        response.status = 202;
        return;
    }

    const json id = *idMember;
    const std::string method = methodMember->get<std::string>();

    json params = json::object();
    if (const json* paramsMember = findMember(message, "params"))
    {
        if (!paramsMember->is_object())
        {
            sendJSON(response, 400, makeError(id, InvalidParams, "params must be an object."));
            return;
        }
        params = *paramsMember;
    }

    // Modern requests carry their protocol version in _meta. Legacy requests only have the header,
    // which is absent on initialize and optional for older clients.
    std::string metaVersion;
    if (const json* meta = findMember(params, "_meta"))
    {
        metaVersion = getString(*meta, ProtocolVersionMetaKey);
    }
    const bool modern = !metaVersion.empty();
    const std::string headerVersion = request.get_header_value("MCP-Protocol-Version");
    const std::string requestedVersion = modern ? metaVersion : headerVersion;

    auto sendError = [&](int code, const std::string& errorMessage)
    {
        sendJSON(response, getErrorStatus(code, modern), makeError(id, code, errorMessage));
    };

    if (!requestedVersion.empty() && !isSupportedVersion(requestedVersion))
    {
        json error = makeError(id, UnsupportedVersion, "Unsupported protocol version");
        error["error"]["data"]["supported"] = getSupportedVersions();
        error["error"]["data"]["requested"] = requestedVersion;
        sendJSON(response, 400, error);
        return;
    }

    // The routing headers are required for modern clients, but we only reject them when they disagree with the
    // body. Being lenient about missing ones costs nothing on localhost and keeps older clients working.
    if (modern && !headerVersion.empty() && headerVersion != metaVersion)
    {
        sendError(HeaderMismatch, "Header mismatch: MCP-Protocol-Version doesn't match the request.");
        return;
    }

    const std::string headerMethod = request.get_header_value("Mcp-Method");
    if (!headerMethod.empty() && headerMethod != method)
    {
        sendError(HeaderMismatch, "Header mismatch: Mcp-Method doesn't match the request.");
        return;
    }

    // Non-ASCII names arrive base64 encoded. Ours are all ASCII, so encoded values are left unchecked.
    const std::string headerName = request.get_header_value("Mcp-Name");
    if (method == "tools/call" && !headerName.empty() && headerName.rfind("=?base64?", 0) != 0 && headerName != getString(params, "name"))
    {
        sendError(HeaderMismatch, "Header mismatch: Mcp-Name doesn't match the request.");
        return;
    }

    json serverInfo = json::object();
    serverInfo["name"] = serverName;
    serverInfo["version"] = serverVersion;

    json capabilities = json::object();
    capabilities["tools"] = json::object();

    json result = json::object();
    if (method == "initialize")
    {
        std::string clientVersion = getString(params, "protocolVersion");
        result["protocolVersion"] = isLegacyVersion(clientVersion) ? clientVersion : LegacyProtocolVersions[0];
        result["capabilities"] = capabilities;
        result["serverInfo"] = serverInfo;
        if (!serverInstructions.empty())
        {
            result["instructions"] = serverInstructions;
        }
    }
    else if (method == "server/discover")
    {
        result["supportedVersions"] = getSupportedVersions();
        result["capabilities"] = capabilities;
        if (!serverInstructions.empty())
        {
            result["instructions"] = serverInstructions;
        }
    }
    else if (method == "ping")
    {
        // Empty result.
    }
    else if (method == "tools/list")
    {
        handleToolsList(result);
    }
    else if (method == "tools/call")
    {
        std::string errorMessage;
        if (!handleToolsCall(params, result, errorMessage))
        {
            sendError(InvalidParams, errorMessage);
            return;
        }
    }
    else
    {
        sendError(MethodNotFound, "Method not found: " + method);
        return;
    }

    if (modern)
    {
        result["resultType"] = "complete";
        result["_meta"][ServerInfoMetaKey] = serverInfo;
    }

    json reply = json::object();
    reply["jsonrpc"] = "2.0";
    reply["id"] = id;
    reply["result"] = result;
    sendJSON(response, 200, reply);
}

void MCPServer::handleToolsList(json& result)
{
    json toolList = json::array();
    for (const std::unique_ptr<Tool>& tool : tools)
    {
        json entry = json::object();
        entry["name"] = tool->name;
        entry["description"] = tool->description;
        entry["inputSchema"] = tool->inputSchema;
        toolList.push_back(entry);
    }
    result["tools"] = toolList;
}

bool MCPServer::handleToolsCall(const json& params, json& result, std::string& errorMessage)
{
    const std::string name = getString(params, "name");
    if (name.empty())
    {
        errorMessage = "Missing tool name.";
        return false;
    }

    const Tool* tool = nullptr;
    for (const std::unique_ptr<Tool>& candidate : tools)
    {
        if (candidate->name == name)
        {
            tool = candidate.get();
            break;
        }
    }

    if (tool == nullptr)
    {
        errorMessage = "Unknown tool: " + name;
        return false;
    }

    json arguments = json::object();
    if (const json* argumentsMember = findMember(params, "arguments"))
    {
        if (!argumentsMember->is_object())
        {
            errorMessage = "arguments must be an object.";
            return false;
        }
        arguments = *argumentsMember;
    }

    LOG("MCP tool call: %s %s", name.c_str(), toString(arguments).c_str());
    ToolResult toolResult = tool->handler(arguments);

    json content = json::object();
    content["type"] = "text";
    content["text"] = toolResult.text;

    result["content"] = json::array({ content });
    result["isError"] = toolResult.isError;
    return true;
}
