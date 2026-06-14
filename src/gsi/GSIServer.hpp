#pragma once

#include <string>
#include <vector>
#include <functional>

namespace ezcs2 {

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

private:
    class Impl;
    Impl* pImpl;
    bool running_;
};

} // namespace ezcs2