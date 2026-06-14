#pragma once

#include <chrono>
#include <vector>
#include <deque>
#include <mutex>
#include <memory>

namespace ezcs2 {

class MemoryReader;

struct LocalPlayerData {
    float position[3];
    float velocity[3];
    float horizontalSpeed;
    float viewAngles[2];
    float aimPunch[2];
    bool isAlive;
    int health;
    int armor;
    bool hasHelmet;
    int teamNum;
    int weaponIdx;
    std::string weaponName;
    int ammo;
    int reserveAmmo;
    bool isScoped;
    bool isReloading;
    int shotsFired;
    bool isFiring;
    bool isInAir;
    bool isWalking;
    bool isCrouching;
    bool isDucking;
    int roundKills;
    int roundDeaths;
    int roundAssists;
    float roundDamage;
    int headshots;
    
    LocalPlayerData() : 
        horizontalSpeed(0), isAlive(false), health(0), armor(0),
        hasHelmet(false), teamNum(0), weaponIdx(0), ammo(0),
        reserveAmmo(0), isScoped(false), isReloading(false),
        shotsFired(0), isFiring(false), isInAir(false),
        isWalking(false), isCrouching(false), isDucking(false),
        roundKills(0), roundDeaths(0), roundAssists(0),
        roundDamage(0), headshots(0) {
        position[0] = position[1] = position[2] = 0;
        velocity[0] = velocity[1] = velocity[2] = 0;
        viewAngles[0] = viewAngles[1] = 0;
        aimPunch[0] = aimPunch[1] = 0;
    }
};

struct DataPoint {
    std::chrono::steady_clock::time_point timestamp;
    LocalPlayerData data;
};

class PlayerDataCollector {
public:
    PlayerDataCollector();
    ~PlayerDataCollector();
    bool start();
    void stop();
    LocalPlayerData getCurrentData() const;
    std::vector<DataPoint> getHistory(int durationMs) const;
    bool isRunning() const { return running_; }

private:
    std::unique_ptr<MemoryReader> reader_;
    std::thread collectorThread_;
    bool running_;
    mutable std::mutex mutex_;
    LocalPlayerData currentData_;
    std::deque<DataPoint> history_;
    
    void updatePlayerData();
};

} // namespace ezcs2