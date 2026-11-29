#pragma once

#include "LiveModFF7Core/game/GameManager.h"
#include <atomic>

// Cheats toggled from the Cheats panel. Not saved: everything resets when the app exits.
// Toggles persist across reconnects (e.g. the reconnect on starting a new game) and are reapplied.
class Cheats
{
public:
    void setup(GameManager* game);
    void reset();

    // Actions, called from the GUI thread.
    void recoverParty();
    void weakenEnemies();
    void addItem(uint16_t itemID, int quantity);
    void addMateria(uint8_t materiaID);
    void addGil(int amount);

    // Toggles, set from the GUI thread and applied on the manager thread.
    std::atomic<bool> disableEncounters = false;

    // Panel input state.
    int addItemID = -1;
    int addItemQuantity = 1;
    int addMateriaID = -1;
    int addGilAmount = 10000;

private:
    void onUpdate(bool justConnected);
    void onFieldChanged(uint16_t fieldID);
    void onWorldMapEnter();
    void onExit();

    void writeEncounterSkip(bool skip);

    GameManager* game = nullptr;

    // Last value written to the encounter skip flag, so onUpdate only writes when the toggle changes.
    bool encountersDisabledApplied = false;
};
