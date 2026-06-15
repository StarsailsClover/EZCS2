// EZCS2
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "PreaimTrainer.hpp"
#include <cmath>
#include <algorithm>
#include <chrono>

namespace ezcs2 {

class PreaimTrainer::Impl {
public:
    PlayerDataCollector* collector = nullptr;
    std::function<void(const PreaimResult&)> callback;
    
    bool enabled = false;
    
    // 统计
    int totalChecks = 0;
    int perfectCount = 0;
    int goodCount = 0;
    float deviationSum = 0.0f;
    float bestAccuracy = 0.0f;
};

PreaimTrainer::PreaimTrainer()
    : pImpl(new Impl())
{
}

PreaimTrainer::~PreaimTrainer() {
    delete pImpl;
}

void PreaimTrainer::initialize(PlayerDataCollector* collector) {
    pImpl->collector = collector;
}

PreaimResult PreaimTrainer::update() {
    PreaimResult result;
    
    if (!pImpl->enabled || !pImpl->collector) {
        result.accuracy = 0.0f;
        result.isOnTarget = false;
        result.feedback = "Preaim trainer disabled";
        return result;
    }
    
    LocalPlayerData data = pImpl->collector->getCurrentData();
    
    // 获取玩家俯仰角 (Pitch)
    float pitch = data.viewAngles[0];
    
    // 头部高度基准通常是 pitch = 0
    // CS2 中视角向上是负数，向下是正数
    result.deviation = std::abs(pitch);
    
    // 完美: 偏差 < 1.0度
    // 良好: 偏差 < 3.0度
    // 偏差: 偏差 < 8.0度
    // 严重偏差: 偏差 >= 8.0度
    
    if (result.deviation < 1.0f) {
        result.accuracy = 100.0f;
        result.isOnTarget = true;
        result.feedback = "Perfect Head Level";
    } else if (result.deviation < 3.0f) {
        result.accuracy = 80.0f;
        result.isOnTarget = true;
        result.feedback = "Good Height";
    } else if (result.deviation < 8.0f) {
        result.accuracy = 50.0f;
        result.isOnTarget = false;
        result.feedback = "Slightly Off";
    } else {
        result.accuracy = 0.0f;
        result.isOnTarget = false;
        result.feedback = "Bad Preaim Height";
    }
    
    // 更新统计
    pImpl->totalChecks++;
    pImpl->deviationSum += result.deviation;
    if (result.deviation < 1.0f) {
        pImpl->perfectCount++;
    }
    if (result.deviation < 3.0f) {
        pImpl->goodCount++;
    }
    if (result.accuracy > pImpl->bestAccuracy) {
        pImpl->bestAccuracy = result.accuracy;
    }
    
    // 回调
    if (pImpl->callback) {
        pImpl->callback(result);
    }
    
    result.totalChecks = pImpl->totalChecks;
    result.onTargetCount = pImpl->perfectCount; // 使用完美占比作为onTarget
    result.averageDeviation = pImpl->totalChecks > 0 ? pImpl->deviationSum / pImpl->totalChecks : 0.0f;
    result.bestAccuracy = pImpl->bestAccuracy;
    
    return result;
}

void PreaimTrainer::setEnabled(bool enabled) {
    pImpl->enabled = enabled;
}

bool PreaimTrainer::isEnabled() const {
    return pImpl->enabled;
}

PreaimResult PreaimTrainer::getStats() const {
    PreaimResult result;
    result.totalChecks = pImpl->totalChecks;
    result.onTargetCount = pImpl->perfectCount;
    result.averageDeviation = pImpl->totalChecks > 0 ? pImpl->deviationSum / pImpl->totalChecks : 0.0f;
    result.bestAccuracy = pImpl->bestAccuracy;
    
    if (pImpl->totalChecks > 0) {
        float perfectRate = static_cast<float>(pImpl->perfectCount) / pImpl->totalChecks;
        result.accuracy = perfectRate * 100.0f;
        
        if (perfectRate > 0.5f) {
            result.feedback = "Excellent Head Level Control";
        } else if (perfectRate > 0.2f) {
            result.feedback = "Good Preaim Height";
        } else {
            result.feedback = "Keep crosshair at head level";
        }
    }
    
    return result;
}

void PreaimTrainer::resetStats() {
    pImpl->totalChecks = 0;
    pImpl->perfectCount = 0;
    pImpl->goodCount = 0;
    pImpl->deviationSum = 0.0f;
    pImpl->bestAccuracy = 0.0f;
}

void PreaimTrainer::setResultCallback(std::function<void(const PreaimResult&)> callback) {
    pImpl->callback = callback;
}

bool PreaimTrainer::loadSpots(const std::string& map) {
    return true; // no longer map specific spots
}

std::vector<PreaimSpot> PreaimTrainer::getSpots() const {
    return {};
}

void PreaimTrainer::addSpot(const PreaimSpot& spot) {
}

} // namespace ezcs2
