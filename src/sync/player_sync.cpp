// Player Synchronization - ACTUAL GAME MEMORY READS
//
// This file reads player position/health/state from the game's memory
// using the resolved GameManagerImp base pointer and verified offsets
// from the Bob Edition cheat table.
//
// Pointer chain: GameManagerImp -> +0x38 (PlayerData) -> offsets

#include "../../include/sync.h"
#include "../../include/session.h"
#include "../../include/network.h"
#include "../../include/addresses.h"
#include "../../include/address_resolver.h"
#include "../../include/hooks.h"
#include "../../include/pattern_scanner.h"
#include "../../include/patch_registry.h"
#include "../../include/utils.h"
#include <chrono>
#include <cfloat>

using namespace DS2Coop::Sync;
using namespace DS2Coop::Utils;
using namespace DS2Coop::Addresses;

PlayerSync& PlayerSync::GetInstance() {
    static PlayerSync instance;
    return instance;
}

// DS2 SotFS team values (memory/ce_teamtype_finding.md, CE session 2026-04-02):
// 0 = Host, 513 = White Phantom, 515 = Gold Sunbro, 1799 = Dark Spirit. 514 and 516
// are adjacent phantom variants the game also sets. Anything else is not a team value
// and is a sign we are looking at the wrong address.
static bool IsKnownTeamType(uint16_t v) {
    return v == 0 || v == 513 || v == 514 || v == 515 || v == 516 || v == 1799;
}

// The values we actively rewrite to Host. Host (0) needs no write; Dark Spirit is an
// invasion state we deliberately leave alone.
static bool IsPhantomTeamType(uint16_t v) {
    return v == 513 || v == 514 || v == 515 || v == 516;
}

// ============================================================================
// RETIRED — do not reinstate: NOPing the whole call to FUN_140191bb0 at
// exe+0x44ef7b (E8 30 2C D4 FF).
//
// It stopped boss kills dismissing phantoms, but FUN_140191bb0's epilogue sets a
// completion flag at [RSI+0x24] that the death state machine waits on, so skipping
// the call left the player permanently dead-but-not-respawning with the pause menu
// unable to open. Disabled in 4c06d1a, superseded by PatchPhantomDismissalLoops
// below, which NOPs only the per-phantom calls *inside* that function so the
// epilogue still runs.
//
// tools/ghidra_phantom_return_results.txt still labels 0x44EF7B "<-- CURRENT NOP".
// That annotation is stale; the live sites are 0x191C87 and 0x191D17.
// ============================================================================

// ============================================================================
// NOP the per-phantom dismissal CALLs inside FUN_140191bb0.
//
// Ghidra analysis (2026-04-06):
//   The previous PatchPhantomReturnOnBossKill NOPed the entire CALL to
//   FUN_140191bb0 at exe+0x44ef7b. That broke death/respawn because
//   FUN_140191bb0 sets a completion flag at [RSI+0x24]=1 in its epilogue
//   that the death state machine waits for. Skipping the whole call left
//   the player permanently dead-but-not-respawning, with the pause menu
//   unable to open.
//
//   The fix is more surgical: NOP only the per-phantom dismissal CALLs
//   INSIDE FUN_140191bb0's two iteration loops. The function still runs,
//   the loops still iterate (they just do nothing per phantom), and the
//   epilogue still sets the completion flag. Death proceeds normally,
//   boss kills no longer dismiss phantoms.
//
//   FUN_140191bb0 structure (Ghidra disassembly):
//     +0x191bb0  prologue, allocates EventPhantomReturn objects
//     +0x191c80  loop 1: for each phantom in [RSI+0x28..+0x30]:
//     +0x191c87    CALL FUN_140190410       <-- DISMISSAL CALL #1
//     +0x191c8c    advance pointer
//     +0x191c93    loop back
//     +0x191d10  loop 2: for each phantom in [RSI+0x48..+0x50]:
//     +0x191d17    CALL FUN_14018dea0       <-- DISMISSAL CALL #2
//     +0x191d1c    advance pointer
//     +0x191d23    loop back
//     +0x191d8d  MOV byte ptr [RSI+0x24],0x1  <-- COMPLETION FLAG (must run)
//     +0x191d98  RET
//
//   Both CALLs are 5-byte near calls (E8 + 4-byte rel32). NOPing them
//   leaves the loops intact but turns each iteration into a no-op.
//
// Confirmed by ghidra_phantom_return_results.txt (Apr 6 run).
// ============================================================================
//
// The rel32 operands below are the real encodings, read out of the shipped
// DarkSoulsII.exe on 2026-07-28 (TimeDateStamp 0x6322EF1D):
//   exe+0x191C87: E8 84 E7 FF FF  -> CALL 0x140190410
//   exe+0x191D17: E8 84 C1 FF FF  -> CALL 0x14018DEA0
// This used to verify only the E8 opcode, which meant any unrelated CALL that
// moved into these addresses in a game update would pass the check and get five
// bytes NOPed out from under it. PatchRegistry now compares the whole instruction
// and refuses to write on a mismatch.
static void PatchPhantomDismissalLoops() {
    static const uint8_t kLoop1Expected[5] = { 0xE8, 0x84, 0xE7, 0xFF, 0xFF };
    static const uint8_t kLoop2Expected[5] = { 0xE8, 0x84, 0xC1, 0xFF, 0xFF };
    static const uint8_t kNop5[5]          = { 0x90, 0x90, 0x90, 0x90, 0x90 };

    const DS2Coop::Utils::PatchSpec sites[] = {
        { "dismissal loop1 (CALL FUN_140190410)", 0x191C87, kLoop1Expected, kNop5, 5 },
        { "dismissal loop2 (CALL FUN_14018DEA0)", 0x191D17, kLoop2Expected, kNop5, 5 },
    };

    auto& registry = DS2Coop::Utils::PatchRegistry::GetInstance();
    for (const auto& site : sites) {
        registry.Apply(site);
    }
}

// ============================================================================
// Increase the player cap from 3 to 6.
//
// Ghidra analysis (2026-04-04):
//   FUN_1406ab050 is the JoinGuestPlayer message handler.
//   At exe+0x6ab0b6: MOV dword ptr [RBP+local_6c], 0x3 (c7 45 c3 03 00 00 00)
//   The 0x03 byte at exe+0x6ab0b9 is the player cap.
//   Changing it to 0x06 allows up to 6 players.
// ============================================================================
// Both instructions read out of the shipped exe on 2026-07-28, which is also the
// first direct corroboration of these two RVAs — the comment above cites a Ghidra
// run whose output was never committed, so until now the addresses were sourced
// only from that claim.
//   exe+0x6AB0B6: C7 45 C3 03 00 00 00  MOV dword ptr [RBP-0x3D], 3
//   exe+0x6AB15B: C7 43 1C 03 00 00 00  MOV dword ptr [RBX+0x1C], 3
static void PatchPlayerCap() {
    static const uint8_t kLocalExpected[7]    = { 0xC7, 0x45, 0xC3, 0x03, 0x00, 0x00, 0x00 };
    static const uint8_t kLocalReplacement[7] = { 0xC7, 0x45, 0xC3, 0x06, 0x00, 0x00, 0x00 };
    static const uint8_t kMsgExpected[7]      = { 0xC7, 0x43, 0x1C, 0x03, 0x00, 0x00, 0x00 };
    static const uint8_t kMsgReplacement[7]   = { 0xC7, 0x43, 0x1C, 0x06, 0x00, 0x00, 0x00 };

    const DS2Coop::Utils::PatchSpec sites[] = {
        { "player cap local_6c 3->6", 0x6AB0B6, kLocalExpected, kLocalReplacement, 7 },
        { "player cap protobuf MaxPlayers 3->6", 0x6AB15B, kMsgExpected, kMsgReplacement, 7 },
    };

    auto& registry = DS2Coop::Utils::PatchRegistry::GetInstance();
    for (const auto& site : sites) {
        registry.Apply(site);
    }
}

bool PlayerSync::Initialize() {
    if (m_initialized) return true;

    LOG_INFO("Initializing player sync...");

    // Verify we have the GameManagerImp address
    auto& resolver = DS2Coop::AddressResolver::GetInstance();
    if (!resolver.GetGameManagerImp()) {
        LOG_WARNING("GameManagerImp not resolved - player sync will use session data only");
    } else {
        LOG_INFO("Player sync will read from GameManagerImp at 0x%p",
                 reinterpret_cast<void*>(resolver.GetGameManagerImp()));
    }

    // Patch out boss-kill phantom dismissal — surgical version.
    // The old PatchPhantomReturnOnBossKill() NOPed the whole call to
    // FUN_140191bb0 and broke death/respawn because that function's
    // epilogue sets a completion flag the death state machine waits for.
    // PatchPhantomDismissalLoops() instead NOPs only the per-phantom
    // dismissal CALLs inside FUN_140191bb0's two iteration loops, so
    // the function still runs to completion and sets the flag.
    // Identify the binary before writing to it. On an unrecognised build every
    // fixed-address patch below is skipped rather than applied blind.
    DS2Coop::Utils::PatchRegistry::GetInstance().IdentifyModule();

    PatchPhantomDismissalLoops();

    // Increase player cap from 3 to 6
    PatchPlayerCap();

    DS2Coop::Utils::PatchRegistry::GetInstance().LogApplied();

    m_initialized = true;
    LOG_INFO("Player sync initialized");
    return true;
}

void PlayerSync::Shutdown() {
    if (!m_initialized) return;
    LOG_INFO("Shutting down player sync...");

    // Put the exe back the way we found it. Skipped on the DllMain path, where the
    // process is going away anyway and touching code pages a game thread may still
    // be executing is the more dangerous option.
    if (!DS2Coop::Utils::g_shutdownUnderLoaderLock) {
        const size_t restored = DS2Coop::Utils::PatchRegistry::GetInstance().RestoreAll();
        if (restored) LOG_INFO("PlayerSync: restored %zu exe patch(es)", restored);
    }

    m_initialized = false;
}

// ============================================================================
// Read player data directly from game memory
// ============================================================================

static bool ReadPlayerDataBase(uintptr_t& outPlayerData) {
    auto& resolver = DS2Coop::AddressResolver::GetInstance();
    uintptr_t gmImp = resolver.GetGameManagerImp();
    if (!gmImp) return false;

    // GameManagerImp -> +0x38 -> PlayerData pointer
    uintptr_t playerDataPtr = 0;
    if (!Memory::Read<uintptr_t>(gmImp + Offsets::GameManager::PlayerData, &playerDataPtr)) {
        return false;
    }

    if (!playerDataPtr) return false;
    outPlayerData = playerDataPtr;
    return true;
}

static bool ReadCharacterNameRaw(uintptr_t playerData, wchar_t* nameBuf, int maxChars) {
    __try {
        for (int i = 0; i < maxChars; i++) {
            wchar_t ch = 0;
            if (!Memory::Read<wchar_t>(playerData + Offsets::GameManager::CharacterName + i * 2, &ch))
                break;
            if (ch == 0) break;
            nameBuf[i] = ch;
        }
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Try reading a wchar name from an address, convert to UTF-8. Returns "" on failure.
static std::string WcharToUtf8(const wchar_t* buf) {
    if (!buf || buf[0] == 0) return "";
    if (buf[0] < 0x20) return ""; // not printable — likely a pointer, not a name
    int len = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return "";
    std::string result(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, &result[0], len, nullptr, nullptr);
    return result;
}

// SEH helper: read name wchars into a plain array, no C++ objects
static bool TryReadNameBuffer(uintptr_t addr, wchar_t* buf, int maxChars) {
    __try {
        for (int i = 0; i < maxChars; i++) {
            wchar_t ch = 0;
            if (!Memory::Read<wchar_t>(addr + i * 2, &ch) || ch == 0) break;
            if (ch < 0x20 || ch > 0x9FFF) return false;
            buf[i] = ch;
        }
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static std::string TryReadNameFrom(uintptr_t addr, const char* source) {
    wchar_t nameBuf[32] = {};
    if (!TryReadNameBuffer(addr, nameBuf, 31)) return "";
    if (nameBuf[0] == 0) return "";
    std::string result = WcharToUtf8(nameBuf);
    if (!result.empty())
        LOG_INFO("[NAME] Character name from %s: %s", source, result.c_str());
    return result;
}

static std::string ReadCharacterName() {
    auto& resolver = DS2Coop::AddressResolver::GetInstance();
    uintptr_t gmImp = resolver.GetGameManagerImp();
    uintptr_t netSession = resolver.GetNetSessionManager();

    // PATH 1: GMImp → [+0xA8] → +0x114 (wchar_t, LOCAL player's own name)
    // Confirmed by Bob Edition CT + DS2S-META: OFLD(ANYSOTFS, STRBASEA, 0xa8, 0x114)
    // This is the GameDataManager path — stores YOUR character name, not the host's.
    if (gmImp) {
        uintptr_t gdm = 0;
        if (Memory::Read<uintptr_t>(gmImp + 0xA8, &gdm) && gdm) {
            std::string name = TryReadNameFrom(gdm + 0x114, "GameDataMgr+0x114");
            if (!name.empty()) return name;
        }
    }

    // PATH 2: NSM → [+0x20] → +0x234 (host/opponent name — fallback only)
    if (netSession) {
        uintptr_t pp = 0;
        if (Memory::Read<uintptr_t>(netSession + 0x20, &pp) && pp) {
            std::string name = TryReadNameFrom(pp + 0x234, "NetSession+0x234");
            if (!name.empty()) return name;
        }
    }

    // PATH 3: GMImp → [+0x38] → +0x24 (PlayerData path — legacy fallback)
    if (gmImp) {
        uintptr_t pd = 0;
        if (Memory::Read<uintptr_t>(gmImp + 0x38, &pd) && pd) {
            std::string name = TryReadNameFrom(pd + 0x24, "PlayerData+0x24");
            if (!name.empty()) return name;
        }
    }

    return "";
}

static bool ReadPlayerPosition(float& x, float& y, float& z, float& rotY) {
    uintptr_t playerData = 0;
    if (!ReadPlayerDataBase(playerData)) return false;

    bool ok = true;
    ok &= Memory::Read<float>(playerData + Offsets::GameManager::PositionX, &x);
    ok &= Memory::Read<float>(playerData + Offsets::GameManager::PositionY, &y);
    ok &= Memory::Read<float>(playerData + Offsets::GameManager::PositionZ, &z);
    // Rotation is optional — don't fail the whole read if it's wrong
    if (!Memory::Read<float>(playerData + Offsets::GameManager::RotationY, &rotY))
        rotY = 0.0f;
    return ok;
}

static bool ReadPlayerHealth(int32_t& health, int32_t& maxHealth) {
    // HP is on PlayerCtrl (GMImp+0xD0), NOT PlayerData (GMImp+0x38).
    // PlayerCtrl + 0x168 = current HP, +0x170 = max HP (SotFS, from DS2S-META).
    auto& resolver = DS2Coop::AddressResolver::GetInstance();
    uintptr_t gmImp = resolver.GetGameManagerImp();
    if (!gmImp) return false;

    uintptr_t playerCtrl = 0;
    if (!Memory::Read<uintptr_t>(gmImp + 0xD0, &playerCtrl) || !playerCtrl) return false;

    bool ok = true;
    ok &= Memory::Read<int32_t>(playerCtrl + 0x168, &health);
    ok &= Memory::Read<int32_t>(playerCtrl + 0x170, &maxHealth);
    return ok;
}

static bool ReadPlayerLevel(uint32_t& level) {
    uintptr_t playerData = 0;
    if (!ReadPlayerDataBase(playerData)) return false;

    return Memory::Read<uint32_t>(playerData + Offsets::GameManager::Level, &level);
}

static bool ReadPlayerStamina(float& stamina) {
    uintptr_t playerData = 0;
    if (!ReadPlayerDataBase(playerData)) return false;

    return Memory::Read<float>(playerData + Offsets::GameManager::Stamina, &stamina);
}

// ============================================================================
// Sync update loop
// ============================================================================

void PlayerSync::Update(float deltaTime) {
    if (!m_initialized) return;

    __try {
        m_positionSyncTimer += deltaTime;
        m_stateSyncTimer += deltaTime;
        m_phantomTimerRefresh += deltaTime;

        if (m_positionSyncTimer >= POSITION_SYNC_INTERVAL) {
            SyncLocalPlayerPosition();
            m_positionSyncTimer = 0.0f;
        }

        if (m_stateSyncTimer >= STATE_SYNC_INTERVAL) {
            SyncLocalPlayerState();
            m_stateSyncTimer = 0.0f;
        }

        // Keep phantom timer maxed every 5s (infrequent is fine)
        if (m_phantomTimerRefresh >= 5.0f) {
            MaxPhantomTimer();
            m_phantomTimerRefresh = 0.0f;
        }

        // Keep permission patches active every 1s — bonfire bits are checked
        // every frame by the game, so 5s gaps cause intermittent blocking.
        static float s_summoningTimer = 0.0f;
        s_summoningTimer += deltaTime;
        if (s_summoningTimer >= 1.0f) {
            EnableSummoning();
            s_summoningTimer = 0.0f;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        // A single fault used to disable sync permanently. Every individual memory read
        // in here is already SEH-guarded and returns false on failure, so an exception
        // reaching this handler is a transient condition — a pointer chain torn down
        // mid-read during a loading screen or area transition, which is routine over a
        // full playthrough. Killing position, state, phantom-timer and permission sync
        // for the rest of the session because of one of those, with only a log line, is
        // far worse than retrying. Back off and re-arm; give up only if it is relentless.
        HandleUpdateFault(GetExceptionCode());
    }
}

// Called from Update's exception handler. Kept separate because a function using
// __try/__except cannot also hold objects that need unwinding.
void PlayerSync::HandleUpdateFault(unsigned long code) {
    const ULONGLONG now = GetTickCount64();

    // Faults further apart than this are unrelated incidents, not a broken state.
    constexpr ULONGLONG FAULT_WINDOW_MS = 10000;
    constexpr int MAX_CONSECUTIVE_FAULTS = 10;

    if (now - m_lastFaultMs > FAULT_WINDOW_MS) m_consecutiveFaults = 0;
    m_lastFaultMs = now;
    ++m_consecutiveFaults;
    ++m_totalFaults;

    if (m_consecutiveFaults >= MAX_CONSECUTIVE_FAULTS) {
        LOG_ERROR("PlayerSync::Update faulted %d times in under %llus (exception 0x%08X) - "
                  "disabling sync. Co-op position/state sync is now OFF for this session.",
                  m_consecutiveFaults, FAULT_WINDOW_MS / 1000, code);
        m_initialized = false;
        return;
    }

    // Only log the first of a burst; a per-frame fault would otherwise flood the log.
    if (m_consecutiveFaults == 1) {
        LOG_WARNING("PlayerSync::Update faulted (exception 0x%08X) - retrying. "
                    "Usually a pointer chain torn down during a load. Total faults: %llu",
                    code, (unsigned long long)m_totalFaults);
    }
}

// ============================================================================
// Position sync - reads ACTUAL game memory
// ============================================================================
void PlayerSync::SyncLocalPlayerPosition() {
    auto& sessionMgr = Session::SessionManager::GetInstance();
    if (!sessionMgr.IsActive()) return;

    // Copy local player data under lock to avoid racing with network thread
    auto players = sessionMgr.GetPlayers();
    Session::SessionPlayer* localPlayer = nullptr;
    uint64_t localId = Network::PeerManager::GetInstance().GetLocalPlayerId();
    for (auto& p : players) {
        if (p.playerId == localId) { localPlayer = &p; break; }
    }
    if (!localPlayer) return;

    float x = 0, y = 0, z = 0, rotY = 0;

    // Try reading from actual game memory first
    if (ReadPlayerPosition(x, y, z, rotY)) {
        // Store back to session manager (the copy is discarded, so write directly)
        sessionMgr.UpdatePlayerPosition(localId, x, y, z);
    } else {
        x = localPlayer->x;
        y = localPlayer->y;
        z = localPlayer->z;
        //LOG_DEBUG("Could not read player position from game memory, using cached");
    }

    // Build and broadcast position packet
    static uint32_t posSequence = 0;
    Network::PlayerPositionPacket packet{};
    packet.header.magic = 0x44533243;
    packet.header.type = Network::PacketType::PlayerPosition;
    packet.header.size = sizeof(Network::PlayerPositionPacket);
    packet.header.sequence = ++posSequence;
    packet.header.timestamp = std::chrono::system_clock::now().time_since_epoch().count();
    packet.playerId = localPlayer->playerId;
    packet.x = x;
    packet.y = y;
    packet.z = z;
    packet.rotX = 0.0f;
    packet.rotY = rotY;
    packet.rotZ = 0.0f;
    packet.animation = 0;

    auto& peerMgr = Network::PeerManager::GetInstance();
    peerMgr.BroadcastPacket(&packet.header);

    //LOG_DEBUG("Synced position: (%.2f, %.2f, %.2f)", x, y, z);
}

// ============================================================================
// State sync - reads ACTUAL game memory
// ============================================================================
void PlayerSync::SyncLocalPlayerState() {
    auto& sessionMgr = Session::SessionManager::GetInstance();
    if (!sessionMgr.IsActive()) return;

    auto players = sessionMgr.GetPlayers();
    Session::SessionPlayer* localPlayer = nullptr;
    uint64_t localId = Network::PeerManager::GetInstance().GetLocalPlayerId();
    for (auto& p : players) {
        if (p.playerId == localId) { localPlayer = &p; break; }
    }
    if (!localPlayer) return;

    int32_t health = 0, maxHealth = 0;
    float stamina = 0;
    uint32_t soulLevel = 0;

    // Read actual values from game memory
    bool gotHealth = ReadPlayerHealth(health, maxHealth);
    bool gotLevel = ReadPlayerLevel(soulLevel);
    ReadPlayerStamina(stamina);

    if (gotHealth) {
        sessionMgr.UpdatePlayerHealth(localId, health, maxHealth);
    } else {
        health = localPlayer->health;
        maxHealth = localPlayer->maxHealth;
    }

    if (gotLevel) {
        sessionMgr.UpdatePlayerLevel(localId, soulLevel);
    } else {
        soulLevel = localPlayer->soulLevel;
    }

    // Build and broadcast state packet
    Network::PlayerStatePacket packet{};
    packet.header.magic = 0x44533243;
    packet.header.type = Network::PacketType::PlayerState;
    packet.header.size = sizeof(Network::PlayerStatePacket);
    packet.header.timestamp = std::chrono::system_clock::now().time_since_epoch().count();
    packet.playerId = localPlayer->playerId;
    packet.health = health;
    packet.maxHealth = maxHealth;
    packet.stamina = static_cast<int32_t>(stamina);
    packet.maxStamina = 100;
    packet.souls = 0;
    packet.soulLevel = soulLevel;

    auto& peerMgr = Network::PeerManager::GetInstance();
    peerMgr.BroadcastPacket(&packet.header);

    //LOG_DEBUG("Synced state: HP %d/%d, SL %u", health, maxHealth, soulLevel);
}

// ============================================================================
// Remote player updates (from network)
// ============================================================================

void PlayerSync::ApplyRemotePlayerPosition(uint64_t playerId, float x, float y, float z,
                                           float rotX, float rotY, float rotZ) {
    //LOG_DEBUG("Remote player position: (%.2f, %.2f, %.2f)", playerId, x, y, z);
    auto& sessionMgr = Session::SessionManager::GetInstance();
    sessionMgr.UpdatePlayerPosition(playerId, x, y, z);
}

void PlayerSync::ApplyRemotePlayerState(uint64_t playerId, int32_t health, int32_t maxHealth,
                                        int32_t stamina, int32_t maxStamina) {
    //LOG_DEBUG("Remote player state: HP %d/%d", playerId, health, maxHealth);
    auto& sessionMgr = Session::SessionManager::GetInstance();
    sessionMgr.UpdatePlayerHealth(playerId, health, maxHealth);
}

void PlayerSync::SyncAnimation(uint64_t playerId, uint32_t animationId) {
    LOG_DEBUG("Animation sync for player %llu: %u", playerId, animationId);
}

void PlayerSync::SyncEquipment(uint64_t playerId) {
    LOG_DEBUG("Equipment sync for player %llu", playerId);
}

// ============================================================================
// Item struct for the game's internal ItemGive function (16 bytes)
// ============================================================================
#pragma pack(push, 1)
struct DS2ItemStruct {
    int32_t  type;       // 3 = consumable
    int32_t  itemId;     // e.g. 0x03B280B0
    float    durability; // FLT_MAX
    int16_t  quantity;   // count
    uint8_t  upgrade;    // 0-10
    uint8_t  infusion;   // 0 = none
};
#pragma pack(pop)

// x64 fastcall: void ItemGive(void* bag, DS2ItemStruct* items, int count, int mode)
typedef void (__fastcall *ItemGiveFunc)(void* bag, DS2ItemStruct* items, int count, int mode);
static ItemGiveFunc g_itemGiveFunc = nullptr;
static bool g_itemGiveScanned = false;

// ============================================================================
// Resolve the ItemGive function and AvailableItemBag pointer
// ============================================================================
static bool ResolveItemGive(uintptr_t& outBag) {
    // Find ItemGive function via AOB (only scan once)
    if (!g_itemGiveScanned) {
        g_itemGiveScanned = true;
        uintptr_t addr = DS2Coop::Utils::PatternScanner::FindPattern(
            ItemGib::ITEM_GIVE_PATTERN,
            ItemGib::ITEM_GIVE_MASK,
            nullptr);
        if (addr) {
            g_itemGiveFunc = reinterpret_cast<ItemGiveFunc>(addr);
            LOG_INFO("ItemGive function found at %p", reinterpret_cast<void*>(addr));
        } else {
            LOG_WARNING("ItemGive function not found — soapstone grant unavailable");
        }
    }

    if (!g_itemGiveFunc) return false;

    // Resolve AvailableItemBag: [BaseA] -> +0xA8 -> +0x10 -> +0x10
    auto& resolver = DS2Coop::AddressResolver::GetInstance();
    uintptr_t baseA = resolver.GetGameManagerImp();
    if (!baseA) { LOG_WARNING("ResolveItemGive: BaseA is null"); return false; }

    uintptr_t ptr1 = 0, ptr2 = 0, bag = 0;
    if (!Memory::Read<uintptr_t>(baseA + ItemGib::AvailItemBag_Off1, &ptr1) || !ptr1) {
        LOG_WARNING("ResolveItemGive: ptr1 failed (BaseA=%p +0x%X)", (void*)baseA, ItemGib::AvailItemBag_Off1);
        return false;
    }
    if (!Memory::Read<uintptr_t>(ptr1 + ItemGib::AvailItemBag_Off2, &ptr2) || !ptr2) {
        LOG_WARNING("ResolveItemGive: ptr2 failed (ptr1=%p +0x%X)", (void*)ptr1, ItemGib::AvailItemBag_Off2);
        return false;
    }
    if (!Memory::Read<uintptr_t>(ptr2 + ItemGib::AvailItemBag_Off3, &bag) || !bag) {
        LOG_WARNING("ResolveItemGive: bag failed (ptr2=%p +0x%X)", (void*)ptr2, ItemGib::AvailItemBag_Off3);
        return false;
    }

    LOG_INFO("ResolveItemGive: BaseA=%p -> ptr1=%p -> ptr2=%p -> bag=%p",
             (void*)baseA, (void*)ptr1, (void*)ptr2, (void*)bag);
    outBag = bag;
    return true;
}

// ============================================================================
// Grant White Sign Soapstone + Small White Sign Soapstone
// Calls the game's internal ItemGive function
// ============================================================================
bool PlayerSync::GrantSoapstones() {
    uintptr_t bag = 0;
    if (!ResolveItemGive(bag)) {
        LOG_WARNING("GrantSoapstones: could not resolve ItemGive or AvailableItemBag");
        return false;
    }

    DS2ItemStruct items[2] = {};

    // White Sign Soapstone
    items[0].type       = ItemCategory::Consumable;
    items[0].itemId     = ItemIDs::WhiteSignSoapstone;
    items[0].durability = FLT_MAX;
    items[0].quantity   = 1;
    items[0].upgrade    = 0;
    items[0].infusion   = 0;

    // Small White Sign Soapstone
    items[1].type       = ItemCategory::Consumable;
    items[1].itemId     = ItemIDs::SmallWhiteSignSoapstone;
    items[1].durability = FLT_MAX;
    items[1].quantity   = 1;
    items[1].upgrade    = 0;
    items[1].infusion   = 0;

    LOG_INFO("GrantSoapstones: calling ItemGive at %p with bag=%p, 2 items",
             reinterpret_cast<void*>(g_itemGiveFunc), reinterpret_cast<void*>(bag));

    __try {
        // Give items one at a time to isolate which one crashes (if any)
        g_itemGiveFunc(reinterpret_cast<void*>(bag), &items[0], 1, 0);
        LOG_INFO("GrantSoapstones: White Sign Soapstone given");

        g_itemGiveFunc(reinterpret_cast<void*>(bag), &items[1], 1, 0);
        LOG_INFO("GrantSoapstones: Small White Sign Soapstone given");

        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        LOG_ERROR("GrantSoapstones: ItemGive crashed (exception 0x%08X)",
                  GetExceptionCode());
        // Disable further attempts
        g_itemGiveFunc = nullptr;
        return false;
    }
}

// ============================================================================
// Max out phantom AllottedTime so the summon never expires
// ============================================================================
bool PlayerSync::MaxPhantomTimer() {
    auto& resolver = DS2Coop::AddressResolver::GetInstance();
    uintptr_t netSession = resolver.GetNetSessionManager();
    if (!netSession) {
        LOG_ERROR("MaxPhantomTimer: NetSessionManager not resolved");
        return false;
    }

    // NetSessionManager -> +0x18 (SessionPointer) -> +0x17C (AllottedTime)
    uintptr_t sessionPtr = 0;
    if (!Memory::Read<uintptr_t>(netSession + Offsets::NetSession::SessionPointer, &sessionPtr) || !sessionPtr) {
        LOG_WARNING("MaxPhantomTimer: no active session pointer");
        return false;
    }

    // Set AllottedTime to a huge value (float, in seconds)
    float maxTime = 99999.0f;
    if (Memory::Write<float>(sessionPtr + Offsets::NetSession::AllottedTime, maxTime)) {
        LOG_DEBUG("MaxPhantomTimer: AllottedTime set to %.0f", maxTime);
        return true;
    }

    LOG_DEBUG("MaxPhantomTimer: failed to write AllottedTime");
    return false;
}

// ============================================================================
// Enable summoning regardless of hollow state, and force host-equivalent
// permissions for all players (bonfire, NPC, chest, fog wall access).
// Runs every 5 seconds while seamless is active.
// ============================================================================
void PlayerSync::EnableSummoning() {
    // Diagnostic note (2026-04-27): on a live two-PC test the joiner (PC2) was
    // blocked from resting at bonfires while seamless=ON. None of the prior
    // EnableSummoning state-change logs fired on PC2, masking whether the
    // patches were entering the right code paths or finding the right values.
    //
    // This version:
    //  - Logs entry/exit reasons unconditionally so we know the function ran.
    //  - Drops the 10-attempt scan cap on TeamType (joiner may need >10 tries
    //    before the heap-allocated TeamType=513 exists).
    //  - Reads + logs every patched value's pre-patch state every 5s so we
    //    can see what's actually in PC2's memory, not just transitions.
    //
    // Throttle the verbose [ENSUM] dump to once per 5s to keep log clean while
    // the per-second patch loop still runs.

    auto& resolver = DS2Coop::AddressResolver::GetInstance();
    uintptr_t gmImp = resolver.GetGameManagerImp();
    uintptr_t netSession = resolver.GetNetSessionManager();
    bool seamless = DS2Coop::Hooks::ProtobufHooks::IsSeamlessActive();

    static uint64_t s_lastDumpTick = 0;
    uint64_t now = GetTickCount64();
    bool doDump = (now - s_lastDumpTick) >= 5000;
    if (doDump) s_lastDumpTick = now;

    if (doDump) {
        LOG_INFO("[ENSUM] entry seamless=%d gmImp=0x%llX netSession=0x%llX",
                 seamless ? 1 : 0, (unsigned long long)gmImp,
                 (unsigned long long)netSession);
    }

    if (!seamless) return;
    if (!gmImp) return;

    // ==========================================================================
    // 1. TeamType patch (CE-verified, 2026-04-02)
    // 0=Host, 513=WhitePhantom, 515=Sunbro, 1799=DarkSpirit.
    // Scan for value 513 near player data, cache address, keep writing 0.
    // No retry cap: keep scanning every call until found, since a joining
    // phantom may not have TeamType allocated until well into the session.
    // ==========================================================================
    static uintptr_t s_teamTypeAddr = 0;
    static bool s_teamTypeLogged = false;
    static bool s_teamTypeAmbiguousLogged = false;
    uint16_t teamTypeVal = 0xFFFF;

    if (s_teamTypeAddr != 0) {
        __try {
            uint16_t val = 0;
            if (Memory::Read<uint16_t>(s_teamTypeAddr, &val)) {
                teamTypeVal = val;
                if (IsPhantomTeamType(val)) {
                    Memory::Write<uint16_t>(s_teamTypeAddr, (uint16_t)0);
                    if (!s_teamTypeLogged) {
                        LOG_INFO("TeamType PATCHED to Host (was %u) at 0x%llX",
                                 val, (unsigned long long)s_teamTypeAddr);
                        s_teamTypeLogged = true;
                    }
                }
            } else {
                s_teamTypeAddr = 0;
                s_teamTypeLogged = false;
            }
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            s_teamTypeAddr = 0;
            s_teamTypeLogged = false;
        }
    } else {
        // Resolution path A: the Bob Edition cheat-table pointer chain
        //   NetSessionManager -> [+0x20] -> [+0x1E8] -> [+0xB0] -> +0x4D
        // recorded in memory/ce_teamtype_finding.md. Deterministic, so if it
        // resolves to a plausible team value we take it and never sweep.
        if (netSession) {
            __try {
                uintptr_t p20 = 0, p1E8 = 0, pB0 = 0;
                if (Memory::Read<uintptr_t>(netSession + Offsets::NetSession::PlayerPointer, &p20) && p20 &&
                    Memory::Read<uintptr_t>(p20 + 0x1E8, &p1E8) && p1E8 &&
                    Memory::Read<uintptr_t>(p1E8 + 0xB0, &pB0) && pB0) {
                    uint16_t val = 0;
                    // Accept only on a non-host team value. Zero would also be a "known"
                    // value, but zero halfwords are everywhere in memory, so accepting one
                    // would let a mis-resolved chain get cached and permanently stop the
                    // sweep from finding the real field. A host needs no patch anyway, so
                    // there is nothing lost by waiting until the value turns phantom.
                    if (Memory::Read<uint16_t>(pB0 + 0x4D, &val) &&
                        IsKnownTeamType(val) && val != 0) {
                        s_teamTypeAddr = pB0 + 0x4D;
                        LOG_INFO("TeamType resolved via CT pointer chain at 0x%llX (value %u)",
                                 (unsigned long long)s_teamTypeAddr, val);
                    }
                }
            } __except(EXCEPTION_EXECUTE_HANDLER) {}
        }

        // Resolution path B: value sweep, used only if the chain did not resolve.
        //
        // This previously wrote 0 to the FIRST halfword it found holding 513 and then
        // accepted the address if the write stuck. That test cannot tell TeamType from
        // any other writable halfword that happens to hold 513 -- a soul count, an item
        // quantity, a timer -- and it corrupted whatever it hit before anyone could know
        // what it was. Now the sweep only observes: a candidate must hold 513 on two
        // consecutive passes AND be the only such address in the window before we write
        // to it. Ambiguity is reported, not resolved by picking the first hit.
        if (s_teamTypeAddr == 0) {
            static uintptr_t s_candidate = 0;
            static int s_candidateHits = 0;

            uintptr_t found = 0;
            int foundCount = 0;

            __try {
                uintptr_t searchBases[4] = {0};
                int baseCount = 0;

                uintptr_t pd = 0;
                if (Memory::Read<uintptr_t>(gmImp + 0x38, &pd) && pd)
                    searchBases[baseCount++] = pd;

                uintptr_t npm = 0;
                if (Memory::Read<uintptr_t>(gmImp + 0x10, &npm) && npm) {
                    searchBases[baseCount++] = npm;
                    uintptr_t lp = 0;
                    if (Memory::Read<uintptr_t>(npm + 0x18, &lp) && lp)
                        searchBases[baseCount++] = lp;
                }

                for (int b = 0; b < baseCount; b++) {
                    uintptr_t base = searchBases[b];
                    for (uintptr_t offset = 0; offset < 0x10000; offset += 2) {
                        uint16_t val = 0;
                        if (Memory::Read<uint16_t>(base + offset, &val) && val == 513) {
                            if (foundCount == 0) found = base + offset;
                            ++foundCount;
                            if (foundCount > 1) break; // ambiguous; no need to keep counting
                        }
                    }
                    if (foundCount > 1) break;
                }
            } __except(EXCEPTION_EXECUTE_HANDLER) {}

            if (foundCount == 1) {
                if (found == s_candidate) {
                    if (++s_candidateHits >= 2) {
                        s_teamTypeAddr = found;
                        LOG_INFO("TeamType accepted at 0x%llX (unique 513 halfword, stable across "
                                 "%d passes)", (unsigned long long)s_teamTypeAddr, s_candidateHits);
                    }
                } else {
                    s_candidate = found;
                    s_candidateHits = 1;
                    LOG_DEBUG("TeamType candidate 0x%llX seen once; waiting for confirmation",
                              (unsigned long long)found);
                }
            } else {
                if (foundCount > 1 && !s_teamTypeAmbiguousLogged) {
                    LOG_WARNING("TeamType sweep found multiple halfwords holding 513 - cannot tell "
                                "which is TeamType, so writing none. Phantom permissions stay "
                                "unpatched rather than corrupting an unrelated field.");
                    s_teamTypeAmbiguousLogged = true;
                }
                s_candidate = 0;
                s_candidateHits = 0;
            }
        }
    }

    // ==========================================================================
    // 3. Phantom field — NetSessionManager → [+0x20] → +0x1F4
    // ==========================================================================
    uint32_t phantomFieldRead = 0xFFFFFFFFu;
    uintptr_t playerPtrLog = 0;
    if (netSession) {
        __try {
            uintptr_t playerPtr = 0;
            if (Memory::Read<uintptr_t>(netSession + Offsets::NetSession::PlayerPointer, &playerPtr) && playerPtr) {
                playerPtrLog = playerPtr;
                uint32_t phantomField = 0;
                if (Memory::Read<uint32_t>(playerPtr + 0x1F4, &phantomField)) {
                    phantomFieldRead = phantomField;
                    if (phantomField != 0) {
                        Memory::Write<uint32_t>(playerPtr + 0x1F4, (uint32_t)0);
                        LOG_INFO("EnableSummoning: Phantom field zeroed (was %u) via [NSM+0x20]+0x1F4", phantomField);
                    }
                }
            }
        } __except(EXCEPTION_EXECUTE_HANDLER) {}
    }

    // ==========================================================================
    // 5. Bonfire access bits — GameManagerImp → [+0xD0] → [+0xB8] → +0x4C8
    // 4. ChrNetworkPhantomId — GameManagerImp → [+0xD0] → [+0xB0] → +0x3C
    // ==========================================================================
    uint32_t bonfireFlagsRead = 0xFFFFFFFFu;
    uint8_t chrPhantomIdRead = 0xFF;
    uintptr_t ptr_d0_log = 0, ptr_b8_log = 0, ptr_b0_log = 0;
    __try {
        uintptr_t ptr_d0 = 0, ptr_b8 = 0;
        if (Memory::Read<uintptr_t>(gmImp + 0xD0, &ptr_d0) && ptr_d0) {
            ptr_d0_log = ptr_d0;
            if (Memory::Read<uintptr_t>(ptr_d0 + 0xB8, &ptr_b8) && ptr_b8) {
                ptr_b8_log = ptr_b8;
                uint32_t flags = 0;
                if (Memory::Read<uint32_t>(ptr_b8 + 0x4C8, &flags)) {
                    bonfireFlagsRead = flags;
                    uint32_t newFlags = flags | (1u << 4) | (1u << 5);
                    if (newFlags != flags) {
                        Memory::Write<uint32_t>(ptr_b8 + 0x4C8, newFlags);
                        LOG_INFO("EnableSummoning: isBonfireStart/Loop bits set (0x%X -> 0x%X)", flags, newFlags);
                    }
                }
            }

            uintptr_t ptr_b0 = 0;
            if (Memory::Read<uintptr_t>(ptr_d0 + 0xB0, &ptr_b0) && ptr_b0) {
                ptr_b0_log = ptr_b0;
                uint8_t phantomId = 0;
                if (Memory::Read<uint8_t>(ptr_b0 + 0x3C, &phantomId)) {
                    chrPhantomIdRead = phantomId;
                    if (phantomId != 0) {
                        Memory::Write<uint8_t>(ptr_b0 + 0x3C, (uint8_t)0);
                        LOG_INFO("EnableSummoning: ChrNetworkPhantomId zeroed (was %u) — solid appearance", phantomId);
                    }
                }
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}

    // ==========================================================================
    // Give Bone of Order once per session so sinner penalty can be cleared
    // ==========================================================================
    static bool s_boneGiven = false;
    if (!s_boneGiven) {
        uintptr_t bag = 0;
        if (ResolveItemGive(bag)) {
            DS2ItemStruct bone = {};
            bone.type       = ItemCategory::Consumable;
            bone.itemId     = ItemIDs::BoneOfOrder;
            bone.durability = FLT_MAX;
            bone.quantity   = 5;
            bone.upgrade    = 0;
            bone.infusion   = 0;
            __try {
                g_itemGiveFunc(reinterpret_cast<void*>(bag), &bone, 1, 0);
                s_boneGiven = true;
                LOG_INFO("EnableSummoning: gave 5x Bone of Order");
            } __except(EXCEPTION_EXECUTE_HANDLER) {
                LOG_WARNING("EnableSummoning: Bone of Order give failed");
            }
        }
    }

    // ==========================================================================
    // Sinner points — zero continuously so force-kill dev cycles never trigger
    // the "Bone of Order" penalty popup (sinner_points stored in save).
    // Chain: GMI → [+0xD0] (PlayerCtrl) → +0x490 (PlayerParam) → +0x1D7 (SinnerPoints byte)
    //        same chain → +0x1D6 = SinnerLevel
    // Source: DS2S-META PlayerParam offsets (pseudostripy/DS2S-META)
    // ==========================================================================
    __try {
        uintptr_t pc = 0;
        if (Memory::Read<uintptr_t>(gmImp + 0xD0, &pc) && pc) {
            uintptr_t pp = 0;
            if (Memory::Read<uintptr_t>(pc + 0x490, &pp) && pp) {
                uint8_t sinnerLvl = 0, sinnerPts = 0;
                Memory::Read<uint8_t>(pp + 0x1D6, &sinnerLvl);
                Memory::Read<uint8_t>(pp + 0x1D7, &sinnerPts);
                if (sinnerLvl != 0) {
                    Memory::Write<uint8_t>(pp + 0x1D6, (uint8_t)0);
                    LOG_INFO("EnableSummoning: SinnerLevel zeroed (was %u)", sinnerLvl);
                }
                if (sinnerPts != 0) {
                    Memory::Write<uint8_t>(pp + 0x1D7, (uint8_t)0);
                    LOG_INFO("EnableSummoning: SinnerPoints zeroed (was %u)", sinnerPts);
                }
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}

    // ==========================================================================
    // 5. Per-slot phantom-type bytes — CharacterManager → +0x7B0 → +0xD8 → +0x100/0x118/0x130/0x148
    // Source: Bob Edition CT "Invade as Host.cea" — zeros 4 slots (4 bytes, 0x18 apart)
    // These may gate bonfire rest independently of TeamType/PhantomField.
    // Chain: GMI+0x18 = CharacterManager, then +0x7B0 → +0xD8 → slot bytes
    // ==========================================================================
    uint8_t slotBytes[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    __try {
        uintptr_t chrMgr = 0;
        if (Memory::Read<uintptr_t>(gmImp + 0x18, &chrMgr) && chrMgr) {
            uintptr_t p7b0 = 0;
            if (Memory::Read<uintptr_t>(chrMgr + 0x7B0, &p7b0) && p7b0) {
                uintptr_t pd8 = 0;
                if (Memory::Read<uintptr_t>(p7b0 + 0xD8, &pd8) && pd8) {
                    static const uintptr_t slotOffsets[4] = { 0x100, 0x118, 0x130, 0x148 };
                    for (int i = 0; i < 4; i++) {
                        uint8_t val = 0;
                        if (Memory::Read<uint8_t>(pd8 + slotOffsets[i], &val)) {
                            slotBytes[i] = val;
                            if (val != 0) {
                                Memory::Write<uint8_t>(pd8 + slotOffsets[i], (uint8_t)0);
                                LOG_INFO("EnableSummoning: phantom slot[%d] zeroed (was %u) at [CMgr+0x7B0+0xD8]+0x%llX",
                                         i, val, (unsigned long long)slotOffsets[i]);
                            }
                        }
                    }
                }
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}

    if (doDump) {
        LOG_INFO("[ENSUM] state teamType=%u@0x%llX phantomField=%u@0x%llX bonfireBits=0x%X chrPhantomId=%u "
                 "slots=%u/%u/%u/%u ptrs(d0=0x%llX b8=0x%llX b0=0x%llX playerPtr=0x%llX)",
                 (unsigned)teamTypeVal, (unsigned long long)s_teamTypeAddr,
                 (unsigned)phantomFieldRead, (unsigned long long)playerPtrLog,
                 (unsigned)bonfireFlagsRead, (unsigned)chrPhantomIdRead,
                 (unsigned)slotBytes[0], (unsigned)slotBytes[1], (unsigned)slotBytes[2], (unsigned)slotBytes[3],
                 (unsigned long long)ptr_d0_log,
                 (unsigned long long)ptr_b8_log,
                 (unsigned long long)ptr_b0_log,
                 (unsigned long long)playerPtrLog);
    }
}

std::string PlayerSync::GetLocalCharacterName() {
    return ReadCharacterName();
}
