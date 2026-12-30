#pragma once
#include <cstdint>

#define CONST_U8  static constexpr uint8_t
#define CONST_U16 static constexpr uint16_t
#define CONST_U32 static constexpr uint32_t
#define CONST_PTR static constexpr uintptr_t

struct GameOffsets
{
    CONST_PTR FrameNumber       = 0x51568;  // uint32_t
    CONST_PTR NextFormationID   = 0x707BC;  // uint16_t formation id of the next random encounter
    CONST_PTR MusicLock         = 0x716D4;  // uint8_t 1 is locked, 0 is unlocked
    CONST_PTR FieldID           = 0x9A05C;  // uint16_t
    CONST_PTR MusicID           = 0x9A14E;  // uint16_t id of currently playing music
    CONST_PTR MenuType          = 0x9ABF5;  // uint8_t 8 = shop, 9 = main menu
    CONST_PTR FieldWarpTrigger  = 0x9ABF5;  // uint8_t, set to 1 to warp to field warp ID below
    CONST_PTR FieldWarpID       = 0x9ABF6;  // uint16_t
    CONST_PTR FieldScreenFade   = 0x9AC42;  // uint16_t, 0 - 256 how much screen is faded for loading transitions in fields
    CONST_PTR CurrentModule     = 0x9C560;  // uint8_t
    CONST_PTR PartyIDList       = 0x9CBDC;  // 3 uint8_t in a row.
    CONST_PTR Inventory         = 0x9CBE0;  // 320 item list, uint16_t ids.
    CONST_PTR MateriaInventory  = 0x9CE60;  // 200 item list, uint32_t ids.
    CONST_PTR Gil               = 0x9D260;  // uint32_t party gil
    CONST_PTR InGameTime        = 0x9D264;  // uint32_t in seconds
    CONST_PTR GameMoment        = 0x9D288;  // uint16_t
    CONST_PTR MenuLockingMask   = 0x9D2A6;  // uint16_t bitmask of options disabled in the menu. 
    CONST_PTR DiscNumber        = 0x9D588;  // uint8_t with disc number 1, 2, or 3.
    CONST_PTR PHSLockMask       = 0x9D788;  // uint16_t bitmask of characters locked from PHS swapping
    CONST_PTR PHSVisibilityMask = 0x9D78A;  // uint16_t bitmask of which characters are on PHS
    CONST_PTR WindowText        = 0xE4944;  // Array of window text entries, each window gets 256 characters, terminated by 0xFF.
    CONST_PTR WorldScreenFade   = 0x10B488; // uint8_t, 0 - 255 how much screen is faded for loading world map
    CONST_PTR NameEntryString   = 0x1D977C; // string used during character name entry
    CONST_PTR NameEntryCursor   = 0x1D978C; // uint8_t cursor position in name entry
};

inline uintptr_t getWindowTextOffset(uint8_t index)
{
    return GameOffsets::WindowText + (index * 256);
}

struct GameModule
{
    CONST_U8 None           = 0;
    CONST_U8 Field          = 1;
    CONST_U8 Battle         = 2;
    CONST_U8 World          = 3;
    CONST_U8 Menu           = 5;
    CONST_U8 Motorbike      = 6;
    CONST_U8 ChocoboRacing  = 7;
    CONST_U8 Snowboarding1  = 8;
    CONST_U8 FortCondor     = 9;
    CONST_U8 Submarine      = 10;
    CONST_U8 Snowboarding2  = 14;
};

struct MenuType
{
    CONST_U8 Credits        = 0x05;
    CONST_U8 NameEntry      = 0x06;
    CONST_U8 PartySelect    = 0x07;
    CONST_U8 Shop           = 0x08;
    CONST_U8 MainMenu       = 0x09;
    CONST_U8 Save           = 0x0E;
};

struct FieldOffsets
{
    CONST_PTR FieldX = 0x74EB0; // int32_t
    CONST_PTR FieldY = 0x74EB4; // int32_t
    CONST_PTR FieldZ = 0x74EB8; // int32_t

    CONST_PTR Triangle = 0x74F16; // uint16_t representing the triangle we're standing on.
};

// Field model loading in the FIELD.BIN overlay. Verified on US and every supported CSR edition.
struct FieldModelOffsets
{
    CONST_PTR GlobalArchive     = 0xDF08C;  // Disc LBA/length (uint32_t pair) of each global model's BCX, by global model ID - 1.
    CONST_PTR DatModelSection   = 0x7E770;  // uint32_t pointer to the loaded DAT's model section.
    CONST_PTR RuntimeModelCount = 0x138250; // uint8_t
    CONST_PTR RuntimeModels     = 0x138254; // uint32_t pointer to the 36-byte runtime model records.
    CONST_PTR FreePointer       = 0x75E10;  // uint32_t allocation end while loading, finally the lighting table.
    CONST_PTR RetainedBsx       = 0xE0204;  // uint32_t allocation end while loading, finally the retained BSX.
    CONST_PTR LightingTable     = 0xE0200;  // uint32_t
    CONST_PTR AlternateLoadPath = 0xA00DC;  // uint8_t set when the field takes the BCX-only load path.
    CONST_PTR BsxStaging        = 0x1B0000; // Decompressed BSX while the field loads.
};

// Kernel streaming read-and-decompress (0x80033E74). The LZS decompressor runs a sector at a time
// from the read callback and saves its registers here between sectors.
struct KernelReadOffsets
{
    CONST_PTR ReadState       = 0x71A60; // uint32_t, 0 when no disc read is in progress.
    CONST_PTR LzsOutput       = 0x34CF4; // uint32_t output position saved at the last sector boundary.
    CONST_PTR LzsOutputStart  = 0x34CFC; // uint32_t destination of the current or last decompression.
    static constexpr uint32_t LzsReach = 0x1000 + 18; // Window size plus longest match: how far back a copy can read.
};

struct FieldScriptOffsets
{
    // List of uint16_t each is a pointer to current line of field script being executed for that group.
    CONST_PTR ExecutionTable = 0x831FC; 

    CONST_PTR TriggersStart = 0x114FF6;
    CONST_PTR ScriptStart   = 0x115000;

    CONST_PTR ModelCount    = 0x138250; // uint8_t number of field models
    CONST_PTR ModelPointers = 0x13827C; // 36 byte stride, contains PS1 formatted pointers to each of the models draw buffers.

    CONST_PTR EncounterStart       = 0x114FE4;
    CONST_PTR EncounterTableStride = 24;

    CONST_PTR ItemID        = 0x02; // uint16_t
    CONST_PTR ItemQuantity  = 0x04; // uint8_t
    CONST_PTR MateriaID     = 0x03; // uint8_t

    // Script section header, relative to ScriptStart. After the 32 byte header comes an 8 byte
    // name per group, a uint32_t per extra (music/tutorial) block, then 32 uint16_t script entry
    // offsets per group. All offsets are relative to ScriptStart.
    CONST_PTR HeaderGroupCount  = 0x02; // uint8_t
    CONST_PTR HeaderStringTable = 0x04; // uint16_t offset to string table, also the end of script code.
    CONST_PTR HeaderExtraCount  = 0x06; // uint16_t
    CONST_PTR HeaderSize        = 0x20;
    CONST_PTR GroupNameLength   = 8;
    CONST_PTR ScriptsPerGroup   = 32;
};

struct WorldOffsets
{
    CONST_PTR WorldX = 0xE56FC; // int32_t
    CONST_PTR WorldY = 0xE5700; // int32_t
    CONST_PTR WorldZ = 0xE5704; // int32_t

    // 16 encounter tables, 4 sets each, 14 in each of those. Each table has 2 byte header. 2048 total.
    CONST_PTR EncounterStart = 0xBD9E8;

    // Add offset from GameData to get to memory address.
    CONST_PTR ScriptStart = 0xD0B6A;

    // Subtract this from a desired memory address, then divide by two to get the value to use in jump instruction.
    CONST_PTR JumpStart = 0xD09EC;
};

// World map leader model loading. See Docs/World Map Models.md.
struct WorldModelOffsets
{
    CONST_PTR LeaderArchive = 0xC74C4;  // 3 x (u32 LBA, u32 bytes): Cloud, Tifa, Cid.
    CONST_PTR LeaderFile    = 0x14A600; // Where a leader file is read to.
    CONST_PTR Matrices      = 0x14FC00; // Native bone matrices and draw packets.
    CONST_PTR DrawEnd       = 0x156000; // Next live buffer.
    CONST_PTR MapFile       = 0x13A7CC; // World init decompresses the map's file here, over the leader's memory.
    CONST_PTR MapFileCopy   = 0x190000; // Or, when 0x800E567C is set, another file here that it copies there.

    CONST_PTR MatricesInstruction = 0xB6A7C;    // ori a1, a1, 0xFC00
    CONST_U32 MatricesOriginal    = 0x34A5FC00;

    CONST_PTR PartyMembers      = 0x9D391;  // 3 x u8 character IDs the leader is chosen from.
    CONST_PTR LeaderFlags       = 0x1159E8; // 3 x s8: negative when that leader is not loaded, which makes the game load it on next use.
    CONST_PTR LeaderReady       = 0x115A48; // u32; while 0 the game treats the leader model as unavailable.
    CONST_PTR LeaderIndex       = 0x115A5C; // u32
    CONST_PTR LoadPending       = 0x115A60; // u32
    CONST_U32 EmptySector       = 0x14;     // ISO path table: first u32 is 1, so it decompresses to nothing.
    CONST_U32 EmptySectorBytes  = 0x800;
};

// Converts a memory address into a jump address that world scripts can use
inline uint16_t getJumpAddress(uintptr_t memAddress)
{
    uintptr_t jumpStart = memAddress - WorldOffsets::JumpStart;
    return (uint16_t)(jumpStart / 2);
}

struct CharacterID
{
    CONST_U8 Cloud    = 0;
    CONST_U8 Barret   = 1;
    CONST_U8 Tifa     = 2;
    CONST_U8 Aerith   = 3;
    CONST_U8 RedXIII  = 4;
    CONST_U8 Yuffie   = 5;
    CONST_U8 CaitSith = 6;
    CONST_U8 Vincent  = 7;
    CONST_U8 Cid      = 8;
};

// Field global model ID of each character, which differs from the character ID order.
inline uint8_t getFieldGlobalModelID(uint8_t characterID)
{
    static constexpr uint8_t GlobalModelIDs[] = { 1, 3, 4, 2, 5, 7, 8, 9, 6 };
    return characterID < 9 ? GlobalModelIDs[characterID] : 0;
}

// Character data exists for each of the cast of playabale characters and these stats are all saved onto memory card.
// When you enter a battle, relevant fields from this are copied into Battle Allies, etc
// Therefore, changing Current HP on character data while in a battle has no effect.
struct CharacterDataOffsets
{
    CONST_PTR Cloud     = 0x9C738;
    CONST_PTR Barret    = 0x9C7BC;
    CONST_PTR Tifa      = 0x9C840;
    CONST_PTR Aerith    = 0x9C8C4;
    CONST_PTR RedXIII   = 0x9C948;
    CONST_PTR Yuffie    = 0x9C9CC;
    CONST_PTR CaitSith  = 0x9CA50;
    CONST_PTR Vincent   = 0x9CAD4;
    CONST_PTR Cid       = 0x9CB58;

    CONST_PTR Characters[] = { Cloud, Barret, Tifa, Aerith, RedXIII, Yuffie, CaitSith, Vincent, Cid };

    CONST_PTR ID                = 0x00;
    CONST_PTR Level             = 0x01;
    CONST_PTR Strength          = 0x02;
    CONST_PTR Vitality          = 0x03;
    CONST_PTR Magic             = 0x04;
    CONST_PTR Spirit            = 0x05;
    CONST_PTR Dexterity         = 0x06;
    CONST_PTR Luck              = 0x07;
    CONST_PTR StrengthBonus     = 0x08;
    CONST_PTR VitalityBonus     = 0x09;
    CONST_PTR MagicBonus        = 0x0A;
    CONST_PTR SpiritBonus       = 0x0B;
    CONST_PTR DexterityBonus    = 0x0C;
    CONST_PTR LuckBonus         = 0x0D;
    CONST_PTR CurrentLimitLevel = 0x0E;
    CONST_PTR CurrentLimitBar   = 0x0F;
    CONST_PTR Name              = 0x10;
    CONST_PTR LearnedLimits     = 0x22; // uint16_t bit mask
    CONST_PTR CurrentHP         = 0x2C;
    CONST_PTR MaxHP             = 0x38;

    CONST_PTR EquippedWeapon    = 0x1C; // uint8_t
    CONST_PTR EquippedArmor     = 0x1D; // uint8_t
    CONST_PTR EquippedAccessory = 0x1E; // uint8_t

    CONST_PTR WeaponMateria[] = { 0x40, 0x44, 0x48, 0x4C, 0x50, 0x54, 0x58, 0x5C };
    CONST_PTR ArmorMateria[]  = { 0x60, 0x64, 0x68, 0x6C, 0x70, 0x74, 0x78, 0x7C };
};

inline uintptr_t getCharacterDataOffset(uint8_t characterID)
{
    switch (characterID)
    {
        case 0: return CharacterDataOffsets::Cloud;
        case 1: return CharacterDataOffsets::Barret;
        case 2: return CharacterDataOffsets::Tifa;
        case 3: return CharacterDataOffsets::Aerith;
        case 4: return CharacterDataOffsets::RedXIII;
        case 5: return CharacterDataOffsets::Yuffie;
        case 6: return CharacterDataOffsets::CaitSith;
        case 7: return CharacterDataOffsets::Vincent;
        case 8: return CharacterDataOffsets::Cid;

        // Kalm flashback
        case 9:  return CharacterDataOffsets::CaitSith;
        case 10: return CharacterDataOffsets::Vincent;
    }

    return CharacterDataOffsets::Cloud;
}

inline std::string getCharacterName(uint8_t characterID)
{
    switch (characterID)
    {
        case 0: return "CLOUD";
        case 1: return "BARRET";
        case 2: return "TIFA";
        case 3: return "AERITH";
        case 4: return "REDXIII";
        case 5: return "YUFFIE";
        case 6: return "CAITSITH";
        case 7: return "VINCENT";
        case 8: return "CID";

        // Kalm flashback
        case 9:  return "CLOUD";
        case 10: return "SEPHIROTH";
    }

    return "CLOUD";
}

struct PlayerOffsets
{
    CONST_PTR Players[] = { 0x9D84C, 0x9DC8C, 0x9E0CC };

    CONST_PTR CoverChance   = 0x01;
    CONST_PTR Strength      = 0x02;
    CONST_PTR Vitality      = 0x03;
    CONST_PTR Magic         = 0x04;
    CONST_PTR Spirit        = 0x05;
    CONST_PTR Speed         = 0x06;
    CONST_PTR Luck          = 0x07;
    CONST_PTR PhysAttack    = 0x08;
    CONST_PTR PhysDefense   = 0x0A;
    CONST_PTR MagicAttack   = 0x0C;
    CONST_PTR MagicDefense  = 0x0E;
    CONST_PTR CurrentHP     = 0x10;
    CONST_PTR MaxHP         = 0x12;
    CONST_PTR CurrentMP     = 0x14;
    CONST_PTR MaxMP         = 0x16;

    CONST_PTR LimitIDs  = 0xAC;             // uint8_t limit ID of each LimitData entry, 0x7F when empty. Limits execute as attack 0x80 + ID.
    CONST_PTR LimitData = 0xB4;             // Limits for the current limit level, 28-byte attack records (AttackData).

    CONST_PTR LimitBreakDisplay = 0x1B;     // uint8_t
    CONST_PTR EnemySkillMenu    = 0x348;    // List of 24 8-byte entries.
    CONST_PTR CharacterID       = 0x420;
};

struct BattleOffsets
{
    CONST_PTR ActiveFormationID = 0x62F54;  // uint16_t this will change during a fight if we transition to another formation
    CONST_PTR FormationID       = 0x707BC;  // uint16_t this will stay the same even after transition
    CONST_PTR DangerValue       = 0x7173C;

    // Battle Character Data Length = 104 bytes
    CONST_PTR Allies[]  = { 0xF83E0, 0xF8448, 0xF84B0 };
    CONST_PTR Enemies[] = { 0xF8580, 0xF85E8, 0xF8650, 0xF86B8, 0xF8720, 0xF8788 };

    CONST_PTR Status    = 0x00; // uint16_t
    CONST_PTR Level     = 0x09; // uint8_t
    CONST_PTR Strength  = 0x0D; // uint8_t
    CONST_PTR Magic     = 0x0E; // uint8_t
    CONST_PTR Evade     = 0x0F; // uint8_t
    CONST_PTR Speed     = 0x14; // uint8_t
    CONST_PTR Luck      = 0x15; // uint8_t
    CONST_PTR Defense   = 0x20; // uint16_t
    CONST_PTR MDefense  = 0x22; // uint16_t
    CONST_PTR EnemyID   = 0x24; // uint16_t
    CONST_PTR CurrentMP = 0x28; // uint16_t
    CONST_PTR MaxMP     = 0x2A; // uint16_t
    CONST_PTR CurrentHP = 0x2C; // uint32_t
    CONST_PTR MaxHP     = 0x30; // uint32_t
    CONST_PTR Gil       = 0x58; // uint32_t
    CONST_PTR Exp       = 0x5C; // uint32_t

    // Graphics Data
    CONST_PTR AllyModels[] = { 0x103200, 0x112200, 0x121200 };

    CONST_PTR ControllerInputs  = 0x62D78;  // uint16_t bitflags for controller state. Is stable even if buttons are remapped.
    CONST_PTR Inventory         = 0x1671B8; // 6 bytes per inventory. uint16_t item id, uint8_t quantity, other 3 bytes unknown.
};

// Player model loading in the battle overlay. Verified on US and every supported CSR edition.
struct BattleModelOffsets
{
    CONST_PTR PlayerArchive = 0xE8068; // Disc LBA/length (uint32_t pair) of each player model, by character ID. HiCloud is entry 16.
    CONST_PTR LoadSlots     = 0xFA9C4; // Per party member: uint16_t model load ID (character ID), uint16_t physical party slot.
    CONST_PTR Bodies        = 0xF8384; // uint32_t pointer to the loaded body in each physical party slot.
};

struct BattleMenuOffsets
{
    CONST_PTR ActivePlayer = 0xF38A0; // uint8_t, index of party member whos menu is open currently.
    CONST_PTR PlayerMenu[] = { 0xF90BF, 0xF92FF, 0xF953F };

    CONST_PTR MenuIndex      = 0x00; // uint8_t index for menu item selected (eg Attack = 0, Item = 3)
    CONST_PTR ItemMenuScroll = 0x09; // uint8_t number of items we've scrolled down by
    CONST_PTR ItemMenuIndex  = 0x12; // uint8_t which line of the item window we're highlighting
};

struct BattleStateOffsets
{
    CONST_PTR Allies[] = { 0xF5BBA, 0xF5BFE, 0xF5C42 };
    CONST_PTR Enemies[] = { 0xF5CCA, 0xF5D0E, 0xF5D52, 0xF5D96, 0xF5DDA, 0xF5E1E };

    CONST_PTR ATBRate   = 0x00;
    CONST_PTR ATB       = 0x02;
    CONST_PTR HPDisplay = 0x3A;
};

struct BattleSceneOffsets
{
    CONST_PTR SceneStart    = 0xF5CAC;
    CONST_PTR AttackIDList  = 0x840; // fixed-size array of 32 uint16_t
    CONST_PTR AttackNames   = 0x880; // fixed-size array of 32 of 32-byte FF7 strings

    // Enemy Data Length = 184 bytes
    // This data stays static and each formation has instances made up of these enemies.
    CONST_PTR Enemies[] = { 0xF5F44, 0xF5FFC, 0xF60B4 };

    // Per-enemy (relative to each Enemies[] entry):
    CONST_PTR EnemyAttackIDs = 0x48; // fixed-size array of 16 uint16_t attack IDs (0xFFFF = none)

    CONST_PTR Name          = 0x00; // 32 byte string
    CONST_PTR Level         = 0x20;
    CONST_PTR Speed         = 0x21;
    CONST_PTR Luck          = 0x22;
    CONST_PTR Evade         = 0x23;
    CONST_PTR Strength      = 0x24;
    CONST_PTR Defense       = 0x25;
    CONST_PTR Magic         = 0x26;
    CONST_PTR MagicDefense  = 0x27;
    CONST_PTR ElementTypes  = 0x28; // List of uint8_t with 8 entries.
    CONST_PTR ElementRates  = 0x30; // List of uint8_t with 8 entries.

    // Drop/Steals
    CONST_PTR DropRates[] = { 0x88, 0x89, 0x8A, 0x8B };
    CONST_PTR DropIDs[]   = { 0x8C, 0x8E, 0x90, 0x92 };

    CONST_PTR AP          = 0x9E; // uint16_t amount of AP points received from this enemy.
    CONST_PTR MorphItemID = 0xA0; // uint16_t item the enemy can be morphed into. 0xFFFF if none.
};

struct DropType
{
    CONST_U8 Accessory  = 0b1001;
    CONST_U8 Armor      = 0b1000;
    CONST_U8 Item       = 0b0000;
    CONST_U8 Weapon     = 0b0100;
};

struct ElementType
{
    CONST_U8 Types[] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E };

    CONST_U8 Fire       = 0x00;
    CONST_U8 Ice        = 0x01;
    CONST_U8 Bolt       = 0x02;
    CONST_U8 Earth      = 0x03;
    CONST_U8 Bio        = 0x04;
    CONST_U8 Gravity    = 0x05;
    CONST_U8 Water      = 0x06;
    CONST_U8 Wind       = 0x07;
    CONST_U8 Holy       = 0x08;
    CONST_U8 Health     = 0x09;
    CONST_U8 Cut        = 0x0A;
    CONST_U8 Hit        = 0x0B;
    CONST_U8 Punch      = 0x0C;
    CONST_U8 Shoot      = 0x0D;
    CONST_U8 Scream     = 0x0E;
    CONST_U8 None       = 0xFF;
};

inline std::string getElementTypeName(uint8_t id)
{
    switch (id)
    {
        case 0:  return "Fire";
        case 1:  return "Ice";
        case 2:  return "Bolt";
        case 3:  return "Earth";
        case 4:  return "Bio";
        case 5:  return "Gravity";
        case 6:  return "Water";
        case 7:  return "Wind";
        case 8:  return "Holy";
        case 9:  return "Health";
        case 10: return "Cut";
        case 11: return "Hit";
        case 12: return "Punch";
        case 13: return "Shoot";
        case 14: return "Scream";
    }

    return "None";
}

struct ElementRate
{
    CONST_U8 Rates[] = { 0x00, 0x02, 0x04, 0x05, 0x06, 0x07 };

    CONST_U8 Death          = 0x00;
    CONST_U8 DoubleDamage   = 0x02;
    CONST_U8 HalfDamage     = 0x04;
    CONST_U8 NullifyDamage  = 0x05;
    CONST_U8 Absorb         = 0x06;
    CONST_U8 FullCure       = 0x07;
    CONST_U8 None           = 0xFF;
};

inline std::string getElementRateName(uint8_t id)
{
    switch (id)
    {
        case 0x00: return "Death";
        case 0x02: return "Double Damage";
        case 0x04: return "Half Damage";
        case 0x05: return "Nullify Damage";
        case 0x06: return "Absorb";
        case 0x07: return "Full Cure";
    }

    return "None";
}

struct StatusFlags
{
    CONST_U16 None       = 0;
    CONST_U16 Dead       = (1 << 0);
    CONST_U16 NearDeath  = (1 << 1);
    CONST_U16 Sleep      = (1 << 2);
    CONST_U16 Poison     = (1 << 3);
    CONST_U16 Sadness    = (1 << 4);
};

struct MenuOffsets
{
    CONST_PTR MenuOpenFlag      = 0x62FC0;  // int32_t reads 0xFFFFFFFF while no menu is up and 0x00000001 while one is.
    CONST_PTR ItemListScroll    = 0x1D3DF0; // uint8_t rows scrolled from the top of the item list
    CONST_PTR ItemListCursor    = 0x1D3DF9; // uint8_t highlighted row within the visible window
    CONST_PTR ItemTargetActive  = 0x1D3E48; // uint8_t item screen focus/depth. 1 = browsing the item list, 2 = a character target is being chosen for the highlighted item.

    // Red popup box in menu. 
    CONST_PTR ItemPopupText   = 0x1D3E60; // Three FF-encoded, 0xFF-terminated line slots at a 0x22 (34-byte) stride.
    CONST_PTR ItemPopupStride = 0x22;
    CONST_PTR PopupPhaseA     = 0x62DDB; // uint8_t open-state flag, set to 2 while the box is up (1 = opening frame).
    CONST_PTR PopupTimer      = 0x62DE0; // uint8_t open-state flag, set to 2 while the box is up (1 = opening frame).
    CONST_PTR PopupPhaseB     = 0x62DE5; // uint8_t frames remaining. the game decrements it 1/frame and closes the box when it hits 0.
    CONST_PTR PopupTextPtr    = 0x62EB8; // uint32_t PS1 pointer to the popup's text. Needs to be set on first popup usage.
    CONST_PTR PopupTextColor  = 0x62DDC; //uint8 text color / style, also lazily initialized(2 on fresh boot = renders red; 7 = white).
    
    CONST_U8 PopupColorWhite = 7;

    // Menu portraits are read from disc through this kernel table, both for the party and for menus
    // that show every character. Identical on US and every supported CSR edition.
    CONST_PTR PortraitArchive = 0x48FE8; // Disc LBA/length (uint32_t pair) of each portrait TIM, by character ID.
    CONST_PTR PortraitsDirty  = 0x71E34; // uint8_t when 1 the party portraits reload on the next menu transition.

    // The name entry overlay (NAMEMENU.MNU, loaded at 0x801D0000) carries its own portraits and names.
    CONST_PTR NameEntryCharacter      = 0x9ABF6;  // int16_t menu argument: the character being named.
    CONST_PTR NameEntryIndex          = 0x1D9048; // int32_t the name menu's copy of the argument, stored as it starts.
    CONST_PTR NameEntryPortraits      = 0x1D1E7C; // 8bpp 48x48 portrait TIMs by character ID.
    CONST_PTR NameEntryPortraitStride = 0xB24;
    CONST_PTR NameEntryDefaults       = 0x1D8E6C; // 12-byte FF-encoded default names by character ID.
};

struct ShopOffsets
{
    CONST_PTR ShopStart  = 0x1D4714;
    CONST_PTR ShopStride = 84;

    // uint8_t thats set to 0 for Buy, 1 for Sell, and 2 for Exit.
    CONST_PTR MenuIndex = 0x1D95F2;

    // All prices are stored in uint32_t and are just an array of them in order of:
    // Items, Weapons, Armor, Accessories.
    CONST_PTR PricesStart = 0x1D6854;

    // All materia prices are stored in uint32_t
    CONST_PTR MateriaPricesStart = 0x1D6E54;
};

// KERNEL.BIN data loaded into PS1 RAM
struct KernelOffsets
{
    // Section 5: Item data. 128 records, 28-byte stride.
    CONST_PTR ItemDataStart  = 0x722CC;
    CONST_PTR ItemDataStride = 28;

    // Within-record field offsets (add to ItemDataStart + id * ItemDataStride).
    // RestrictionMask is a uint16 bitmask where a SET bit RESTRICTS the action (verified against a
    // memory dump: Potion=0xFFF8 sell/battle/menu, Save Crystal=0xFFFB menu-only). 
    // Note: The ffrtt wiki describes the polarity backwards.
    //   bit 0 (0x01): 0 = can be sold
    //   bit 1 (0x02): 0 = can be used in battle
    //   bit 2 (0x04): 0 = can be used in menu out of battle
    CONST_PTR ItemRestrictionMask = 0x0A;

    CONST_PTR ItemTargetFlags   = 0x0C; // uint8 where bit 0 (0x01) enables the target-selection cursor and 0x00 = no target.
    CONST_U16 ItemMaskMenuOnly  = 0xFFFB; // Restriction mask for a menu-only, non-battle, non-sellable item (matches Save Crystal).

    // Section 20: Item names. A table of 128 uint16 offsets (relative to ItemNamesStart), each pointing to an FF-text string.
    // Name address = ItemNamesStart + read<uint16_t>(ItemNamesStart + id * 2)
    CONST_PTR ItemNamesStart = 0x672AC;

    // Scratch/padding immediately after the resident kernel text block (~1KB of 0x00), reachable as a uint16 offset from ItemNamesStart.
    // Use it to park custom name strings instead of overwriting an existing entry's text.
    CONST_PTR NameScratch = 0x69086;

    // Section 9: Ability names. A table of 256 uint16 offsets (relative to AbilityNamesStart), each pointing to a
    // color-coded FF-text string. Limit break names are entries 128 onwards, by limit ID.
    CONST_PTR AbilityNamesStart = 0x668A6;
    CONST_PTR LimitNameOffsets  = AbilityNamesStart + 128 * 2;

    // Section 3: Battle and growth data (resident at 0x80082268). Each character has a 56-byte block; at
    // +0x0C it lists their 12 limit breaks as attack IDs (0x80 + limit ID, 0xFF empty), three per limit level.
    CONST_PTR CharacterLimits      = 0x82274;
    CONST_PTR CharacterBlockStride = 56;

    // Character AI: 12 uint16 offsets (relative to CharacterAI) by character ID, each to a block of 16
    // event script offsets in the enemy AI format.
    CONST_PTR CharacterAI = 0x82884;

    // Section 6: Weapon data, 128 records by weapon ID (item ID - 128). Section 7: Armor data, 32 records by
    // armor ID (item ID - 256). Each has a uint16 equip mask with a bit per character ID (Young Cloud 9, Sephiroth 10).
    CONST_PTR WeaponDataStart    = 0x738A0;
    CONST_PTR WeaponDataStride   = 44;
    CONST_PTR WeaponEquipMask    = 0x0E;
    CONST_PTR WeaponMateriaSlots = 0x1C; // 8 bytes, 0 or 4 = no slot.
    CONST_PTR ArmorDataStart     = 0x71E44;
    CONST_PTR ArmorDataStride    = 36;
    CONST_PTR ArmorEquipMask     = 0x12;
};

struct SavemapOffsets
{
    CONST_PTR Start = 0x9C6E4;

    // These are IronMog specific values we store and fetch from an unused spot in the save map.
    // This area from 0x0B5C to 0x0B7C is 32 bytes of unused data.
    CONST_PTR IronMogSave        = Start + 0x0B5C;  // 2 Bytes for the ASCII letters IM to know we've been here.
    CONST_PTR IronMogVersion     = Start + 0x0B5E;  // A save data format version number, uint8_t
    CONST_PTR IronMogSeed        = Start + 0x0B5F;  // uint32_t seed used in current playthrough
    CONST_PTR IronMogPermadeath  = Start + 0x0B63;  // uint16_t used by permadeath to track dead characters

    CONST_PTR BuggyHighwindPosition = Start + 0x0F74;
};

// AKAO sound driver, see Docs/Sound Driver.md
struct AKAOOffsets
{
    CONST_PTR CommandTable    = 0x49548;  // uint32_t[256] handler pointers indexed by AKAO command ID
    CONST_PTR MusicFadeDelta  = 0x62F2C;  // int32_t added to MusicVolume every driver tick while fading
    CONST_PTR MusicFadeTicks  = 0x62F44;  // int16_t driver ticks left in the fade, 0 when not fading
    CONST_PTR MusicVolume     = 0x62F5C;  // uint32_t 16.16 fixed point master music volume, integer part is masked with 0x7F
    CONST_PTR CommandBusy     = 0x62F8C;  // uint32_t 1 while the game is adding a command to the queue
    CONST_PTR CommandCount    = 0x63010;  // uint32_t commands in the queue, the driver empties it every tick
    CONST_PTR CommandQueue    = 0x81DC8;  // Queued commands, command ID at +0 followed by uint32_t arguments
    CONST_PTR CommandStride   = 0x24;

    // Each music player has 24 tracks, one per SPU voice.
    CONST_PTR MusicTracks       = 0x96608;  // Main music player
    CONST_PTR MusicTracksActive = 0x9A108;  // uint32_t mask of active main music tracks
    CONST_PTR Music2Tracks      = 0x97EC8;  // Second music player used when cross-fading songs
    CONST_PTR Music2TracksActive= 0x9A168;  // uint32_t mask of active second music tracks
    CONST_PTR TrackStride       = 0x108;

    // Fields on each track
    CONST_PTR TrackVoiceVolume  = 0x104;    // int16_t left then right volume sent to the SPU voice
};