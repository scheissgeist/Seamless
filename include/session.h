#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <mutex>

namespace DS2Coop::Session {

// Session state
enum class SessionState {
    Disconnected,
    Connecting,
    Connected,
    InGame,
    Error
};

// Player information in session
struct SessionPlayer {
    uint64_t playerId;
    std::string playerName;
    uint32_t soulLevel;
    float x, y, z;
    int32_t health;
    int32_t maxHealth;
    bool isAlive;
    bool isReady;
};

// Session manager for co-op sessions
class SessionManager {
public:
    static SessionManager& GetInstance();
    
    bool Initialize();
    void Shutdown();
    
    bool CreateSession(const std::string& password);
    bool JoinSession(const std::string& address, const std::string& password);
    void LeaveSession();
    
    void Update(float deltaTime);
    
    SessionState GetState() const { return m_state; }
    bool IsActive() const { return m_state == SessionState::Connected || m_state == SessionState::InGame; }
    bool IsHost() const { return m_isHost; }
    uint64_t GetLocalPlayerId() const { return m_localPlayerId; }
    
    std::vector<SessionPlayer> GetPlayers() const {
        std::lock_guard<std::mutex> lock(m_playersMutex);
        return m_players; // returns a copy — safe for render thread
    }
    SessionPlayer* GetPlayer(uint64_t playerId);
    SessionPlayer* GetLocalPlayer();

    void AddPlayer(uint64_t playerId, const std::string& name);
    void RemovePlayer(uint64_t playerId);

    void UpdatePlayerPosition(uint64_t playerId, float x, float y, float z);
    void UpdatePlayerHealth(uint64_t playerId, int32_t health, int32_t maxHealth);
    void UpdatePlayerLevel(uint64_t playerId, uint32_t soulLevel);
    void NotifyPlayerDeath(uint64_t playerId);
    void NotifyPlayerRespawn(uint64_t playerId);
    void ApplyRemotePlayerDeath(uint64_t playerId);
    void ApplyRemotePlayerRespawn(uint64_t playerId);
    
    // Session events that should persist
    void OnBossDefeated(uint32_t bossId);
    void OnBonfireRested(uint32_t bonfireId);
    void OnFogGateEntered(uint32_t fogGateId);
    
    // Prevent session disconnection
    void PreventDisconnection();
    void AllowDisconnection();

private:
    SessionManager() = default;
    ~SessionManager() = default;
    SessionManager(const SessionManager&) = delete;
    SessionManager& operator=(const SessionManager&) = delete;
    
    void TransitionToState(SessionState newState);
    void SynchronizePlayers();
    
    bool m_initialized = false;
    SessionState m_state = SessionState::Disconnected;
    bool m_isHost = false;
    bool m_preventDisconnect = false;
    uint64_t m_localPlayerId = 0;
    std::string m_sessionPassword;
    std::vector<SessionPlayer> m_players;
    mutable std::mutex m_playersMutex; // protects m_players from concurrent access
};

} // namespace DS2Coop::Session

