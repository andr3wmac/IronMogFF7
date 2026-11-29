#include "Cheats.h"
#include "LiveModFF7Core/game/MemoryOffsets.h"
#include "LiveModFF7Core/utilities/Logging.h"

#include <algorithm>
#include <array>

// Debug flag that skips the random encounter step on both the field and the world map when non-zero.
// The game only ever clears it, at the top of the main loop on every field load (it survives field -> world).
// See Docs/Random Encounters.md.
static constexpr uintptr_t EncounterSkipFlag = 0x9AC2F; // uint8_t

static constexpr int MaxGil = 999999999;

void Cheats::setup(GameManager* game)
{
    this->game = game;
    encountersDisabledApplied = false;

    BIND_EVENT_ONE_ARG(game->onUpdate, Cheats::onUpdate);
    BIND_EVENT_ONE_ARG(game->onFieldChanged, Cheats::onFieldChanged);
    BIND_EVENT(game->onWorldMapEnter, Cheats::onWorldMapEnter);
    BIND_EVENT(game->onExit, Cheats::onExit);
}

void Cheats::reset()
{
    // The toggles are kept so they carry over to the next connection.
    game = nullptr;
    encountersDisabledApplied = false;
}

void Cheats::writeEncounterSkip(bool skip)
{
    game->write<uint8_t>(EncounterSkipFlag, skip ? 0xFF : 0x00);
    encountersDisabledApplied = skip;
}

void Cheats::onUpdate(bool justConnected)
{
    // Apply toggle changes here, on the manager thread, so they can't race the reapply on field loads.
    if (game->getState() != GameManager::GameState::InGame)
    {
        return;
    }

    bool disable = disableEncounters.load();
    if (disable != encountersDisabledApplied)
    {
        writeEncounterSkip(disable);
        LOG("Cheats: encounters %s", disable ? "disabled" : "enabled");
    }
}

void Cheats::onFieldChanged(uint16_t fieldID)
{
    // Every field load clears the flag, so put it back.
    if (disableEncounters)
    {
        writeEncounterSkip(true);
    }
}

void Cheats::onWorldMapEnter()
{
    // The flag survives field -> world map, but not every route onto the world map passes through a field
    // with it set (e.g. loading a save made on the world map).
    if (disableEncounters)
    {
        writeEncounterSkip(true);
    }
}

void Cheats::onExit()
{
    // Leave encounters as the game expects them when disconnecting or returning to the title screen.
    if (encountersDisabledApplied)
    {
        writeEncounterSkip(false);
    }
}

void Cheats::recoverParty()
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

// Drops every living enemy in the current battle to 1 HP. Dead enemies are left alone so they aren't revived.
void Cheats::weakenEnemies()
{
    if (!game->inBattle())
    {
        return;
    }

    const auto& [scene, formation] = game->getBattleFormation();
    if (formation == nullptr)
    {
        return;
    }

    for (int i = 0; i < 6; ++i)
    {
        if (formation->enemyIDs[i] == UINT16_MAX)
        {
            continue;
        }

        uintptr_t hpOffset = BattleOffsets::Enemies[i] + BattleOffsets::CurrentHP;
        if (game->read<uint32_t>(hpOffset) > 1)
        {
            game->write<uint32_t>(hpOffset, 1);
        }
    }

    LOG("Cheats: weakened enemies to 1 HP");
}

// Adds quantity of an item, stacking onto an existing slot if there is one. Stacks are capped at 99.
void Cheats::addItem(uint16_t addItemID, int quantity)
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
void Cheats::addMateria(uint8_t addMateriaID)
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

// Gil caps at 999,999,999 in game, so the resulting total is clamped to that.
void Cheats::addGil(int amount)
{
    uint32_t gil = game->read<uint32_t>(GameOffsets::Gil);
    uint32_t newGil = (uint32_t)std::min<uint64_t>((uint64_t)gil + amount, MaxGil);
    game->write<uint32_t>(GameOffsets::Gil, newGil);
    LOG("Cheats: added %d gil (%u -> %u)", amount, gil, newGil);
}
