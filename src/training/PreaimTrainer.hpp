#pragma once

#include "../core/PlayerData.hpp"
#include <string>
#include <vector>
#include <functional>

namespace ezcs2 {

/**
 * @brief 预瞄点定义
 */
struct PreaimSpot {
    std::string name;           // 点位名称
    std::string map;            // 地图名称
    float position[3];          // 预瞄位置
    float idealAngles[2];       // 理想视角
    float tolerance;            // 容差角度
    std::string description;    // 描述
};

/**
 * @brief 预瞄检查结果
 */
struct PreaimResult {
    enum class Quality {
        PERFECT,
        GOOD,
        BAD,
        TERRIBLE
    };

    Quality quality;
    float deviation;
    float accuracy;
    bool isOnTarget;
    std::string feedback;

    // 统计
    int totalChecks;
    int onTargetCount;
    int perfectCount;
    int goodCount;
    int badCount;
    int terribleCount;
    float averageDeviation;
    float bestAccuracy;

    PreaimResult() :
        quality(Quality::TERRIBLE), deviation(0.0f), accuracy(0.0f), isOnTarget(false),
        totalChecks(0), onTargetCount(0), perfectCount(0), goodCount(0), badCount(0), terribleCount(0),
        averageDeviation(0.0f), bestAccuracy(0.0f) {}
};

/**
 * @brief 预瞄训练器
 */
class PreaimTrainer {
private:
    class Impl;
    Impl* pImpl;

public:
    PreaimTrainer();
    ~PreaimTrainer();

    void initialize(PlayerDataCollector* collector);
    bool loadSpots(const std::string& map);
    PreaimResult update();
    std::vector<PreaimSpot> getSpots() const;
    void addSpot(const PreaimSpot& spot);
    void setEnabled(bool enabled);
    bool isEnabled() const;
    void resetStats();
    void setResultCallback(std::function<void(const PreaimResult&)> cb);
    PreaimResult getStats() const;
};

} // namespace ezcs2
