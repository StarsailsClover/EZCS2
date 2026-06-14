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

// 预瞄点数据库 - 常见地图的标准预瞄点
static std::vector<PreaimSpot> defaultSpots = {
    // Dust2 预瞄点示�?    {"Long A Default", "de_dust2", {0, 0, 0}, {0, 0}, 15.0f, "长A默认预瞄"},
    {"Short A", "de_dust2", {0, 0, 0}, {0, 0}, 15.0f, "A小预�?},
    {"Mid XBox", "de_dust2", {0, 0, 0}, {0, 0}, 15.0f, "中门XBox预瞄"},
    
    // Mirage 预瞄点示�?    {"A Site Default", "de_mirage", {0, 0, 0}, {0, 0}, 15.0f, "A包点默认预瞄"},
    {"B Site Default", "de_mirage", {0, 0, 0}, {0, 0}, 15.0f, "B包点默认预瞄"},
    {"Palace", "de_mirage", {0, 0, 0}, {0, 0}, 15.0f, "A二楼预瞄"},
    {"Apps", "de_mirage", {0, 0, 0}, {0, 0}, 15.0f, "B小预�?},
};

class PreaimTrainer::Impl {
public:
    PlayerDataCollector* collector = nullptr;
    std::vector<PreaimSpot> spots;
    std::function<void(const PreaimResult&)> callback;
    
    bool enabled = false;
    std::string currentMap;
    
    // 统计
    int totalChecks = 0;
    int onTargetCount = 0;
    float deviationSum = 0.0f;
    float bestAccuracy = 0.0f;
    
    // 当前活跃预瞄�?    int activeSpotIndex = -1;
    
    // 计算两个角度之间的最小差�?    static float angleDiff(float a1, float a2) {
        float diff = a1 - a2;
        while (diff > 180) diff -= 360;
        while (diff < -180) diff += 360;
        return std::abs(diff);
    }
    
    // 计算准星与预瞄点的角度偏�?    float calculateDeviation(const LocalPlayerData& data, const PreaimSpot& spot) {
        float pitchDiff = angleDiff(data.viewAngles[0], spot.idealAngles[0]);
        float yawDiff = angleDiff(data.viewAngles[1], spot.idealAngles[1]);
        
        // 三维角度距离
        return std::sqrt(pitchDiff * pitchDiff + yawDiff * yawDiff);
    }
    
    // 自动选择最接近玩家视角的预瞄点
    int selectActiveSpot(const LocalPlayerData& data) {
        if (spots.empty()) return -1;
        
        int bestIndex = -1;
        float minDeviation = 9999.0f;
        
        for (size_t i = 0; i < spots.size(); ++i) {
            float dev = calculateDeviation(data, spots[i]);
            if (dev < minDeviation) {
                minDeviation = dev;
                bestIndex = static_cast<int>(i);
            }
        }
        
        return bestIndex;
    }
};

PreaimTrainer::PreaimTrainer()
    : pImpl(new Impl())
{
}

PreaimTrainer::~PreaimTrainer() = default;

void PreaimTrainer::initialize(PlayerDataCollector* collector) {
    pImpl->collector = collector;
}

bool PreaimTrainer::loadSpots(const std::string& map) {
    pImpl->currentMap = map;
    pImpl->spots.clear();
    
    // 加载该地图的预瞄�?    for (const auto& spot : defaultSpots) {
        if (spot.map == map || map.empty()) {
            pImpl->spots.push_back(spot);
        }
    }
    
    // 如果没有默认数据，添加一些通用点位
    if (pImpl->spots.empty()) {
        pImpl->spots.push_back({"Default Spot", map, {0, 0, 0}, {0, 0}, 15.0f, "默认预瞄�?});
    }
    
    return !pImpl->spots.empty();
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
    
    // 选择最接近的预瞄点
    pImpl->activeSpotIndex = pImpl->selectActiveSpot(data);
    
    if (pImpl->activeSpotIndex >= 0 && pImpl->activeSpotIndex < static_cast<int>(pImpl->spots.size())) {
        const auto& spot = pImpl->spots[pImpl->activeSpotIndex];
        
        // 计算偏差
        result.deviation = pImpl->calculateDeviation(data, spot);
        result.accuracy = std::max(0.0f, 100.0f - result.deviation * 2);
        result.isOnTarget = result.deviation < spot.tolerance;
        
        // 生成反馈
        if (result.isOnTarget) {
            result.feedback = "Good preaim at " + spot.name;
        } else if (result.deviation < 30.0f) {
            result.feedback = "Close, adjust slightly at " + spot.name;
        } else {
            result.feedback = "Preaim is off for " + spot.name;
        }
        
        // 更新统计
        pImpl->totalChecks++;
        pImpl->deviationSum += result.deviation;
        if (result.isOnTarget) {
            pImpl->onTargetCount++;
        }
        if (result.accuracy > pImpl->bestAccuracy) {
            pImpl->bestAccuracy = result.accuracy;
        }
        
        // 回调
        if (pImpl->callback) {
            pImpl->callback(result);
        }
    }
    
    result.totalChecks = pImpl->totalChecks;
    result.onTargetCount = pImpl->onTargetCount;
    result.averageDeviation = pImpl->totalChecks > 0 ? pImpl->deviationSum / pImpl->totalChecks : 0.0f;
    result.bestAccuracy = pImpl->bestAccuracy;
    
    return result;
}

std::vector<PreaimSpot> PreaimTrainer::getSpots() const {
    return pImpl->spots;
}

void PreaimTrainer::addSpot(const PreaimSpot& spot) {
    pImpl->spots.push_back(spot);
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
    result.onTargetCount = pImpl->onTargetCount;
    result.averageDeviation = pImpl->totalChecks > 0 ? pImpl->deviationSum / pImpl->totalChecks : 0.0f;
    result.bestAccuracy = pImpl->bestAccuracy;
    
    if (pImpl->totalChecks > 0) {
        float onTargetRate = static_cast<float>(pImpl->onTargetCount) / pImpl->totalChecks;
        result.accuracy = onTargetRate * 100.0f;
        
        if (onTargetRate > 0.7f) {
            result.feedback = "Excellent preaim control";
        } else if (onTargetRate > 0.4f) {
            result.feedback = "Good preaim control";
        } else {
            result.feedback = "Practice preaim positions";
        }
    }
    
    return result;
}

void PreaimTrainer::resetStats() {
    pImpl->totalChecks = 0;
    pImpl->onTargetCount = 0;
    pImpl->deviationSum = 0.0f;
    pImpl->bestAccuracy = 0.0f;
}

void PreaimTrainer::setResultCallback(std::function<void(const PreaimResult&)> callback) {
    pImpl->callback = callback;
}

} // namespace ezcs2
