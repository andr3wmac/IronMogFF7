#include "app/App.h"
#include "LiveModFF7Core/game/MemoryOffsets.h"
#include "LiveModFF7Core/utilities/Logging.h"
#include "nlohmann/json.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

using json = nlohmann::json;
using ToolResult = MCPServer::ToolResult;

// Tool handlers run on the MCP server's worker threads. Anything that touches the game goes through
// runOnGameThread so it runs on the manager thread, between updates, like the rest of the mod.

namespace
{
    // PS1 main RAM. Tools take offsets into it, KSEG0 addresses (0x80xxxxxx) are translated.
    const uint64_t RAMSize   = 0x200000;
    const uint64_t KSEG0Base = 0x80000000;

    // Largest single read or write, to keep responses a sensible size.
    const uint64_t MaxTransferSize = 0x1000;

    // The manager thread updates every 1 to 17ms, so this only trips if it's stuck.
    const std::chrono::milliseconds GameCallTimeout(2000);

    // Where dump_memory writes, relative to LiveMod's working directory.
    const char* DumpFolder = "captures/ram";

    const char* NotConnectedMessage = "LiveMod isn't connected to the emulator. Connect from LiveMod's Setup panel first.";

    // Indexed by character ID.
    const char* CharacterNames[] = { "Cloud", "Barret", "Tifa", "Aeris", "Red XIII", "Yuffie", "Cait Sith", "Vincent", "Cid", "Young Cloud", "Sephiroth" };

    ToolResult toolText(const std::string& text)
    {
        return { text, false };
    }

    ToolResult toolJSON(const json& value)
    {
        // Replace invalid UTF-8 rather than aborting, exceptions are off.
        return { value.dump(2, ' ', false, json::error_handler_t::replace), false };
    }

    ToolResult toolError(const std::string& message)
    {
        return { message, true };
    }

    json makeSchema(const char* text)
    {
        json schema = json::parse(text, nullptr, false);
        if (schema.is_discarded())
        {
            LOG("MCP tool schema failed to parse: %s", text);
            return json::parse(R"({"type": "object"})");
        }
        return schema;
    }

    // Runs fn on the manager thread and waits for its result. Returns nothing if the game isn't connected.
    // The call's state is shared with the queued action, so a call that times out and runs later can't
    // touch this stack frame.
    std::optional<ToolResult> runOnGameThread(App& app, std::function<ToolResult(GameManager&)> fn)
    {
        struct PendingCall
        {
            std::mutex mutex;
            std::condition_variable finished;
            bool done = false;
            ToolResult result;
        };

        std::shared_ptr<PendingCall> call = std::make_shared<PendingCall>();
        bool queued = app.queueGameAction([call, fn = std::move(fn)](GameManager& game)
        {
            ToolResult result = fn(game);

            std::lock_guard<std::mutex> lock(call->mutex);
            call->result = std::move(result);
            call->done = true;
            call->finished.notify_one();
        });

        if (!queued)
        {
            return std::nullopt;
        }

        std::unique_lock<std::mutex> lock(call->mutex);
        if (!call->finished.wait_for(lock, GameCallTimeout, [&call]() { return call->done; }))
        {
            return toolError("Timed out waiting for LiveMod's game thread.");
        }
        return call->result;
    }

    int getHexDigit(char c)
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    // Reads an unsigned integer argument given as a number, or as a hex ("0x9C6D8") or decimal string.
    bool getUInt(const json& arguments, const char* key, uint64_t& out)
    {
        json::const_iterator it = arguments.find(key);
        if (it == arguments.end())
        {
            return false;
        }

        if (it->is_number_unsigned())
        {
            out = it->get<uint64_t>();
            return true;
        }

        if (it->is_number_integer())
        {
            int64_t value = it->get<int64_t>();
            if (value < 0)
            {
                return false;
            }
            out = (uint64_t)value;
            return true;
        }

        if (!it->is_string())
        {
            return false;
        }

        const std::string& text = it->get_ref<const std::string&>();
        uint64_t base = 10;
        size_t start = 0;
        if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        {
            base = 16;
            start = 2;
        }

        if (start >= text.size())
        {
            return false;
        }

        uint64_t value = 0;
        for (size_t i = start; i < text.size(); ++i)
        {
            int digit = getHexDigit(text[i]);
            if (digit < 0 || (uint64_t)digit >= base || value > (UINT64_MAX - digit) / base)
            {
                return false;
            }
            value = value * base + digit;
        }

        out = value;
        return true;
    }

    // Parses hex bytes such as "64 00 FF" or "6400ff". Whitespace is ignored.
    bool parseHexBytes(const std::string& text, std::vector<uint8_t>& out)
    {
        out.clear();
        int high = -1;
        for (char c : text)
        {
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
            {
                continue;
            }

            int digit = getHexDigit(c);
            if (digit < 0)
            {
                return false;
            }

            if (high < 0)
            {
                high = digit;
            }
            else
            {
                out.push_back((uint8_t)((high << 4) | digit));
                high = -1;
            }
        }

        // An odd number of digits means a byte was cut in half.
        return high < 0 && !out.empty();
    }

    std::string formatAddress(uint64_t address)
    {
        char buffer[24];
        snprintf(buffer, sizeof(buffer), "0x%06llX", (unsigned long long)address);
        return buffer;
    }

    // Translates a KSEG0 address and checks the range lies inside RAM. Emulator memory access isn't
    // bounds checked, so this is what keeps a bad address from reading or writing outside the PS1's RAM.
    bool resolveRange(uint64_t address, uint64_t length, uint32_t& offset, std::string& error)
    {
        if (address >= KSEG0Base && address < KSEG0Base + RAMSize)
        {
            address -= KSEG0Base;
        }

        if (address >= RAMSize || length > RAMSize - address)
        {
            error = "Range " + formatAddress(address) + " + " + std::to_string(length) + " bytes is outside the PS1's RAM (0x000000 to 0x1FFFFF).";
            return false;
        }

        offset = (uint32_t)address;
        return true;
    }

    // 16 bytes per line, each prefixed with its address.
    std::string formatHexDump(uint32_t offset, const std::vector<uint8_t>& data)
    {
        std::string text;
        char buffer[16];
        for (size_t i = 0; i < data.size(); ++i)
        {
            if (i % 16 == 0)
            {
                if (i > 0)
                {
                    text += '\n';
                }
                text += formatAddress(offset + i) + ":";
            }

            snprintf(buffer, sizeof(buffer), " %02X", data[i]);
            text += buffer;
        }
        return text;
    }

    // A dump file name is a plain name inside the dump folder: letters, digits, '-', '_' and '.', and no
    // leading '.', so it can't name a path elsewhere. Adds ".bin" when there's no extension.
    bool makeDumpFileName(const std::string& name, std::string& out)
    {
        if (name.empty() || name.size() > 100 || name[0] == '.')
        {
            return false;
        }
        for (char c : name)
        {
            bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
            if (!plain)
            {
                return false;
            }
        }
        out = name.find('.') == std::string::npos ? name + ".bin" : name;
        return true;
    }

    std::string makeDefaultDumpName()
    {
        std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);
        char buffer[40];
        std::strftime(buffer, sizeof(buffer), "ram_%Y%m%d_%H%M%S.bin", &local);
        return buffer;
    }

    const char* getVersionName(GameVersion version)
    {
        switch (version)
        {
            case GameVersion::PlayStationUS:                   return "PlayStation US";
            case GameVersion::PlayStationUS_CSR_0_13_0:        return "CSR 0.13.0";
            case GameVersion::PlayStationUS_CSR_0_14_3:        return "CSR 0.14.3";
            case GameVersion::PlayStationUS_CSRPlus_0_3_0:     return "CSR+ 0.3.0";
            case GameVersion::PlayStationUS_CSRHighwind_0_5_7: return "CSR Highwind 0.5.7";
            default:                                           return "Unknown";
        }
    }

    const char* getStateName(GameManager::GameState state)
    {
        switch (state)
        {
            case GameManager::GameState::BootScreen:   return "Boot Screen";
            case GameManager::GameState::MainMenuCold: return "Main Menu (Cold)";
            case GameManager::GameState::MainMenuWarm: return "Main Menu (Warm)";
            case GameManager::GameState::InGame:       return "In Game";
            default:                                   return "Unknown";
        }
    }

    const char* getModuleName(uint8_t module)
    {
        switch (module)
        {
            case GameModule::None:          return "None";
            case GameModule::Field:         return "Field";
            case GameModule::Battle:        return "Battle";
            case GameModule::World:         return "World Map";
            case GameModule::Menu:          return "Menu";
            case GameModule::Motorbike:     return "Motorbike";
            case GameModule::ChocoboRacing: return "Chocobo Racing";
            case GameModule::Snowboarding1: return "Snowboarding";
            case GameModule::FortCondor:    return "Fort Condor";
            case GameModule::Submarine:     return "Submarine";
            case GameModule::Snowboarding2: return "Snowboarding";
            default:                        return "Unknown";
        }
    }
}

void App::registerMCPTools()
{
    char version[32];
    snprintf(version, sizeof(version), "%d.%d.%d", APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH);

    mcpServer.setServerInfo("livemod-ff7", version,
        "Tools for a live game of Final Fantasy VII (PlayStation 1) running in an emulator, through LiveMod's "
        "connection to it. Memory addresses are offsets into the PS1's 2MB of main RAM (0x000000 to 0x1FFFFF), "
        "KSEG0 addresses (0x80000000 to 0x801FFFFF) are translated. Values are little-endian. Writes change the "
        "running game immediately.");

    mcpServer.registerTool("get_game_status",
        "Returns LiveMod's connection status and, when connected, the game's version, state, emulator pause state, "
        "and randomizer seed. In game it also returns the current module, field ID, game moment (story progress), "
        "battle and menu flags, and the party.",
        makeSchema(R"({"type": "object", "properties": {}, "additionalProperties": false})"),
        [this](const json&) -> ToolResult
        {
            const std::string connection = getConnectionStatus();
            std::optional<ToolResult> result = runOnGameThread(*this, [connection](GameManager& game) -> ToolResult
            {
                char seed[16];
                snprintf(seed, sizeof(seed), "%08X", game.getSeed());

                GameManager::GameState state = game.getState();

                json status = json::object();
                status["connected"] = true;
                status["connection"] = connection;
                status["gameVersion"] = getVersionName(game.getGameVersion());
                status["state"] = getStateName(state);
                status["emulatorPaused"] = game.isPaused();
                status["seed"] = seed;

                if (state == GameManager::GameState::InGame)
                {
                    uint8_t module = game.getGameModule();
                    status["module"] = getModuleName(module);
                    status["moduleID"] = module;
                    status["fieldID"] = game.getFieldID();
                    status["gameMoment"] = game.getGameMoment();
                    status["inBattle"] = game.inBattle();
                    status["inMenu"] = game.inMenu();

                    json party = json::array();
                    for (uint8_t characterID : game.getPartyIDs())
                    {
                        if (characterID == 0xFF)
                        {
                            party.push_back(nullptr);
                            continue;
                        }

                        json member = json::object();
                        member["id"] = characterID;
                        member["name"] = characterID < std::size(CharacterNames) ? CharacterNames[characterID] : "Unknown";
                        party.push_back(member);
                    }
                    status["party"] = party;
                }

                return toolJSON(status);
            });

            if (!result.has_value())
            {
                json status = json::object();
                status["connected"] = false;
                status["connection"] = connection;
                return toolJSON(status);
            }
            return *result;
        });

    mcpServer.registerTool("read_memory",
        "Reads bytes from the PS1's main RAM and returns them as a hex dump, 16 bytes per line.",
        makeSchema(R"({
            "type": "object",
            "properties": {
                "address": { "type": ["string", "integer"], "description": "RAM offset, as a hex string like \"0x9C6D8\" or an integer." },
                "length": { "type": "integer", "minimum": 1, "maximum": 4096, "description": "Number of bytes to read." }
            },
            "required": ["address", "length"],
            "additionalProperties": false
        })"),
        [this](const json& arguments) -> ToolResult
        {
            uint64_t address = 0;
            uint64_t length = 0;
            if (!getUInt(arguments, "address", address))
            {
                return toolError("address must be an integer or a hex string like \"0x9C6D8\".");
            }
            if (!getUInt(arguments, "length", length) || length == 0 || length > MaxTransferSize)
            {
                return toolError("length must be between 1 and 4096.");
            }

            uint32_t offset = 0;
            std::string error;
            if (!resolveRange(address, length, offset, error))
            {
                return toolError(error);
            }

            std::optional<ToolResult> result = runOnGameThread(*this, [offset, length](GameManager& game) -> ToolResult
            {
                std::vector<uint8_t> data((size_t)length);
                if (!game.read(offset, data.size(), data.data()))
                {
                    return toolError("Failed to read emulator memory.");
                }
                return toolText(formatHexDump(offset, data));
            });
            return result.has_value() ? *result : toolError(NotConnectedMessage);
        });

    mcpServer.registerTool("dump_memory",
        "Saves a range of the PS1's main RAM to a raw binary file for offline analysis, such as disassembly or "
        "pattern searches over large areas. Defaults to all 2MB, in which case file offsets equal RAM offsets. "
        "The range is read in one step between LiveMod's updates. Returns the file's absolute path and the module, "
        "field and frame it was taken at.",
        makeSchema(R"({
            "type": "object",
            "properties": {
                "address": { "type": ["string", "integer"], "description": "RAM offset to start at, as a hex string like \"0x9C6D8\" or an integer. Defaults to 0." },
                "length": { "type": "integer", "minimum": 1, "maximum": 2097152, "description": "Number of bytes to save. Defaults to the rest of RAM." },
                "name": { "type": "string", "description": "File name, letters, digits, '-', '_' and '.' only. Saved in LiveMod's captures/ram folder. \".bin\" is added if there's no extension. Defaults to a timestamped name. An existing file is replaced." }
            },
            "additionalProperties": false
        })"),
        [this](const json& arguments) -> ToolResult
        {
            uint64_t address = 0;
            if (arguments.contains("address") && !getUInt(arguments, "address", address))
            {
                return toolError("address must be an integer or a hex string like \"0x9C6D8\".");
            }
            if (address >= KSEG0Base && address < KSEG0Base + RAMSize)
            {
                address -= KSEG0Base;
            }

            uint64_t length = address < RAMSize ? RAMSize - address : 0;
            if (arguments.contains("length") && (!getUInt(arguments, "length", length) || length == 0))
            {
                return toolError("length must be between 1 and 2097152.");
            }

            uint32_t offset = 0;
            std::string error;
            if (!resolveRange(address, length, offset, error))
            {
                return toolError(error);
            }

            std::string fileName = makeDefaultDumpName();
            json::const_iterator nameArgument = arguments.find("name");
            if (nameArgument != arguments.end() && (!nameArgument->is_string() || !makeDumpFileName(nameArgument->get_ref<const std::string&>(), fileName)))
            {
                return toolError("name must be a plain file name of letters, digits, '-', '_' and '.', not starting with '.'.");
            }

            // Read on the game thread, write the file here so the game thread isn't held up by the disk.
            std::shared_ptr<std::vector<uint8_t>> data = std::make_shared<std::vector<uint8_t>>((size_t)length);
            std::shared_ptr<json> info = std::make_shared<json>(json::object());
            std::optional<ToolResult> result = runOnGameThread(*this, [offset, data, info](GameManager& game) -> ToolResult
            {
                if (!game.read(offset, data->size(), data->data()))
                {
                    return toolError("Failed to read emulator memory.");
                }

                (*info)["emulatorPaused"] = game.isPaused();
                (*info)["frameNumber"] = game.read<uint32_t>(GameOffsets::FrameNumber);
                if (game.getState() == GameManager::GameState::InGame)
                {
                    (*info)["module"] = getModuleName(game.getGameModule());
                    (*info)["fieldID"] = game.getFieldID();
                }
                return toolText("");
            });
            if (!result.has_value())
            {
                return toolError(NotConnectedMessage);
            }
            if (result->isError)
            {
                return *result;
            }

            std::error_code fileError;
            std::filesystem::path folder = std::filesystem::absolute(DumpFolder, fileError);
            std::filesystem::create_directories(folder, fileError);
            std::filesystem::path path = folder / fileName;
            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            file.write((const char*)data->data(), (std::streamsize)data->size());
            file.close();
            if (!file)
            {
                return toolError("Failed to write " + path.string() + ".");
            }

            json response = *info;
            response["path"] = path.string();
            response["address"] = formatAddress(offset);
            response["length"] = length;
            return toolJSON(response);
        });

    mcpServer.registerTool("write_memory",
        "Writes bytes to the PS1's main RAM. The change takes effect in the running game immediately.",
        makeSchema(R"({
            "type": "object",
            "properties": {
                "address": { "type": ["string", "integer"], "description": "RAM offset, as a hex string like \"0x9C6D8\" or an integer." },
                "data": { "type": "string", "description": "Hex bytes in memory order, like \"64 00 FF\". Whitespace is ignored. Up to 4096 bytes." }
            },
            "required": ["address", "data"],
            "additionalProperties": false
        })"),
        [this](const json& arguments) -> ToolResult
        {
            uint64_t address = 0;
            if (!getUInt(arguments, "address", address))
            {
                return toolError("address must be an integer or a hex string like \"0x9C6D8\".");
            }

            json::const_iterator dataArgument = arguments.find("data");
            std::vector<uint8_t> data;
            if (dataArgument == arguments.end() || !dataArgument->is_string() || !parseHexBytes(dataArgument->get_ref<const std::string&>(), data))
            {
                return toolError("data must be a string of hex bytes like \"64 00 FF\".");
            }
            if (data.size() > MaxTransferSize)
            {
                return toolError("data can be at most 4096 bytes.");
            }

            uint32_t offset = 0;
            std::string error;
            if (!resolveRange(address, data.size(), offset, error))
            {
                return toolError(error);
            }

            std::optional<ToolResult> result = runOnGameThread(*this, [offset, data](GameManager& game) mutable -> ToolResult
            {
                game.write(offset, data.data(), data.size());
                return toolText("Wrote " + std::to_string(data.size()) + " bytes at " + formatAddress(offset) + ".");
            });
            return result.has_value() ? *result : toolError(NotConnectedMessage);
        });
}
