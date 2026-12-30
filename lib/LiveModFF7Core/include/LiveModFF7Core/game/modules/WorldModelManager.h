#pragma once
#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

class GameManager;
struct FieldModelBody;

// Shows another character as the world map leader. The game has leader models for Cloud, Tifa and Cid
// only, each a field-format body in its own file, read and initialized in one step on world map entry.
//
// A replacement is built from the character's field body, which FieldModelManager captured from the
// player's own game on an earlier field load. The game first loads its own leader as usual (or, when a
// large body's draw buffers would overlap that file, another leader's that fits). Once that
// has settled, the leader is marked unavailable, the built file is written over it, the leader's entry
// in the overlay's disc table is pointed at a sector that decompresses to nothing, and the leader is
// flagged as not loaded. The game's next use of it then runs its own load, which leaves the file as
// written and initializes it. Nothing is written while the game's loads are using that memory.
// Without a capture the original leader stays.
//
// Changing world maps without leaving the module (surfacing in the submarine) reruns world init in
// the resident overlay: it decompresses the new map's file over the leader's memory, resets the
// leader and loads it again. The swap is redone for that load.
//
// The body brings its own standing and running clips. The leader's other clips play the standing pose,
// keeping their frame counts. Polled through GameManager::onLoadUpdate.
class WorldModelManager
{
public:
    void setup(GameManager* game);

    // Shows field global model globalID (1-9) for leader model leaderIndex (0 Cloud, 1 Tifa, 2 Cid) on
    // every world map load. A leader already loaded changes on the next load.
    void setLeader(uint8_t leaderIndex, uint8_t globalID);
    void clearLeaders();
    bool hasLeaders() const;

    // Playtest telemetry.
    const char* getStatus() const { return status; }
    uint32_t getMatches() const { return matches; }
    uint32_t getFailures() const { return failures; }

private:
    enum class Phase : uint8_t
    {
        Idle,
        AwaitOverlay, // The world module was entered; waiting for its overlay.
        AwaitNative,  // Waiting for the game's own leader load to finish.
        Quiesce,      // The leader is marked unavailable; waiting for the game to stop using it.
        AwaitInit,    // The file is written and a reload requested; waiting for the game's next use to initialize it.
    };

    void onStart();
    void onExit();
    void onLoadUpdate();

    void onMapLoad();
    void prepareLeader();
    void awaitNative();
    void replaceLeader();
    void awaitInit();
    void verifyLeader();
    void release();
    uint32_t residentMatrices() const;
    bool fileIntact() const;
    static constexpr uint8_t NoFile = 0xFF;
    uint8_t fittingFile(uint8_t index, uint32_t buffers) const;
    void finish(const char* status, bool failed);
    bool buildFile(const FieldModelBody& body, uint8_t leaderIndex);

    GameManager* game = nullptr;
    std::array<uint8_t, 3> leaders{}; // Global model ID by leader index, 0 when unchanged.

    uint8_t lastModule = 0;
    uint32_t lastLzsStart = 0;
    uint32_t mapLoads = 0;            // World maps loaded this visit.
    Phase phase = Phase::Idle;
    bool mapReload = false;           // The attempt is for a world map change within the visit.
    bool awaitReset = false;          // A map is loading; the leader still loaded belongs to the last one.
    uint8_t leaderIndex = 0;          // Leader the attempt was prepared for.
    uint8_t globalID = 0;
    std::vector<uint8_t> file;        // The built leader file, empty when a native file is used instead.
    uint32_t matrices = 0;            // Where the model's bone matrices and draw packets go.
    std::array<uint64_t, 3> nativeEntries{}; // The disc table's leader entries as the overlay loaded them.
    bool nativeEntriesKnown = false;  // nativeEntries were read this visit.
    uint64_t nativeEntry = 0;         // The redirected table entry's original value.
    uint64_t firstEntry = 0;          // The file the first load reads: the leader's own, or another that fits.
    uint64_t wantedEntry = 0;         // What it is redirected to.
    bool entryRedirected = false;
    bool buffersMoved = false;
    std::chrono::steady_clock::time_point phaseStart;

    const char* status = "No world map leader swaps.";
    uint32_t matches = 0, failures = 0;
};
