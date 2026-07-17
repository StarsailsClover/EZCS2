#pragma once

#include <string>
#include <vector>
#include <functional>
#include <cstdint>

namespace ezcs2 {

struct CompetitiveSnapshot {
    std::uint64_t sequence = 0;
    bool valid = false;
    std::string playerName;
    std::string steamId;
    std::string playerTeam;
    std::string activity;
    std::string mapName;
    std::string mapPhase;
    std::string roundPhase;
    std::string roundWinner;
    int roundNumber = 0;
    int ctScore = 0;
    int tScore = 0;
    int kills = 0;
    int deaths = 0;
    int assists = 0;
    int mvps = 0;
    int score = 0;
    int health = 0;
    int armor = 0;
    int roundKills = 0;
    int roundHeadshots = 0;
    int roundDamage = 0;
};

/**
 * @brief GSI (Game State Integration) 数据接收器
 * 
 * 合规性说明：
 * - 使用CS2官方GSI协议
 * - 接收CS2主动推送的游戏数据
 * - 完全合规的官方API
 */
class GSIServer {
public:
    GSIServer();
    ~GSIServer();
    bool start(int port = 3000);
    void stop();
    bool isRunning() const;
    std::string getLastData() const;
    void setDataCallback(std::function<void(const std::string&)> callback);
    int getPlayerKills() const;
    int getPlayerDeaths() const;
    int getPlayerAssists() const;
    std::string getGamePhase() const;
    int getRoundNumber() const;
    std::string getPlayerName() const;
    CompetitiveSnapshot getCompetitiveSnapshot() const;
    std::string getCompetitiveSnapshotJson() const;

private:
    class Impl;
    Impl* pImpl;
    bool running_;
};

} // namespace ezcs2
