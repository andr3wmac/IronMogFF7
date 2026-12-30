#include "LiveModFF7Core/game/modules/WorldModelManager.h"
#include "LiveModFF7Core/game/FieldModelFormats.h"
#include "LiveModFF7Core/game/GameManager.h"
#include "LiveModFF7Core/game/MemoryOffsets.h"
#include "LiveModFF7Core/utilities/Logging.h"
#include "LiveModFF7Core/utilities/Utilities.h"

#include <algorithm>
#include <chrono>
#include <cstring>

static constexpr uint32_t RamMask = 0x1FFFFF;
static constexpr uint32_t FileAddress = 0x80000000 | WorldModelOffsets::LeaderFile;
static constexpr uint32_t BcxPointerBase = 0x80000000; // Pointers in a captured body are offsets from this.

// Leader file layout: two section offsets, the model section's count and pointer, then the model.
static constexpr uint32_t ModelHeader = 0x18;
static constexpr uint32_t ModelHeaderBytes = 0x24;
static constexpr uint32_t Skeleton = ModelHeader + ModelHeaderBytes;

static const char* LeaderNames[] = {"Cloud", "Tifa", "Cid"};
static const char* GlobalModelNames[] = {"Cloud", "Aerith", "Barret", "Tifa", "Red XIII", "Cid", "Yuffie", "Cait Sith", "Vincent"};
static constexpr std::array<uint8_t, 3> LeaderGlobalIDs = {1, 4, 6};

// Byte sizes of the three leader files, identical on US and CSR, which identify the resident table.
static constexpr std::array<uint32_t, 3> LeaderFileBytes = {0x3093, 0x33AB, 0x314F};

// Where each native leader file's texture section starts (WM0-2.BSZ, the same on US and CSR). The
// load callback uploads that section before model initialization writes any draw buffer, so moved
// buffers may cover it but nothing before it.
static constexpr std::array<uint32_t, 3> LeaderTextureOffsets = {0x4760, 0x4CA8, 0x50E0};

// Frame counts of each leader's clips. Clip 0 stands and clip 1 runs; a replacement plays its standing
// pose for the others, over the same number of frames.
static const std::array<std::vector<uint16_t>, 3> LeaderClipFrames = {{
    {1, 15, 20, 24, 15, 15, 30, 30, 15, 6},
    {1, 15, 20, 24, 14, 14, 30, 8, 20, 30, 20},
    {1, 15, 20, 24, 19, 19, 30, 60, 20, 8},
}};

// Where the game's own clips hold the leader's root relative to its standing pose, in file units
// (negative Y is up): clip 2 sits on a chocobo, clip 3 rides it at a run, clips 4 and 5 mount and
// dismount. A replacement plays its standing pose for these, lifted to the same place.
struct RootOffset
{
    int16_t x, y, z;
};
static const std::array<std::array<RootOffset, 4>, 3> RidingRootOffsets = {{
    {{{0, -446, 243}, {0, -613, 150}, {0, -446, 243}, {0, -446, 243}}},
    {{{0, -471, 152}, {0, -651, 123}, {0, -471, 152}, {0, -471, 152}}},
    {{{0, -430, 213}, {0, -599, 112}, {0, -430, 213}, {0, -430, 213}}},
}};
static constexpr uint32_t FirstRidingClip = 2;

uintptr_t leaderEntry(uint8_t index)
{
    return WorldModelOffsets::LeaderArchive + index * 8;
}

// Retail loader code confirms the world overlay, and with it the disc table, is resident. The file
// sizes are never changed by a redirect of another leader.
bool worldLoaderPresent(GameManager* game)
{
    return game->read<uint32_t>(0xB69D4) == 0x3C068014 && game->read<uint32_t>(0xB6A08) == 0x0C00CF9D &&
           game->read<uint32_t>(0xB6A0C) == 0x34C6A600 && game->read<uint32_t>(0xB6A78) == 0x3C058014 &&
           (game->read<uint32_t>(WorldModelOffsets::MatricesInstruction) & 0xFFFF0000) == (WorldModelOffsets::MatricesOriginal & 0xFFFF0000);
}

// The leader the world module is about to load: Cloud while he is in the party, otherwise Tifa, then Cid.
uint8_t expectedLeader(GameManager* game)
{
    std::array<uint8_t, 3> party;
    game->read(WorldModelOffsets::PartyMembers, 3, party.data());
    if (party[0] == CharacterID::Cloud || party[1] == CharacterID::Cloud || party[2] == CharacterID::Cloud)
    {
        return 0;
    }
    if (std::find(party.begin(), party.end(), CharacterID::Tifa) != party.end())
    {
        return 1;
    }
    return std::find(party.begin(), party.end(), CharacterID::Cid) != party.end() ? 2 : 0;
}

template <typename T> void put(std::vector<uint8_t>& data, uint32_t offset, T value)
{
    std::memcpy(data.data() + offset, &value, sizeof(T));
}

uint32_t align4(uint32_t value)
{
    return (value + 3) & ~3u;
}

void WorldModelManager::setup(GameManager* gameManager)
{
    game = gameManager;
    BIND_EVENT(game->onStart, WorldModelManager::onStart);
    BIND_EVENT(game->onExit, WorldModelManager::onExit);
    BIND_EVENT(game->onLoadUpdate, WorldModelManager::onLoadUpdate);
}

void WorldModelManager::setLeader(uint8_t index, uint8_t newGlobalID)
{
    if (index >= leaders.size() || newGlobalID < 1 || newGlobalID > 9)
    {
        return;
    }
    uint8_t value = newGlobalID == LeaderGlobalIDs[index] ? 0 : newGlobalID;
    if (leaders[index] == value)
    {
        return;
    }
    if (phase != Phase::Idle)
    {
        finish("The leader swaps changed during a world map load.", false);
    }
    leaders[index] = value;
    status = hasLeaders() ? "Waiting for a world map load." : "No world map leader swaps.";
}

void WorldModelManager::clearLeaders()
{
    if (phase != Phase::Idle)
    {
        finish("The leader swaps were cleared during a world map load.", false);
    }
    leaders.fill(0);
    status = "No world map leader swaps.";
}

bool WorldModelManager::hasLeaders() const
{
    return std::any_of(leaders.begin(), leaders.end(), [](uint8_t id) { return id != 0; });
}

void WorldModelManager::onStart()
{
    // A load can replace all of RAM; never restore a previous attempt's edits into it. A leader
    // already loaded is left alone.
    phase = Phase::Idle;
    entryRedirected = false;
    buffersMoved = false;
    nativeEntriesKnown = false;
    mapReload = false;
    awaitReset = false;
    lastModule = game->read<uint8_t>(GameOffsets::CurrentModule);
    lastLzsStart = game->read<uint32_t>(KernelReadOffsets::LzsOutputStart) & RamMask;
    mapLoads = lastModule == GameModule::World ? 1 : 0; // Connecting on the world map: its map has loaded.
}

void WorldModelManager::onExit()
{
    release();
}

void WorldModelManager::onLoadUpdate()
{
    uint8_t module = game->read<uint8_t>(GameOffsets::CurrentModule);
    if (module != lastModule)
    {
        lastModule = module;
        if (phase != Phase::Idle)
        {
            finish("The world map was left before the leader was verified.", true);
        }
        // Entering the world module loads its overlay, which loads the leader.
        nativeEntriesKnown = false;
        mapReload = false;
        awaitReset = false;
        mapLoads = 0;
        if (module == GameModule::World && hasLeaders())
        {
            phase = Phase::AwaitOverlay;
            status = "Waiting for the world map loader.";
        }
    }

    // World init decompresses the map's file over the leader's memory before it loads the leader. The
    // file is large, so this is seen long before that load; the destination stays until the next one.
    // Nothing else in the overlay decompresses to either address.
    auto isMapFile = [](uint32_t address) { return address == WorldModelOffsets::MapFile || address == WorldModelOffsets::MapFileCopy; };
    uint32_t lzsStart = game->read<uint32_t>(KernelReadOffsets::LzsOutputStart) & RamMask;
    bool mapLoad = module == GameModule::World && isMapFile(lzsStart) && !isMapFile(lastLzsStart);
    lastLzsStart = lzsStart;
    if (mapLoad)
    {
        ++mapLoads;
        if (hasLeaders())
        {
            onMapLoad();
        }
    }

    if (phase == Phase::Idle)
    {
        return;
    }

    // Waiting for the game to use a replaced leader needs no fast polling: a map load that would
    // overwrite it is seen long before its leader load.
    if (phase != Phase::AwaitInit)
    {
        game->requestFastUpdates();
    }
    if (!worldLoaderPresent(game))
    {
        return;
    }

    if (phase == Phase::AwaitOverlay)
    {
        prepareLeader();
    }
    else if (phase == Phase::AwaitNative)
    {
        awaitNative();
    }
    else if (phase == Phase::Quiesce)
    {
        replaceLeader();
    }
    else
    {
        awaitInit();
    }
}

// A leader file for the captured body, laid out for its load address like the game's own: header,
// model header, skeleton, parts, clips, then the body's data, the extra clips' data and an empty
// texture section.
bool WorldModelManager::buildFile(const FieldModelBody& body, uint8_t index)
{
    const std::vector<uint16_t>& frames = LeaderClipFrames[index];
    uint32_t clipCount = uint32_t(frames.size());

    // The captured metadata is the skeleton, the parts and three clips: stand, walk and run.
    uint32_t partsOffset = 0, bones = 0, parts = 0;
    for (bones = 1; bones <= 64 && partsOffset == 0; ++bones)
    {
        uint32_t rest = uint32_t(body.metadata.size()) - bones * 4 - 3 * 16;
        if (body.metadata.size() > bones * 4 + 3 * 16 && rest % 32 == 0)
        {
            const FieldPartDescriptor* first = (const FieldPartDescriptor*)(body.metadata.data() + bones * 4);
            if (first->data == BcxPointerBase + 8)
            {
                partsOffset = bones * 4;
                parts = rest / 32;
            }
        }
    }
    bones = partsOffset / 4;
    if (partsOffset == 0 || parts == 0 || parts > 64)
    {
        return false;
    }

    const FieldPartDescriptor* sourceParts = (const FieldPartDescriptor*)(body.metadata.data() + partsOffset);
    const FieldAnimationDescriptor* sourceClips = (const FieldAnimationDescriptor*)(body.metadata.data() + partsOffset + parts * 32);
    const FieldAnimationDescriptor& stand = sourceClips[0];
    const FieldAnimationDescriptor& run = sourceClips[2];

    // The standing pose animates nothing (Cait Sith's and Yuffie's span two frames), so its data ends
    // where its rotation streams would start.
    uint32_t standOffset = stand.data - BcxPointerBase;
    uint32_t standBytes = align4(stand.rotationOffset + stand.animatedRotations * stand.frames);
    if (stand.animatedRotations != 0 || stand.animatedTranslations != 0 || standOffset + standBytes > body.geometry.size())
    {
        return false;
    }

    uint32_t clipsOffset = Skeleton + bones * 4 + parts * 32;
    uint32_t geometryOffset = align4(clipsOffset + clipCount * 16);
    uint32_t posesOffset = align4(geometryOffset + uint32_t(body.geometry.size()));
    // Each extra clip's copy of the pose gets three more static translations, for its root.
    uint32_t staticsEnd = stand.staticOffset + stand.staticTranslations * 2;
    uint32_t poseBytes = align4(std::max(standBytes, staticsEnd + 3 * 2));
    if (staticsEnd > standBytes || stand.staticTranslations > 0xFF - 3 - 1)
    {
        return false;
    }
    uint32_t textureOffset = posesOffset + (clipCount - 2) * poseBytes;
    uint32_t size = textureOffset + 8;

    file.assign(size, 0);
    put<uint32_t>(file, 0x00, 2);
    put<uint32_t>(file, 0x04, 8);
    put<uint32_t>(file, 0x08, textureOffset - 4);
    put<uint32_t>(file, 0x0C, 1);
    put<uint32_t>(file, 0x10, FileAddress + ModelHeader);
    put<uint32_t>(file, 0x14, textureOffset - 12);

    put<uint16_t>(file, ModelHeader + 0x00, 0xFF01);
    file[ModelHeader + 0x02] = uint8_t(bones);
    file[ModelHeader + 0x03] = uint8_t(parts);
    file[ModelHeader + 0x04] = uint8_t(clipCount);
    put<uint16_t>(file, ModelHeader + 0x16, 0x0200); // Scale.
    put<uint16_t>(file, ModelHeader + 0x18, uint16_t(bones * 4));
    put<uint16_t>(file, ModelHeader + 0x1A, uint16_t(bones * 4 + parts * 32));
    put<uint32_t>(file, ModelHeader + 0x1C, FileAddress + Skeleton);

    std::memcpy(file.data() + Skeleton, body.metadata.data(), bones * 4);
    std::memcpy(file.data() + geometryOffset, body.geometry.data(), body.geometry.size());

    uint32_t relocation = FileAddress + geometryOffset - BcxPointerBase;
    uint32_t packetBytes = 0;
    for (uint32_t p = 0; p < parts; ++p)
    {
        FieldPartDescriptor part = sourceParts[p];
        part.data += relocation;
        part.packets = 0;
        packetBytes += part.packetBytes * 2;
        std::memcpy(file.data() + Skeleton + bones * 4 + p * 32, &part, sizeof(part));
    }

    for (uint32_t c = 0; c < clipCount; ++c)
    {
        FieldAnimationDescriptor clip = c == 1 ? run : stand;
        if (c < 2)
        {
            clip.data += relocation;
        }
        else
        {
            // Each extra clip gets its own copy of the pose, since initialization processes clip data in place.
            uint32_t pose = posesOffset + (c - 2) * poseBytes;
            std::memcpy(file.data() + pose, body.geometry.data() + standOffset, standBytes);
            clip.frames = frames[c];

            // Give the root its own translation values, moved for the clips that ride a chocobo.
            // Its settings follow the block's leading word: translation indexes at +4, 0xFF for none.
            RootOffset offset = c - FirstRidingClip < 4 ? RidingRootOffsets[index][c - FirstRidingClip] : RootOffset{0, 0, 0};
            int16_t moves[3] = {offset.x, offset.y, offset.z};
            uint8_t* root = file.data() + pose + 4;
            for (uint32_t axis = 0; axis < 3; ++axis)
            {
                int16_t value = 0;
                if (root[4 + axis] < stand.staticTranslations)
                {
                    std::memcpy(&value, file.data() + pose + stand.staticOffset + root[4 + axis] * 2, 2);
                }
                put<int16_t>(file, pose + staticsEnd + axis * 2, int16_t(value + moves[axis]));
                root[4 + axis] = uint8_t(stand.staticTranslations + axis);
            }
            clip.staticTranslations = uint8_t(stand.staticTranslations + 3);
            clip.rotationOffset = uint16_t(staticsEnd + 3 * 2);
            clip.data = FileAddress + pose;
        }
        std::memcpy(file.data() + clipsOffset + c * 16, &clip, sizeof(clip));
    }

    // An empty texture section: its size, then no images.
    put<uint32_t>(file, textureOffset, 8);

    // The game puts the bone matrices and draw packets at a fixed address sized for its own leaders.
    // A larger body's buffers start earlier, in the room a smaller file leaves, to end where they must.
    uint32_t drawBytes = bones * 32 + packetBytes;
    uint32_t nativeMatrices = 0x80000000 | WorldModelOffsets::Matrices;
    uint32_t drawEnd = 0x80000000 | WorldModelOffsets::DrawEnd;
    matrices = nativeMatrices + drawBytes <= drawEnd ? nativeMatrices : (drawEnd - drawBytes) & ~3u;
    return FileAddress + size <= matrices;
}

// The overlay has just become resident and its initialization, which loads the leader, is about to
// run. Only edits the overlay's own image here: the leader's memory is scratch for other loads until
// the leader has loaded (writing the file this early hung the game on return from battle).
void WorldModelManager::prepareLeader()
{
    leaderIndex = expectedLeader(game);
    globalID = leaders[leaderIndex];
    if (globalID == 0)
    {
        finish("The leader for this party is not swapped.", false);
        return;
    }

    // On a map change the table may still hold the last attempt's redirects; it is the same table.
    std::array<uint64_t, 3> entries;
    game->read(WorldModelOffsets::LeaderArchive, sizeof(entries), (uint8_t*)entries.data());
    if (mapReload && nativeEntriesKnown)
    {
        entries = nativeEntries;
    }
    for (uint8_t i = 0; i < 3; ++i)
    {
        // The overlay is decompressed front to back, so its code is resident before this table is.
        if (uint32_t(entries[i] >> 32) != LeaderFileBytes[i] || uint32_t(entries[i]) == 0)
        {
            if (mapReload)
            {
                finish("The world map disc table was already changed; the original leader was kept.", true);
                return;
            }
            status = "Waiting for the world map disc table.";
            return;
        }
    }
    nativeEntries = entries;
    nativeEntriesKnown = true;
    nativeEntry = entries[leaderIndex];

    // The load callback's draw buffer address is fixed once it has run, which on a map change it has.
    // A fresh overlay still has the original, which a larger body moves.
    uint32_t compiledMatrices = residentMatrices();
    bool buffersFixed = mapReload || game->read<uint32_t>(WorldModelOffsets::MatricesInstruction) != WorldModelOffsets::MatricesOriginal;

    // Another leader's own file works where it has at least as many clips and fits before the buffers.
    auto native = std::find(LeaderGlobalIDs.begin(), LeaderGlobalIDs.end(), globalID);
    if (native != LeaderGlobalIDs.end())
    {
        uint8_t source = uint8_t(native - LeaderGlobalIDs.begin());
        if (LeaderClipFrames[source].size() >= LeaderClipFrames[leaderIndex].size() && FileAddress + LeaderTextureOffsets[source] <= compiledMatrices)
        {
            file.clear();
            firstEntry = entries[source];
            wantedEntry = firstEntry;
            game->write<uint64_t>(leaderEntry(leaderIndex), firstEntry);
            entryRedirected = true;
            phase = Phase::AwaitNative;
            status = "Leader redirected to another leader's file; waiting for the load.";
            LOG("World models: %s leads as %s, using the game's own file.", LeaderNames[leaderIndex], GlobalModelNames[globalID - 1]);
            return;
        }
    }

    const FieldModelBody* body = game->field.models.getCapturedBody(globalID);
    if (body == nullptr)
    {
        finish("No captured body for the leader yet; visit a field first. The original leader was kept.", false);
        return;
    }
    if (!buildFile(*body, leaderIndex))
    {
        finish("The captured body does not fit a leader file; the original leader was kept.", true);
        return;
    }

    // A larger body's draw buffers start earlier. The buffer address is an immediate in the load
    // callback, and the emulator keeps running code it has already compiled, so a patch made after the
    // callback first runs is ignored: the reload then put Red XIII's buffers at the native address,
    // past the end of their region, and the game hung on leaving the Highwind. So patch now, before
    // the first load, which then uses the moved buffers too, as does every later leader load this
    // visit. The first load reads a file that fits them, and is replaced straight after. Once fixed,
    // the buffers may start earlier than the body needs, as long as the file still ends before them.
    if (buffersFixed)
    {
        if (compiledMatrices > matrices || FileAddress + file.size() > compiledMatrices)
        {
            finish("The replacement's draw buffers don't fit where this visit's leader loads put them; the original leader was kept.", true);
            return;
        }
        matrices = compiledMatrices;
    }
    uint8_t firstSource = fittingFile(leaderIndex, matrices);
    if (firstSource == NoFile)
    {
        finish("The replacement's draw buffers would overlap every original leader file; the original leader was kept.", true);
        return;
    }
    if (!buffersFixed && matrices != (0x80000000 | WorldModelOffsets::Matrices))
    {
        game->write<uint32_t>(WorldModelOffsets::MatricesInstruction, (WorldModelOffsets::MatricesOriginal & 0xFFFF0000) | (matrices & 0xFFFF));
        buffersMoved = true;
    }

    firstEntry = entries[firstSource];
    if (firstSource != leaderIndex)
    {
        game->write<uint64_t>(leaderEntry(leaderIndex), firstEntry);
        entryRedirected = true;
    }
    wantedEntry = (uint64_t(WorldModelOffsets::EmptySectorBytes) << 32) | WorldModelOffsets::EmptySector;
    phase = Phase::AwaitNative;
    status = "Waiting for the original leader to load.";
    LOG("World models: %s leads as %s: built a %u byte leader file, draw buffers at 0x%X%s%s.", LeaderNames[leaderIndex], GlobalModelNames[globalID - 1],
        uint32_t(file.size()), matrices, firstSource != leaderIndex ? ", first loading " : "", firstSource != leaderIndex ? LeaderNames[firstSource] : "");
}

// Waits for the game's own leader load. Then the leader is marked unavailable, which makes the game
// skip it without requesting a load, so its memory can be rewritten once the current frame is over.
void WorldModelManager::awaitNative()
{
    bool pending = game->read<uint32_t>(WorldModelOffsets::LoadPending) == 1;
    bool ready = game->read<uint32_t>(WorldModelOffsets::LeaderReady) == 1;
    uint32_t loadedMatrices = game->read<uint32_t>(WorldModelOffsets::LeaderFile + ModelHeader + 0x20);
    // While a map loads, the leader still marked loaded is the last map's, until world init resets it
    // or starts the new load.
    if (awaitReset && (!ready || (game->read<uint32_t>(KernelReadOffsets::LzsOutputStart) & RamMask) == WorldModelOffsets::LeaderFile))
    {
        awaitReset = false;
    }
    bool loaded = !awaitReset && ready && !pending && game->read<int8_t>(WorldModelOffsets::LeaderFlags + leaderIndex) == 0 &&
                  game->read<uint32_t>(WorldModelOffsets::LeaderFile + 0x10) == FileAddress + ModelHeader && Utilities::isRAMPointer(loadedMatrices, 4);
    if (!loaded)
    {
        // The overlay may still have been arriving when it was edited, which puts the originals back.
        if (entryRedirected && game->read<uint64_t>(leaderEntry(leaderIndex)) == nativeEntry)
        {
            game->write<uint64_t>(leaderEntry(leaderIndex), firstEntry);
        }
        if (buffersMoved && game->read<uint32_t>(WorldModelOffsets::MatricesInstruction) == WorldModelOffsets::MatricesOriginal)
        {
            game->write<uint32_t>(WorldModelOffsets::MatricesInstruction, (WorldModelOffsets::MatricesOriginal & 0xFFFF0000) | (matrices & 0xFFFF));
        }
        return;
    }

    if (file.empty())
    {
        verifyLeader();
        return;
    }

    // The reload runs the same compiled callback, so it will use whatever this load did.
    if (loadedMatrices != matrices)
    {
        finish("The original leader loaded before its draw buffers could be moved; it was kept.", true);
        return;
    }

    game->write<uint32_t>(WorldModelOffsets::LeaderReady, 0);
    phaseStart = std::chrono::steady_clock::now();
    phase = Phase::Quiesce;
    status = "Original leader loaded; replacing it.";
}

// A few frames after the leader was marked unavailable nothing reads its memory. Write the file, make
// the leader's disc read an empty one and flag the leader as not loaded; the game's next use of it
// starts its own load, which initializes the file.
void WorldModelManager::replaceLeader()
{
    if (std::chrono::steady_clock::now() - phaseStart < std::chrono::milliseconds(200) || game->read<uint32_t>(WorldModelOffsets::LoadPending) == 1)
    {
        return;
    }
    if (game->read<uint32_t>(WorldModelOffsets::LeaderReady) != 0)
    {
        finish("The game reloaded the leader while it was being replaced; the original leader was kept.", true);
        return;
    }

    game->write(WorldModelOffsets::LeaderFile, file.data(), file.size());
    game->write<uint64_t>(leaderEntry(leaderIndex), wantedEntry);
    entryRedirected = true;
    game->write<int8_t>(WorldModelOffsets::LeaderFlags + leaderIndex, -1);
    phaseStart = std::chrono::steady_clock::now();
    phase = Phase::AwaitInit;
    status = "Leader file written; waiting for the game to initialize it.";
}

// Initialization stores the matrices pointer in the model header, then the load sets the ready flag.
// That waits for the game's next use of the leader, which may be a while where it isn't shown (in the
// submarine), so there is no time limit; a map change (onMapLoad) or anything else writing over the
// file first puts back a file the load can read.
void WorldModelManager::awaitInit()
{
    bool pending = game->read<uint32_t>(WorldModelOffsets::LoadPending) == 1;
    bool ready = game->read<uint32_t>(WorldModelOffsets::LeaderReady) == 1;
    if (ready && !pending)
    {
        verifyLeader();
        return;
    }

    if (!pending && !fileIntact())
    {
        game->write<uint64_t>(leaderEntry(leaderIndex), firstEntry);
        phase = Phase::AwaitNative;
        status = "The leader's memory was reused before the replacement loaded; waiting for the original leader again.";
        LOG("World models: %s", status);
    }
}

// The header of the written file, which initialization doesn't change.
bool WorldModelManager::fileIntact() const
{
    std::array<uint8_t, ModelHeader> resident;
    game->read(WorldModelOffsets::LeaderFile, ModelHeader, resident.data());
    return file.size() >= ModelHeader && std::memcmp(resident.data(), file.data(), ModelHeader) == 0;
}

// World init in the resident overlay is about to load a new map, then the leader, over the leader's
// memory. A replacement already written would be overwritten before the game reads the empty sector
// for it, and the game then initialized whatever the map left there and hung (surfacing in the
// submarine). So put back a real file for that load and redo the swap after it, as on world map entry.
void WorldModelManager::onMapLoad()
{
    awaitReset = true;
    if (mapLoads < 2)
    {
        return; // The visit's first map, which the attempt on entering the module covers.
    }

    if (phase == Phase::Idle)
    {
        mapReload = true;
        phase = Phase::AwaitOverlay;
        status = "Waiting for the new world map's leader load.";
    }
    else if (phase == Phase::Quiesce || phase == Phase::AwaitInit)
    {
        if (phase == Phase::AwaitInit)
        {
            game->write<uint64_t>(leaderEntry(leaderIndex), firstEntry);
        }
        phase = Phase::AwaitNative;
        status = "The world map changed during the swap; waiting for the new map's leader load.";
        LOG("World models: %s", status);
    }
}

uint32_t WorldModelManager::residentMatrices() const
{
    return 0x80000000 | (WorldModelOffsets::Matrices & 0xFFFF0000) | (game->read<uint32_t>(WorldModelOffsets::MatricesInstruction) & 0xFFFF);
}

void WorldModelManager::verifyLeader()
{
    uint32_t header = WorldModelOffsets::LeaderFile + ModelHeader;
    uint32_t loadedMatrices = game->read<uint32_t>(header + 0x20);
    uint8_t bones = game->read<uint8_t>(header + 2), parts = game->read<uint8_t>(header + 3), clips = game->read<uint8_t>(header + 4);
    LOG("World models: leader initialized with %u bones, %u parts, %u clips, draw buffers at 0x%X.", bones, parts, clips, loadedMatrices);

    bool matched;
    if (file.empty())
    {
        auto native = std::find(LeaderGlobalIDs.begin(), LeaderGlobalIDs.end(), globalID);
        matched = clips == LeaderClipFrames[native - LeaderGlobalIDs.begin()].size();
    }
    else
    {
        matched = bones == file[ModelHeader + 2] && parts == file[ModelHeader + 3] && clips == file[ModelHeader + 4] && loadedMatrices == matrices;
    }

    if (matched)
    {
        ++matches;
        finish("Leader replaced.", false);
    }
    else
    {
        finish("A different leader is loaded; the swap failed.", true);
    }
}

// The first file, among the leader's own and then Cloud's and Tifa's, that a leader load can read
// with its draw buffers at the given address: it must have at least as many clips, and end before the
// buffers, up to its texture section, which the load callback uploads before initialization writes
// any buffer. With the native buffers that is always the leader's own file.
uint8_t WorldModelManager::fittingFile(uint8_t index, uint32_t buffers) const
{
    uint8_t order[3] = {index, 0, 1};
    for (uint8_t source : order)
    {
        if (FileAddress + LeaderTextureOffsets[source] <= buffers && LeaderClipFrames[source].size() >= LeaderClipFrames[index].size())
        {
            return source;
        }
    }
    return NoFile;
}

// Puts the leaders' disc entries back. A moved buffer address can't be put back: the load callback
// keeps it compiled until the overlay is next loaded, so every later leader load this visit (after a
// PHS party change, say) uses it too. So the patch stays, and each leader's entry is left on a file
// that fits it. Even Red XIII's buffers, the largest, leave Cloud's and Tifa's files room.
void WorldModelManager::release()
{
    bool resident = game->read<uint8_t>(GameOffsets::CurrentModule) == GameModule::World && worldLoaderPresent(game);
    if (resident && nativeEntriesKnown && (entryRedirected || buffersMoved))
    {
        uint32_t buffers = residentMatrices();
        for (uint8_t i = 0; i < 3; ++i)
        {
            uint8_t source = fittingFile(i, buffers);
            game->write<uint64_t>(leaderEntry(i), nativeEntries[source == NoFile ? i : source]);
        }
    }
    entryRedirected = false;
    buffersMoved = false;
}

void WorldModelManager::finish(const char* newStatus, bool failed)
{
    release();
    phase = Phase::Idle;
    mapReload = false;
    awaitReset = false;
    status = newStatus;
    if (failed)
    {
        ++failures;
    }
    LOG("World models: %s", newStatus);
}
