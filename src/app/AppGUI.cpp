#include "App.h"
#include "AppFrame/AppFrame.h"
#include "AppFrame/IconsFontAwesome5.h"
#include "LiveModFF7Core/game/GameData.h"
#include "LiveModFF7Core/game/MemoryOffsets.h"
#include "LiveModFF7Core/tools/MemorySearch.h"
#include "LiveModFF7Core/utilities/Logging.h"
#include "LiveModFF7Core/utilities/Platform.h"
#include "LiveModFF7Core/utilities/Utilities.h"
#include "mods/Mod.h"

#include <algorithm>
#include <map>
#include <unordered_map>
#include <vector>

static const char* emulators[]{ "DuckStation", "BizHawk", "Custom" };
static const char* attemptsDisplayModes[]{ "Automatic", "Attempts", "Game Overs", "Disabled"};

static ImColor dotRed(1.0f, 0.0f, 0.0f, 1.0f);
static ImColor dotYellow(1.0f, 1.0f, 0.0f, 1.0f);
static ImColor dotGreen(0.0f, 1.0f, 0.0f, 1.0f);

using GUI = AppFrame::GUI;

void App::draw()
{
#if _DEBUG
    showDebugTab = true;
#endif

    ImGui::Begin("LiveModFF7", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_MenuBar);
    {
        drawMenuBar();
        drawHeader();

        if (ImGui::BeginTabBar("##tabBar"))
        {
            if (ImGui::BeginTabItem("Setup"))
            {
                drawSetupPanel();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Tracker"))
            {
                drawTrackerPanel();
                ImGui::EndTabItem();
            }
            if (showMusicManagerTab)
            {
                // Bring the tab to the front when it's opened from the Tools menu.
                ImGuiTabItemFlags flags = selectMusicManagerTab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
                selectMusicManagerTab = false;

                if (ImGui::BeginTabItem("Music Manager", &showMusicManagerTab, flags))
                {
                    musicManager.draw(connectionState == ConnectionState::Connected ? game : nullptr);
                    ImGui::EndTabItem();
                }
            }
            if (showCheatsTab)
            {
                // Bring the tab to the front when it's opened from the Tools menu.
                ImGuiTabItemFlags flags = selectCheatsTab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
                selectCheatsTab = false;

                if (ImGui::BeginTabItem("Cheats", &showCheatsTab, flags))
                {
                    drawCheatsPanel();
                    ImGui::EndTabItem();
                }
            }
            if (showPreferencesTab)
            {
                // Bring the tab to the front when it's opened from the File menu.
                ImGuiTabItemFlags flags = selectPreferencesTab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
                selectPreferencesTab = false;

                if (ImGui::BeginTabItem("Preferences", &showPreferencesTab, flags))
                {
                    drawPreferencesPanel();
                    ImGui::EndTabItem();
                }
            }
            if (showDebugTab)
            {
                if (ImGui::BeginTabItem("Debug", &showDebugTab))
                {
                    drawDebugPanel();
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }

        drawAboutPopup();
    }
    ImGui::End();
}

void App::drawMenuBar()
{
    if (!ImGui::BeginMenuBar())
    {
        return;
    }

    if (ImGui::BeginMenu("File"))
    {
        // Loading settings is blocked while in game, same as on the Setup panel.
        bool lockSettings = connectionState == ConnectionState::Connected && game != nullptr && game->getState() == GameManager::GameState::InGame;

        if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Open Settings...", nullptr, false, !lockSettings))
        {
            openSettingsFile();
        }
        if (ImGui::MenuItem(ICON_FA_SAVE "  Save Settings As..."))
        {
            saveSettingsFileAs();
        }
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_FA_COG "  Preferences..."))
        {
            showPreferencesTab = true;
            selectPreferencesTab = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Exit"))
        {
            gui.requestClose();
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Tools"))
    {
        if (ImGui::MenuItem("Music Manager", nullptr, &showMusicManagerTab) && showMusicManagerTab)
        {
            selectMusicManagerTab = true;
        }
        if (ImGui::MenuItem("Cheats", nullptr, &showCheatsTab) && showCheatsTab)
        {
            selectCheatsTab = true;
        }
        ImGui::MenuItem("Debug Panel", "Ctrl+D", &showDebugTab);
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help"))
    {
        if (ImGui::MenuItem("About " APP_NAME))
        {
            openAboutPopup = true;
        }
        ImGui::EndMenu();
    }

    ImGui::EndMenuBar();
}

void App::drawAboutPopup()
{
    // OpenPopup must be called from the same ID stack as BeginPopupModal, not from inside the menu.
    if (openAboutPopup)
    {
        ImGui::OpenPopup("About " APP_NAME);
        openAboutPopup = false;
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("About " APP_NAME, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    {
        drawLogo();
        ImGui::Spacing();
        ImGui::Text(APP_NAME " " APP_VERSION_STRING);
        ImGui::Text("Live modding for Final Fantasy VII on PlayStation.");
        ImGui::Spacing();
        ImGui::TextLinkOpenURL("github.com/andr3wmac/IronMogFF7", "https://github.com/andr3wmac/IronMogFF7");
        ImGui::Spacing();

        if (ImGui::Button("Close", ImVec2(DPI(120.0f), 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// Draws one row of the setup list: an enable checkbox followed by a selectable name.
// Returns true if the enabled state was changed.
static bool drawSetupListEntry(Mod* item, bool selected, bool lockEnable, bool& clicked)
{
    bool changed = false;
    ImGui::PushID(item);

    ImGui::BeginDisabled(lockEnable);
    changed = ImGui::Checkbox("##Enabled", &item->enabled);
    ImGui::EndDisabled();

    ImGui::SameLine();
    clicked = ImGui::Selectable(item->name.c_str(), selected);

    ImGui::PopID();
    return changed;
}

// Draws a mod's details: name, enable toggle, description and settings.
// Returns true if anything was changed.
static bool drawSetupDetails(Mod* item, bool lockSettings)
{
    bool changed = false;

    ImGui::SeparatorText(item->name.c_str());

    ImGui::BeginDisabled(lockSettings);
    changed |= ImGui::Checkbox("Enabled", &item->enabled);
    ImGui::EndDisabled();

    ImGui::Spacing();
    std::string description = item->getDescription();
    ImGui::TextWrapped("%s", description.c_str());
    ImGui::Spacing();

    if (item->hasSettings())
    {
        ImGui::SeparatorText("Settings");
        ImGui::BeginDisabled(lockSettings);
        changed |= item->onSettingsGUI();
        ImGui::EndDisabled();
    }

    return changed;
}

void App::drawSetupPanel()
{
    // The manager thread can change this at any time, so work from a single snapshot per frame.
    const ConnectionState currentConnection = connectionState.load();

    // We lock settings if we're both connected and in game.
    bool lockSettings = currentConnection > ConnectionState::NotConnected && currentConnection < ConnectionState::Error;
    if (lockSettings && currentConnection == ConnectionState::Connected && game != nullptr)
    {
        lockSettings &= (game->getState() == GameManager::GameState::InGame);
    }

    bool changed = false;

    ImGui::Spacing();

    // Left column: general settings and mods.
    ImGui::BeginChild("##SetupList", ImVec2(DPI(300.0f), 0), ImGuiChildFlags_Borders);
    {
        if (ImGui::Selectable(ICON_FA_GAMEPAD "  General", selectedSetupPage == SetupPage::General))
        {
            selectedSetupPage = SetupPage::General;
        }
        ImGui::Spacing();

        std::vector<Mod*>& mods = Mod::getList();
        std::map<std::string, std::vector<int>> categories;
        for (int i = 0; i < (int)mods.size(); ++i)
        {
            categories[mods[i]->category.empty() ? "Other" : mods[i]->category].push_back(i);
        }

        for (const auto& [category, indices] : categories)
        {
            ImGui::SeparatorText(category.c_str());
            for (int i : indices)
            {
                bool clicked = false;
                bool selected = selectedSetupPage == SetupPage::Mod && selectedSetupIndex == i;
                changed |= drawSetupListEntry(mods[i], selected, lockSettings, clicked);
                if (clicked)
                {
                    selectedSetupPage = SetupPage::Mod;
                    selectedSetupIndex = i;
                }
            }
            ImGui::Spacing();
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Right column: details for the selected entry.
    ImGui::BeginChild("##SetupDetails", ImVec2(0, 0), ImGuiChildFlags_Borders);
    {
        if (selectedSetupPage == SetupPage::Mod && selectedSetupIndex < (int)Mod::getList().size())
        {
            changed |= drawSetupDetails(Mod::getList()[selectedSetupIndex], lockSettings);
        }
        else
        {
            drawSetupGeneral(lockSettings);
        }
    }
    ImGui::EndChild();

    if (changed)
    {
        // Reset to custom.
        selectedSettingsIdx = 0;
    }
}

void App::drawSetupGeneral(bool lockSettings)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float labelWidth = DPI(80.0f);
    const float maxItemWidth = DPI(420.0f);

    ImGui::BeginDisabled(lockSettings);

    ImGui::SeparatorText("Game");
    {
        float itemWidth = std::min(ImGui::GetContentRegionAvail().x - labelWidth, maxItemWidth);

        // Game Version
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Version:");
        ImGui::SameLine(labelWidth);
        ImGui::SetNextItemWidth(itemWidth);
        int versionIndex = (int)selectedGameVersion;
        if (ImGui::Combo("##VersionList", &versionIndex, gameVersionNames, IM_ARRAYSIZE(gameVersionNames)))
        {
            selectedGameVersion = (GameVersion)versionIndex;
        }

        // Emulator Type
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Emulator:");
        ImGui::SameLine(labelWidth);
        ImGui::SetNextItemWidth(itemWidth);
        int emulatorIndex = (int)selectedEmulatorType;
        if (ImGui::Combo("##EmulatorList", &emulatorIndex, emulators, IM_ARRAYSIZE(emulators)))
        {
            selectedEmulatorType = (EmulatorType)emulatorIndex;

            // Update list of processes if Custom is selected.
            if (selectedEmulatorType == EmulatorType::Custom)
            {
                runningProcesses = Platform::getRunningProcesses();
                selectedProcessIdx = 0;
            }
        }

        if (selectedEmulatorType == EmulatorType::Custom)
        {
            ImGui::AlignTextToFramePadding();
            ImGui::Text("Process:");
            ImGui::SameLine(labelWidth);
            ImGui::SetNextItemWidth(itemWidth);
            ImGui::Combo("##ProcessList", &selectedProcessIdx, runningProcesses.data(), (int)runningProcesses.size());

            ImGui::AlignTextToFramePadding();
            ImGui::Text("Offset:");
            ImGui::SetItemTooltip("Memory offset of the PS1 RAM within the emulator process.");
            ImGui::SameLine(labelWidth);
            ImGui::SetNextItemWidth(itemWidth);
            ImGui::InputText("##MemoryOffset", processMemoryOffset, 20);
        }
    }
    ImGui::Spacing();

    ImGui::SeparatorText("Settings");
    {
        float buttonsWidth = ImGui::CalcTextSize(ICON_FA_FOLDER_OPEN).x + ImGui::CalcTextSize(ICON_FA_SAVE).x + (style.FramePadding.x * 4.0f) + (style.ItemSpacing.x * 2.0f);
        ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x - buttonsWidth, maxItemWidth + labelWidth - buttonsWidth));
        if (ImGui::Combo("##SettingsList", &selectedSettingsIdx, availableSettings.data(), (int)availableSettings.size()))
        {
            loadSettings(APP_SETTINGS_FOLDER"/" + availableSettings[selectedSettingsIdx] + ".cfg");
        }

        ImGui::SameLine();
        ImGui::PushID("OPEN_SETTINGS_FILE");
        if (ImGui::Button(ICON_FA_FOLDER_OPEN))
        {
            openSettingsFile();
        }
        ImGui::PopID();
        ImGui::SetItemTooltip("Open Settings...");

        ImGui::SameLine();
        ImGui::PushID("SAVE_SETTINGS_FILE");
        if (ImGui::Button(ICON_FA_SAVE))
        {
            saveSettingsFileAs();
        }
        ImGui::PopID();
        ImGui::SetItemTooltip("Save Settings As...");
    }
    ImGui::Spacing();

    ImGui::SeparatorText("Seed");
    {
        float buttonWidth = ImGui::CalcTextSize("Regenerate").x + (style.FramePadding.x * 2.0f) + style.ItemSpacing.x;
        ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x - buttonWidth, maxItemWidth + labelWidth - buttonWidth));
        ImGui::InputText("##Seed", seedValue, 9);
        ImGui::SameLine();
        if (ImGui::Button("Regenerate"))
        {
            generateSeed();
        }
    }

    ImGui::EndDisabled();
}

void App::drawLogo()
{
    if (!logo.textureID)
    {
        return;
    }

    const ImVec2 size((float)DPI(logo.width / 2), (float)DPI(logo.height / 2));
    ImGui::Dummy(size);
    const ImVec2 origin = ImGui::GetItemRectMin();
    const ImVec4 accent(accentColor[0], accentColor[1], accentColor[2], 1.0f);
    const ImVec4 neutral(1.0f, 1.0f, 1.0f, 1.0f);

    auto drawSpan = [&](int left, int right, const ImVec4& tint)
    {
        const float u0 = (float)left / logo.width;
        const float u1 = (float)right / logo.width;
        GUI::drawImageRegion(logo,
            ImVec2(origin.x + size.x * u0, origin.y), ImVec2(origin.x + size.x * u1, origin.y + size.y),
            ImVec2(u0, 0.0f), ImVec2(u1, 1.0f), tint);
    };

    // Source-pixel boundaries for the LIVE plate and divider in resources/logo.png.
    constexpr int liveEndX = 232;
    constexpr int dividerStartX = 476;
    constexpr int dividerEndX = 480;
    drawSpan(0, liveEndX, accent);
    drawSpan(liveEndX, dividerStartX, neutral);
    drawSpan(dividerStartX, dividerEndX, accent);
    drawSpan(dividerEndX, logo.width, neutral);
}

void App::drawHeader()
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float logoHeight = (float)DPI(logo.height / 2);

    // Logo on the left.
    const ImVec2 start = ImGui::GetCursorPos();
    const float availableWidth = ImGui::GetContentRegionAvail().x;
    drawLogo();
    const ImVec2 end = ImGui::GetCursorPos();

    // The manager thread can change these at any time, so work from a single snapshot per frame.
    const ConnectionState currentConnection = connectionState.load();
    const std::string currentStatus = getConnectionStatus();

    // Connection controls on the right, vertically centered on the logo: [dot] [status] [button]
    const float dotRadius = DPI(5.0f);
    const float buttonWidth = DPI(120.0f);
    const float statusWidth = ImGui::CalcTextSize(currentStatus.c_str()).x;
    const float totalWidth = (dotRadius * 2.0f) + style.ItemSpacing.x + statusWidth + style.ItemSpacing.x + buttonWidth;

    ImGui::SetCursorPos(ImVec2(start.x + availableWidth - totalWidth, start.y + (logoHeight - ImGui::GetFrameHeight()) * 0.5f));
    {
        ImColor dotColor = dotRed;
        if (currentConnection == ConnectionState::Connecting) dotColor = dotYellow;
        if (currentConnection == ConnectionState::Connected) dotColor = dotGreen;

        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + dotRadius, p.y + ImGui::GetFrameHeight() * 0.5f), dotRadius, dotColor);
        ImGui::Dummy(ImVec2(dotRadius * 2.0f, ImGui::GetFrameHeight()));

        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(currentStatus.c_str());

        ImGui::SameLine();
        if (currentConnection == ConnectionState::NotConnected || currentConnection == ConnectionState::Error)
        {
            if (ImGui::Button("Connect", ImVec2(buttonWidth, 0.0f)))
            {
                connect();
            }
        }
        else
        {
            ImGui::BeginDisabled(currentConnection == ConnectionState::Connecting);
            if (ImGui::Button("Disconnect", ImVec2(buttonWidth, 0.0f)))
            {
                disconnect();
            }
            ImGui::EndDisabled();
        }
    }

    // Continue layout below the logo.
    ImGui::SetCursorPos(end);
}

void App::drawTrackerPanel()
{
    tracker.update();

    const ImGuiStyle& style = ImGui::GetStyle();
    const int imgWidth = DPI(46);
    const int imgHeight = DPI(53);

    // The display keeps the size of the old fixed window, which fit the row of character portraits with
    // a little padding either side, so streamers get a consistent capture region. Options sit to the right.
    const float displayWidth = (imgWidth * 9) + (style.ItemSpacing.x * 8.0f) + style.WindowPadding.x;

    ImGui::Spacing();

    gui.pushFont("Reactor7");
    ImGui::BeginChild("##TrackerDisplay", ImVec2(displayWidth, 0));
    {
        // Permadeath Character Portraits
        if (tracker.showCharacters)
        {
            for (int i = 0; i < 9; ++i)
            {
                float iconAlpha = 0.25f;
                if (tracker.characters[i].isActive)
                {
                    iconAlpha = 1.0f;
                }

                ImVec2 p = ImGui::GetCursorScreenPos();
                const TrackedCharacter& character = tracker.characters[i];
                GUI::drawImage(character.isRevealed ? characterPortraits[character.portrait] : unknownIcon, imgWidth, imgHeight, iconAlpha);
                ImGui::SameLine();

                // Draw red X over the portrait if the character is permadead.
                if (tracker.characters[i].isPermadead)
                {
                    ImGui::GetWindowDrawList()->AddImage((ImTextureID)deadIcon.textureID, p, ImVec2(p.x + imgWidth, p.y + imgHeight), ImVec2(0, 0), ImVec2(1, 1));
                }
            }
        }

        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::Indent(DPI(10.0f));

        // Seed
        if (tracker.showSeed)
        {
            std::string seedText = "Seed: " + std::string(seedValue);
            ImGui::Text(seedText.c_str());
        }

        // In Game Time
        if (tracker.showTime)
        {
            std::string igtText = "Time: " + tracker.inGameTime;
            ImGui::Text(igtText.c_str());
        }

        // Current Song
        if (tracker.showSong)
        {
            std::string songText = "Song: " + tracker.currentSong;
            ImGui::Text(songText.c_str());
        }
            
        // Attempts/Game Overs
        if (tracker.showAttempts())
        {
            std::string attemptsText = "Attempt #" + std::to_string(tracker.attemptCounter.load());
            ImGui::Text(attemptsText.c_str());
        }
        if (tracker.showGameOvers())
        {
            std::string gameOversText = "Game Overs: " + std::to_string(tracker.gameOverCounter.load());
            ImGui::Text(gameOversText.c_str());
        }
        
        // Mod summary
        if (tracker.showModSummary)
        {
            ImGui::Spacing();
            ImGui::TextWrapped(tracker.modsSummary.c_str());
        }

        ImGui::Unindent(DPI(10.0f));
    }
    ImGui::EndChild();
    gui.popFont();

    // Dividing line between the display and its options.
    const float panelHeight = ImGui::GetItemRectSize().y;
    ImGui::SameLine(0.0f, 0.0f);
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(p, ImVec2(p.x, p.y + panelHeight), ImGui::GetColorU32(ImGuiCol_Separator));
        ImGui::Dummy(ImVec2(1.0f, panelHeight));
    }
    ImGui::SameLine(0.0f, style.WindowPadding.x);

    ImGui::BeginChild("##TrackerOptions", ImVec2(0, 0));
    {
        drawTrackerOptions();
    }
    ImGui::EndChild();
}

void App::drawTrackerOptions()
{
    const float labelWidth = DPI(100.0f);
    const float maxItemWidth = DPI(200.0f);

    ImGui::SeparatorText("Display");
    {
        ImGui::Checkbox("Show Characters", &tracker.showCharacters);
        ImGui::Checkbox("Show Seed", &tracker.showSeed);
        ImGui::Checkbox("Show Time", &tracker.showTime);
        ImGui::Checkbox("Show Song", &tracker.showSong);
        ImGui::Checkbox("Show Mod Summary", &tracker.showModSummary);
    }
    ImGui::Spacing();

    ImGui::SeparatorText("Attempt Counter");
    {
        float itemWidth = std::min(ImGui::GetContentRegionAvail().x - labelWidth, maxItemWidth);

        ImGui::AlignTextToFramePadding();
        ImGui::Text("Mode:");
        ImGui::SetItemTooltip("Sets the display mode of the attempts counter on the tracker.\nAutomatic will switch between Attempts and Game Overs\nbased on whether No Saving is enabled or not.");
        ImGui::SameLine(labelWidth);
        ImGui::SetNextItemWidth(itemWidth);
        int attemptCounterIndex = (int)tracker.attemptsDisplayMode;
        if (ImGui::Combo("##Tracker_AttemptCounterMode", &attemptCounterIndex, attemptsDisplayModes, IM_ARRAYSIZE(attemptsDisplayModes)))
        {
            tracker.attemptsDisplayMode = (AttemptsDisplayMode)attemptCounterIndex;
        }

        ImGui::BeginDisabled(tracker.attemptsDisplayMode == AttemptsDisplayMode::Disabled);
        {
            ImGui::AlignTextToFramePadding();
            ImGui::Text("Attempts:");
            ImGui::SameLine(labelWidth);
            ImGui::SetNextItemWidth(itemWidth);
            // The counters are also incremented on the manager thread, so edit a copy.
            int attempts = tracker.attemptCounter;
            if (ImGui::InputInt("##Tracker_Attempts", &attempts, 0, 0))
            {
                tracker.attemptCounter = attempts;
            }

            ImGui::AlignTextToFramePadding();
            ImGui::Text("Game Overs:");
            ImGui::SameLine(labelWidth);
            ImGui::SetNextItemWidth(itemWidth);
            int gameOvers = tracker.gameOverCounter;
            if (ImGui::InputInt("##Tracker_GameOvers", &gameOvers, 0, 0))
            {
                tracker.gameOverCounter = gameOvers;
            }
        }
        ImGui::EndDisabled();
    }
}

void App::drawPreferencesPanel()
{
    ImGui::SeparatorText("Appearance");
    ImGui::SetNextItemWidth(DPI(200.0f));
    if (ImGui::ColorEdit3("Accent Color", accentColor))
    {
        updateAccentColors();
    }
    bool saveAppearance = ImGui::IsItemDeactivatedAfterEdit();
    if (ImGui::Button("Reset to Logo Green"))
    {
        accentColor[0] = 80.0f / 255.0f;
        accentColor[1] = 1.0f;
        accentColor[2] = 140.0f / 255.0f;
        updateAccentColors();
        saveAppearance = true;
    }
    if (saveAppearance && ImGui::GetIO().IniFilename)
    {
        ImGui::SaveIniSettingsToDisk(ImGui::GetIO().IniFilename);
    }
}

void App::drawDebugPanel()
{
    std::string connectionText = "Connection: " + getConnectionStatus();
    ImGui::TextUnformatted(connectionText.c_str());
    
    if (connectionState != ConnectionState::Connected || game == nullptr)
    {
        return;
    }

    GameManager::GameState gameState = game->getState();
    {
        std::string gameStateText = "State: ";
        if (gameState == GameManager::GameState::BootScreen) gameStateText += "Boot";
        if (gameState == GameManager::GameState::MainMenuCold) gameStateText += "Main Menu (Cold)";
        if (gameState == GameManager::GameState::MainMenuWarm) gameStateText += "Main Menu (Warm)";
        if (gameState == GameManager::GameState::InGame) gameStateText += "In Game";
        ImGui::Text(gameStateText.c_str());
    }

    // Game Manager Frame Update Time
    double updateDuration = game->getLastUpdateDuration();
    std::string updateDurationText = "Update Time: " + std::to_string(updateDuration) + "ms";
    ImGui::Text(updateDurationText.c_str());

    // Time between updates, including the loop's sleep, over the last second.
    GameManager::UpdateIntervals intervals = game->getUpdateIntervals();
    ImGui::Text("Update Interval: avg %.2fms, p99 %.2fms, max %.2fms", intervals.average, intervals.p99, intervals.max);

    // Frame Number
    uint32_t frameNumber = game->read<uint32_t>(GameOffsets::FrameNumber);
    std::string frameNumberText = "Frame Number: " + std::to_string(frameNumber);
    ImGui::Text(frameNumberText.c_str());

    // In Game Time
    uint32_t igt = game->read<uint32_t>(GameOffsets::InGameTime);
    std::string igtText = "In Game Time: " + Utilities::formatTime(igt);
    ImGui::Text(igtText.c_str());

    // Game Moment
    uint16_t moment = game->getGameMoment();
    std::string momentText = "Game Moment: " + std::to_string(moment);
    ImGui::Text(momentText.c_str());

    // Module ID
    uint8_t gameModule = game->read<uint8_t>(GameOffsets::CurrentModule);
    std::string moduleText = "Module: " + std::to_string(gameModule);
    ImGui::Text(moduleText.c_str());

    // Music ID
    uint16_t musicID = game->read<uint16_t>(GameOffsets::MusicID);
    std::string musicText = "Music: " + std::to_string(musicID);
    ImGui::Text(musicText.c_str());

    // Field ID
    uint16_t fieldID = game->read<uint16_t>(GameOffsets::FieldID);
    std::string fieldText = "Field ID: " + std::to_string(fieldID);
    ImGui::Text(fieldText.c_str());

    // Formation
    uint16_t formationID = game->read<uint16_t>(BattleOffsets::FormationID);
    uint16_t activeFormationID = game->read<uint16_t>(BattleOffsets::ActiveFormationID);
    std::string formationText = "Formation: " + std::to_string(formationID) + ", Active: " + std::to_string(activeFormationID);
    ImGui::Text(formationText.c_str());

    // Party Members
    {
        uint8_t party0 = game->read<uint8_t>(GameOffsets::PartyIDList + 0);
        uint8_t party1 = game->read<uint8_t>(GameOffsets::PartyIDList + 1);
        uint8_t party2 = game->read<uint8_t>(GameOffsets::PartyIDList + 2);
        std::string partyText = "Party: " + std::to_string(party0) + " " + std::to_string(party1) + " " + std::to_string(party2);
        ImGui::Text(partyText.c_str());
    }

    // Player Position
    int position[3];
    if (game->getGameModule() == GameModule::World)
    {
        position[0] = game->read<int>(WorldOffsets::WorldX);
        position[1] = game->read<int>(WorldOffsets::WorldY);
        position[2] = game->read<int>(WorldOffsets::WorldZ);

        std::string positionText = "Position: " + std::to_string(position[0]) + ", " + std::to_string(position[1]) + ", " + std::to_string(position[2]);
        ImGui::Text(positionText.c_str());
    }
    else 
    {
        position[0] = game->read<int>(FieldOffsets::FieldX);
        position[1] = game->read<int>(FieldOffsets::FieldY);
        position[2] = game->read<int>(FieldOffsets::FieldZ);

        float fx = position[0] / 4096.0f;
        float fy = position[1] / 4096.0f;
        float fz = position[2] / 4096.0f;

        std::string positionText = "Position: " + std::to_string(fx) + ", " + std::to_string(fy) + ", " + std::to_string(fz);
        ImGui::Text(positionText.c_str());

        uint16_t triangle = game->read<uint16_t>(FieldOffsets::Triangle);
        std::string triangleText = "Triangle: " + std::to_string(triangle);
        ImGui::Text(triangleText.c_str());
    }

    float difficultyScale = game->getDifficultyScale();
    std::string difficultyText = "Difficulty Scale: " + std::to_string(difficultyScale);
    ImGui::Text(difficultyText.c_str());

    if (ImGui::CollapsingHeader("Advanced"))
    {
        ImGui::Indent(25.0f);

        if (ImGui::Button("Save Memory to Disk"))
        {
            MemorySearch memSearch(game);
            memSearch.saveMemoryState("SavedMemory.bin");
        }

        // Warp
        ImGui::PushItemWidth(DPI(60.0f));
        static char debugWarpFieldX[8] = "";
        static char debugWarpFieldY[8] = "";
        static char debugWarpFieldZ[8] = "";
        ImGui::InputText("##DebugWarpFieldX", debugWarpFieldX, 8);
        ImGui::SameLine();
        ImGui::InputText("##DebugWarpFieldY", debugWarpFieldY, 8);
        ImGui::SameLine();
        ImGui::InputText("##DebugWarpFieldZ", debugWarpFieldZ, 8);
        ImGui::PopItemWidth();
        ImGui::SameLine();
        if (ImGui::Button("Set Position"))
        {
            if (game->getGameModule() == GameModule::World)
            {
                position[0] = atoi(debugWarpFieldX);
                position[1] = atoi(debugWarpFieldY);
                position[2] = atoi(debugWarpFieldZ);

                game->write<int>(WorldOffsets::WorldX, position[0]);
                game->write<int>(WorldOffsets::WorldY, position[1]);
                game->write<int>(WorldOffsets::WorldZ, position[2]);
            }
            else
            {
                position[0] = atoi(debugWarpFieldX) * 4096;
                position[1] = atoi(debugWarpFieldY) * 4096;
                position[2] = atoi(debugWarpFieldZ) * 4096;

                game->write<int>(FieldOffsets::FieldX, position[0]);
                game->write<int>(FieldOffsets::FieldY, position[1]);
                game->write<int>(FieldOffsets::FieldZ, position[2]);
            }
        }

        static char debugWarpTriangle[5];
        ImGui::InputText("##DebugWarpTriangle", debugWarpTriangle, 5);
        ImGui::SameLine();
        if (ImGui::Button("Set Triangle"))
        {
            uint16_t warpTriangle = atoi(debugWarpTriangle);
            game->write<uint16_t>(FieldOffsets::Triangle, warpTriangle);
        }

        static char debugWarpFieldID[5] = "";
        ImGui::InputText("##DebugWarpFieldID", debugWarpFieldID, 5);
        ImGui::SameLine();
        if (ImGui::Button("Warp To Field"))
        {
            uint16_t warpFieldID = atoi(debugWarpFieldID);
            game->write<uint16_t>(GameOffsets::FieldWarpID, warpFieldID);
            game->write<uint8_t>(GameOffsets::FieldWarpTrigger, 1);
        }

        ImGui::Unindent(25.0f);
    }

    if (ImGui::CollapsingHeader("Battle"))
    {
        ImGui::Indent(25.0f);

        const auto& [scene, formation] = game->getBattleFormation();

        if (formation != nullptr)
        {
            for (int i = 0; i < 6; ++i)
            {
                if (formation->enemyIDs[i] == UINT16_MAX)
                {
                    continue;
                }

                std::string enemyText = "Enemy " + std::to_string(i);
                ImGui::Text(enemyText.c_str());
                ImGui::Indent(25.0f);

                uint16_t id = game->read<uint16_t>(BattleOffsets::Enemies[i] + BattleOffsets::EnemyID);
                std::string idText = "ID: " + std::to_string(id);
                ImGui::Text(idText.c_str());

                uint32_t curHP = game->read<uint32_t>(BattleOffsets::Enemies[i] + BattleOffsets::CurrentHP);
                uint32_t maxHP = game->read<uint32_t>(BattleOffsets::Enemies[i] + BattleOffsets::MaxHP);
                std::string hpText = "HP: " + std::to_string(curHP) + "/" + std::to_string(maxHP);
                ImGui::Text(hpText.c_str());

                uint16_t curMP = game->read<uint16_t>(BattleOffsets::Enemies[i] + BattleOffsets::CurrentMP);
                uint16_t maxMP = game->read<uint16_t>(BattleOffsets::Enemies[i] + BattleOffsets::MaxMP);
                std::string mpText = "MP: " + std::to_string(curMP) + "/" + std::to_string(maxMP);
                ImGui::Text(mpText.c_str());

                uint8_t str = game->read<uint8_t>(BattleOffsets::Enemies[i] + BattleOffsets::Strength);
                std::string strText = "Strength: " + std::to_string(str);
                ImGui::Text(strText.c_str());

                uint8_t magic = game->read<uint8_t>(BattleOffsets::Enemies[i] + BattleOffsets::Magic);
                std::string magicText = "Magic: " + std::to_string(magic);
                ImGui::Text(magicText.c_str());

                uint8_t evade = game->read<uint8_t>(BattleOffsets::Enemies[i] + BattleOffsets::Evade);
                std::string evadeText = "Evade: " + std::to_string(evade);
                ImGui::Text(evadeText.c_str());

                uint8_t spd = game->read<uint8_t>(BattleOffsets::Enemies[i] + BattleOffsets::Speed);
                std::string spdText = "Speed: " + std::to_string(spd);
                ImGui::Text(spdText.c_str());

                uint8_t luck = game->read<uint8_t>(BattleOffsets::Enemies[i] + BattleOffsets::Luck);
                std::string luckText = "Luck: " + std::to_string(luck);
                ImGui::Text(luckText.c_str());

                uint16_t def = game->read<uint16_t>(BattleOffsets::Enemies[i] + BattleOffsets::Defense);
                std::string defText = "Defense: " + std::to_string(def);
                ImGui::Text(defText.c_str());

                uint16_t mDef = game->read<uint16_t>(BattleOffsets::Enemies[i] + BattleOffsets::MDefense);
                std::string mDefText = "Magic Defense: " + std::to_string(mDef);
                ImGui::Text(mDefText.c_str());

                std::string btnID = "Set1HPEnemy" + std::to_string(i);
                ImGui::PushID(btnID.c_str());
                if (ImGui::Button("Set 1 HP"))
                {
                    game->write<uint32_t>(BattleOffsets::Enemies[i] + BattleOffsets::CurrentHP, 1);
                }
                ImGui::PopID();

                ImGui::Unindent(25.0f);
            }
        }

        ImGui::Unindent(25.0f);
    }

    if (ImGui::CollapsingHeader("Field Models"))
    {
        ImGui::Indent(25.0f);

        uint8_t fieldModelCount = game->read<uint8_t>(0x138250);
        for (int i = 0; i < fieldModelCount; ++i)
        {
            uint8_t checkVal = game->read<uint8_t>(0x13825C);
            uintptr_t ps1PointerA = game->read<uint32_t>(0x13825C + (i * 36) + 28);
            uintptr_t ps1PointerB = game->read<uint32_t>(0x13825C + (i * 36) + 32);
            uintptr_t offsetA = ps1PointerA & 0x00FFFFFF;
            uintptr_t offsetB = ps1PointerB & 0x00FFFFFF;
            
            std::string offsetText = std::to_string(i) + ": " + std::to_string(checkVal) + " - " + std::to_string(offsetA) + " " + std::to_string(offsetB);
            ImGui::Text(offsetText.c_str());
        }

        ImGui::Unindent(25.0f);
    }

    for (auto& mod : Mod::getList())
    {
        if (!mod->hasDebugGUI() || !mod->enabled)
        {
            continue;
        }

        if (ImGui::CollapsingHeader(mod->name.c_str()))
        {
            ImGui::Indent(25.0f);
            mod->onDebugGUI();
            ImGui::Unindent(25.0f);
        }
    }
}

// One selectable entry in a searchable combo. Entries sharing a group are shown under a heading, so
// entries with the same group must be contiguous. group must point to a string with static lifetime.
struct SearchEntry
{
    int id = -1;
    std::string label;
    const char* group = nullptr;
};

// A combo box whose dropdown starts with a search box that filters the entries as you type.
// Enter picks the first match, Down arrow moves into the list. Returns true when the selection changes.
static bool drawSearchableCombo(const char* label, int& selectedID, const std::vector<SearchEntry>& entries, const char* placeholder)
{
    // Filter text is kept per combo; it's cleared each time the dropdown opens.
    static std::unordered_map<ImGuiID, ImGuiTextFilter> filters;
    ImGuiTextFilter& filter = filters[ImGui::GetID(label)];

    const char* preview = placeholder;
    for (const SearchEntry& entry : entries)
    {
        if (entry.id == selectedID)
        {
            preview = entry.label.c_str();
            break;
        }
    }

    if (!ImGui::BeginCombo(label, preview, ImGuiComboFlags_HeightLarge))
    {
        return false;
    }

    const bool appearing = ImGui::IsWindowAppearing();
    if (appearing)
    {
        filter.Clear();
        ImGui::SetKeyboardFocusHere();
    }

    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##Filter", "Type to search...", filter.InputBuf, IM_ARRAYSIZE(filter.InputBuf)))
    {
        filter.Build();
    }
    const bool pickFirstMatch = ImGui::IsItemDeactivated() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));

    bool changed = false;

    // The list scrolls in its own child so the search box stays pinned at the top.
    // NavFlattened lets the arrow keys move from the search box straight into the list.
    ImGui::BeginChild("##Entries", ImVec2(0.0f, ImGui::GetTextLineHeightWithSpacing() * 16.0f), ImGuiChildFlags_NavFlattened);
    {
        const char* currentGroup = nullptr;
        bool anyMatches = false;

        for (const SearchEntry& entry : entries)
        {
            if (!filter.PassFilter(entry.label.c_str()))
            {
                continue;
            }
            anyMatches = true;

            if (pickFirstMatch)
            {
                selectedID = entry.id;
                changed = true;
                ImGui::CloseCurrentPopup();
                break;
            }

            if (entry.group != nullptr && entry.group != currentGroup)
            {
                ImGui::SeparatorText(entry.group);
                currentGroup = entry.group;
            }

            const bool isSelected = entry.id == selectedID;
            ImGui::PushID(entry.id);
            if (ImGui::Selectable(entry.label.c_str(), isSelected))
            {
                selectedID = entry.id;
                changed = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();

            // Scroll the current selection into view when the dropdown opens.
            if (isSelected && appearing)
            {
                ImGui::SetScrollHereY();
            }
        }

        if (!anyMatches)
        {
            ImGui::TextDisabled("No matches");
        }
    }
    ImGui::EndChild();

    ImGui::EndCombo();
    return changed;
}

/*
  Item ID Conversion:
    0   + X = Items
    128 + X = Weapons
    256 + X = Armor
    288 + X = Accessories
*/
static const char* getItemGroupName(uint16_t itemID)
{
    if (itemID < 128) return "Items";
    if (itemID < 256) return "Weapons";
    if (itemID < 288) return "Armor";
    return "Accessories";
}

// Builds a search list from a GameData id -> Item map, sorted by id and skipping unnamed (unused) ids.
// The id is part of the label so it can be searched for as well.
static std::vector<SearchEntry> buildSearchEntries(const std::unordered_map<uint16_t, Item>& source, const char* (*getGroup)(uint16_t))
{
    std::vector<SearchEntry> entries;
    entries.reserve(source.size());
    for (const auto& [id, item] : source)
    {
        if (item.name.empty())
        {
            continue;
        }
        entries.push_back({ id, item.name + "  #" + std::to_string(id), getGroup ? getGroup(id) : nullptr });
    }

    std::sort(entries.begin(), entries.end(), [](const SearchEntry& a, const SearchEntry& b) { return a.id < b.id; });
    return entries;
}

static std::vector<SearchEntry> buildItemEntries()
{
    return buildSearchEntries(GameData::items, getItemGroupName);
}

static std::vector<SearchEntry> buildMateriaEntries()
{
    return buildSearchEntries(GameData::materia, nullptr);
}

// Adds quantity of an item, stacking onto an existing slot if there is one. Stacks are capped at 99.
static void addItemToInventory(GameManager* game, uint16_t addItemID, int quantity)
{
    for (int i = 0; i < 320; ++i)
    {
        uint16_t itemData = game->read<uint16_t>(GameOffsets::Inventory + (i * 2));
        uint16_t itemID = (itemData & 0x01FF);
        if (itemData == 0xFFFF || itemID != addItemID)
        {
            continue;
        }

        int itemQuantity = std::min((itemData >> 9) + quantity, 99);
        uint16_t newItemData = (static_cast<uint16_t>(itemQuantity) << 9) | (itemID & 0x01FF);
        game->write<uint16_t>(GameOffsets::Inventory + (i * 2), newItemData);
        LOG("Cheats: increased inventory item %d to %d", itemID, itemQuantity);
        return;
    }

    for (int i = 0; i < 320; ++i)
    {
        uint16_t itemData = game->read<uint16_t>(GameOffsets::Inventory + (i * 2));
        if (itemData != 0xFFFF)
        {
            continue;
        }

        int itemQuantity = std::min(quantity, 99);
        uint16_t newItemData = (static_cast<uint16_t>(itemQuantity) << 9) | (addItemID & 0x01FF);
        game->write<uint16_t>(GameOffsets::Inventory + (i * 2), newItemData);
        LOG("Cheats: added %d of item %d to inventory", itemQuantity, addItemID);
        return;
    }

    LOG("Cheats: inventory is full, could not add item %d", addItemID);
}

// Adds a materia with 0 AP to the first empty materia slot.
static void addMateriaToInventory(GameManager* game, uint8_t addMateriaID)
{
    for (int i = 0; i < 200; ++i)
    {
        uint32_t materiaData = game->read<uint32_t>(GameOffsets::MateriaInventory + (i * 4));
        if (materiaData != UINT32_MAX)
        {
            continue;
        }

        game->write<uint32_t>(GameOffsets::MateriaInventory + (i * 4), addMateriaID);
        LOG("Cheats: added materia %d to inventory", addMateriaID);
        return;
    }

    LOG("Cheats: materia inventory is full, could not add materia %d", addMateriaID);
}

void App::drawCheatsPanel()
{
    if (connectionState != ConnectionState::Connected || game == nullptr || game->getState() != GameManager::GameState::InGame)
    {
        ImGui::TextDisabled("Cheats are available once connected and in game.");
        return;
    }

    if (ImGui::Button("Disable Encounters"))
    {
        game->write<uint8_t>(0x9AC2F, 0xFF);
    }

    if (ImGui::Button("Recover Party"))
    {
        std::array<uint8_t, 3> partyIDs = game->getPartyIDs();
        for (int i = 0; i < 3; ++i)
        {
            uint8_t id = partyIDs[i];
            if (id == 0xFF)
            {
                continue;
            }

            uintptr_t characterOffset = getCharacterDataOffset(id);
            uint16_t maxHP = game->read<uint16_t>(characterOffset + CharacterDataOffsets::MaxHP);
            game->write<uint16_t>(characterOffset + CharacterDataOffsets::CurrentHP, maxHP);
        }
    }

    ImGui::SeparatorText("Inventory");

    // Rebuilt every frame: a few hundred short strings is cheap, and it always reflects the loaded game data.
    std::vector<SearchEntry> itemEntries = buildItemEntries();
    std::vector<SearchEntry> materiaEntries = buildMateriaEntries();

    const float comboWidth = DPI(260.0f);
    const float quantityWidth = DPI(90.0f);
    const float buttonWidth = DPI(110.0f);

    static int addItemID = -1;
    static int addItemQuantity = 1;
    ImGui::SetNextItemWidth(comboWidth);
    drawSearchableCombo("##AddItem", addItemID, itemEntries, "Select item...");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(quantityWidth);
    if (ImGui::InputInt("##AddItemQuantity", &addItemQuantity))
    {
        addItemQuantity = std::clamp(addItemQuantity, 1, 99);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(addItemID < 0);
    if (ImGui::Button("Add Item", ImVec2(buttonWidth, 0.0f)))
    {
        addItemToInventory(game, (uint16_t)addItemID, addItemQuantity);
    }
    ImGui::EndDisabled();

    static int addMateriaID = -1;
    ImGui::SetNextItemWidth(comboWidth);
    drawSearchableCombo("##AddMateria", addMateriaID, materiaEntries, "Select materia...");
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.0f + quantityWidth);
    ImGui::BeginDisabled(addMateriaID < 0);
    if (ImGui::Button("Add Materia", ImVec2(buttonWidth, 0.0f)))
    {
        addMateriaToInventory(game, (uint8_t)addMateriaID);
    }
    ImGui::EndDisabled();

    // Gil caps at 999,999,999 in game, so both the amount and the resulting total are clamped to that.
    const int maxGil = 999999999;
    static int addGilAmount = 10000;
    ImGui::SetNextItemWidth(comboWidth);
    if (ImGui::InputInt("##AddGilAmount", &addGilAmount, 1000, 10000))
    {
        addGilAmount = std::clamp(addGilAmount, 1, maxGil);
    }
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.0f + quantityWidth);
    if (ImGui::Button("Add Gil", ImVec2(buttonWidth, 0.0f)))
    {
        uint32_t gil = game->read<uint32_t>(GameOffsets::Gil);
        uint32_t newGil = (uint32_t)std::min<uint64_t>((uint64_t)gil + addGilAmount, maxGil);
        game->write<uint32_t>(GameOffsets::Gil, newGil);
        LOG("Cheats: added %d gil (%u -> %u)", addGilAmount, gil, newGil);
    }
}
