// SPDX-License-Identifier: MIT
// EZCS2 - Game State Integration 数据中枢
//
// 合规性说明：
// - 完全基于 CS2 官方 GSI 协议 (https://developer.valvesoftware.com/wiki/Counter-Strike:_Global_Offensive_Game_State_Integration)
// - 客户端主动 POST 数据，EZCS2 仅被动接收
// - 不读取任何游戏进程内存、不注入、不修改游戏

#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace ezcs2 {

// ----------------------------------------------------------------------------
// 公共数据类型
// ----------------------------------------------------------------------------

/// GSI 中的本地玩家武器槽
struct GSIWeapon {
    std::string name;       // e.g. "weapon_ak47"
    std::string label;      // e.g. "AK-47"
    int         ammoClip   = 0;
    int         ammoReserve = 0;
    std::string state;     // "active" / "holstered" / "reloading"
};

/// GSI 中的玩家对象（仅保存自己关心的字段）
struct GSIPlayer {
    std::string steamid;            // 玩家 SteamID
    std::string name;               // 玩家昵称
    std::string observerSlot;       // 当前观察位
    std::string team;               // "T" / "CT" / "spectator"
    std::string activity;           // "playing" / "menu" / "textinput" ...
    int         health   = 100;
    int         armor    = 0;
    bool        helmet   = false;
    int         money    = 0;
    int         kills    = 0;
    int         deaths   = 0;
    int         assists  = 0;
    int         roundKills    = 0;
    int         roundAssists  = 0;
    int         roundDeaths   = 0;
    float       matchAdr      = 0.0f; // 官方字段
    int         mvps          = 0;
    int         score         = 0;
    int         roundDamage   = 0;
    int         equipValue    = 0;
    float       position[3]   = {0, 0, 0};
    float       viewAnglePitch = 0.0f;
    float       viewAngleYaw   = 0.0f;
    float       forward[3]    = {0, 0, 0};
    bool        alive         = true;
    bool        flashed       = false;
    int         flashDuration = 0;
    bool        burning       = false;
    int         burnRemaining = 0;
    std::vector<GSIWeapon> weapons;
    GSIWeapon   activeWeapon;
};

/// GSI 回合信息
struct GSIRound {
    int         roundNumber = 0;
    std::string phase;     // "freezetime" / "live" / "over" / "paused"
    int         bombTimeRemaining = -1;
    bool        bombPlanted = false;
    std::string bombSite;  // "A" / "B"
    int         ctScore = 0;
    int         tScore  = 0;
    int         roundTimeRemaining = 0;
    int         roundTimeLimit = 0;
    int         defuseTimeRemaining = -1;
};

/// GSI 地图信息
struct GSIMap {
    std::string name;        // e.g. "de_dust2"
    std::string phase;       // "warmup" / "live" / "intermission" / "gameover"
    int         round        = 0;
    int         numRounds    = 30;     // MR12 / MR15
    int         teamCT_score = 0;
    int         teamT_score  = 0;
    float       currentSpectators = 0.0f;
    std::string mode;        // "competitive" / "casual" / "deathmatch" ...
};

/// 完整 GSI 快照（一次 POST 的全量数据）
struct GSIState {
    GSIProvider provider;
    GSIMap      map;
    GSIRound    round;
    GSIPlayer   player;       // 本地玩家（matched by steamid if needed）

    // 上一次的状态，用于差分事件
    GSIPlayer   prevPlayer;
    GSIRound    prevRound;

    std::chrono::system_clock::time_point receivedAt;
    bool        valid = false;
};

/// GSI Provider 信息
struct GSIProvider {
    std::string name;          // "Counter-Strike 2"
    std::string appid;         // "730"
    int         version        = 0;
    std::string steamid;       // 当前匹配的本地玩家 steamid
    std::string timestamp;
};

/// GSI 事件类型
enum class GameEventType {
    ROUND_START,
    ROUND_END,
    ROUND_FREEZETIME,
    BOMB_PLANT,
    BOMB_DEFUSE,
    BOMB_EXPLODE,
    BOMB_DROP,
    BOMB_PICKUP,
    PLAYER_DEATH,         // 自己死亡
    PLAYER_KILL,          // 自己击杀
    PLAYER_FLASHED,       // 自己被闪
    PLAYER_BURNING,       // 自己着火
    WEAPON_FIRE,          // 自己开枪（来自武器 ammo_clip 变化或日志事件）
    WEAPON_RELOAD,
    MATCH_START,
    MATCH_END,
    PHASE_CHANGED,
    UNKNOWN
};

/// GSI 事件
struct GameEvent {
    GameEventType type = GameEventType::UNKNOWN;
    std::string   description;
    std::chrono::system_clock::time_point timestamp;
    nlohmann::json raw;  // 原始上下文
};

// ----------------------------------------------------------------------------
// 监听器接口
// ----------------------------------------------------------------------------

class IGSIListener {
public:
    virtual ~IGSIListener() = default;
    virtual void onStateUpdate(const GSIState& state) = 0;
    virtual void onGameEvent(const GameEvent& event) = 0;
};

// ----------------------------------------------------------------------------
// GSIServer 类
// ----------------------------------------------------------------------------

/**
 * @brief GSI 数据中枢
 *
 * - 监听指定端口，接收 CS2 主动推送的 JSON 数据
 * - 解析为 GSIState/GameEvent
 * - 多线程安全，支持多监听者
 * - 完全本地（默认 127.0.0.1）
 */
class GSIServer {
public:
    GSIServer();
    ~GSIServer();

    /// @brief 启动监听
    /// @param port 监听端口
    /// @param bindAddress 绑定地址，默认 127.0.0.1（绝不监听 0.0.0.0）
    bool start(int port = 3000, const std::string& bindAddress = "127.0.0.1");

    /// @brief 停止监听
    void stop();

    /// @brief 是否运行中
    bool isRunning() const { return running_.load(); }

    /// @brief 端口
    int port() const { return port_; }

    /// @brief 获取最新状态
    GSIState currentState() const;

    /// @brief 最近事件历史
    std::vector<GameEvent> recentEvents(size_t maxCount = 100) const;

    /// @brief 注册监听者
    void addListener(IGSIListener* listener);
    void removeListener(IGSIListener* listener);

    /// @brief 设置 Auth Token（与 CS2 GSI 配置中的 auth 项匹配）
    void setAuthToken(const std::string& token);

private:
    class Impl;
    Impl* pImpl_;

    std::atomic<bool> running_{false};
    int port_ = 0;
    std::string bindAddress_;
    std::string authToken_;
};

} // namespace ezcs2
