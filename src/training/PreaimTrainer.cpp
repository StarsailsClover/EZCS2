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
#include <mutex>

namespace ezcs2 {

// é¢„çž„ç‚¹æ•°æ®åº“ - å¸¸è§åœ°å›¾çš„æ ‡å‡†é¢„çž„ç‚¹
static std::vector<PreaimSpot> defaultSpots = {
    // Dust2 é¢„çž„ç‚¹ç¤ºä¾?    {"Long A Default", "de_dust2", {0, 0, 0}, {0, 0}, 15.0f, "é•¿Aé»˜è®¤é¢„çž„"},
    {"Short A", "de_dust2", {0, 0, 0}, {0, 0}, 15.0f, "Aå°é¢„çž?},
    {"Mid XBox", "de_dust2", {0, 0, 0}, {0, 0}, 15.0f, "ä¸­é—¨XBoxé¢„çž„"},

    // Mirage é¢„çž„ç‚¹ç¤ºä¾?    {"A Site Default", "de_mirage", {0, 0, 0}, {0, 0}, 15.0f, "AåŒ…ç‚¹é»˜è®¤é¢„çž„"},
    {"B Site Default", "de_mirage", {0, 0, 0}, {0, 0}, 15.0f, "BåŒ…ç‚¹é»˜è®¤é¢„çž„"},
    {"Palace", "de_mirage", {0, 0, 0}, {0, 0}, 15.0f, "AäºŒæ¥¼é¢„çž„"},
    {"Apps", "de_mirage", {0, 0, 0}, {0, 0}, 15.0f, "Bå°é¢„çž?},
};

class PreaimTrainer::Impl {
public:
    PlayerDataCollector* collector = nullptr;
    std::function<void(const PreaimResult&)> callback;

    bool enabled = false;
    std::mutex statsMutex;

    // 统计
    int totalChecks = 0;
    int perfectCount = 0;
    int goodCount = 0;
    int badCount = 0;
    int terribleCount = 0;
    float deviationSum = 0.0f;
    float bestAccuracy = 0.0f;
    
    PreaimResult::Quality evaluatePitch(float pitch, float& outDeviation) {
        // Flat ground head height is ~0 pitch
        // We evaluate based on absolute pitch
        outDeviation = std::abs(pitch);
        
        if (outDeviation <= 1.0f) return PreaimResult::Quality::PERFECT;
        if (outDeviation <= 3.0f) return PreaimResult::Quality::GOOD;
        if (outDeviation <= 7.0f) return PreaimResult::Quality::BAD;
        return PreaimResult::Quality::TERRIBLE;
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
    // Spots not used for pitch-based preaim training
    return true;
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
    
    // Check pitch
    result.quality = pImpl->evaluatePitch(data.viewAngles[0], result.deviation);
    result.accuracy = std::max(0.0f, 100.0f - result.deviation * 5.0f);
    result.isOnTarget = result.quality == PreaimResult::Quality::PERFECT;
    
    {
        std::lock_guard<std::mutex> lock(pImpl->statsMutex);
        switch (result.quality) {
            case PreaimResult::Quality::PERFECT:
                result.feedback = "Perfect Head Level";
                pImpl->perfectCount++;
                break;
            case PreaimResult::Quality::GOOD:
                result.feedback = "Good Head Level";
                pImpl->goodCount++;
                break;
            case PreaimResult::Quality::BAD:
                result.feedback = "Aiming too high/low";
                pImpl->badCount++;
                break;
            case PreaimResult::Quality::TERRIBLE:
                result.feedback = "Terrible Head Level (Floor/Sky)";
                pImpl->terribleCount++;
                break;
        }

        pImpl->totalChecks++;
        pImpl->deviationSum += result.deviation;

        if (result.accuracy > pImpl->bestAccuracy) {
            pImpl->bestAccuracy = result.accuracy;
        }

        result.totalChecks = pImpl->totalChecks;
        result.perfectCount = pImpl->perfectCount;
        result.goodCount = pImpl->goodCount;
        result.badCount = pImpl->badCount;
        result.terribleCount = pImpl->terribleCount;
        result.averageDeviation = pImpl->totalChecks > 0 ? pImpl->deviationSum / pImpl->totalChecks : 0.0f;
        result.bestAccuracy = pImpl->bestAccuracy;
    }

    if (pImpl->callback) {
        pImpl->callback(result);
    }

    return result;
}

std::vector<PreaimSpot> PreaimTrainer::getSpots() const {
    return {};
}

void PreaimTrainer::addSpot(const PreaimSpot& spot) {
    // Deprecated for pitch-based
}

void PreaimTrainer::setEnabled(bool enabled) {
    pImpl->enabled = enabled;
}

bool PreaimTrainer::isEnabled() const {
    return pImpl->enabled;
}

PreaimResult PreaimTrainer::getStats() const {
    std::lock_guard<std::mutex> lock(pImpl->statsMutex);
    PreaimResult result;
    result.totalChecks = pImpl->totalChecks;
    result.perfectCount = pImpl->perfectCount;
    result.goodCount = pImpl->goodCount;
    result.badCount = pImpl->badCount;
    result.terribleCount = pImpl->terribleCount;
    result.averageDeviation = pImpl->totalChecks > 0 ? pImpl->deviationSum / pImpl->totalChecks : 0.0f;
    result.bestAccuracy = pImpl->bestAccuracy;

    if (pImpl->totalChecks > 0) {
        float perfectRate = static_cast<float>(pImpl->perfectCount) / pImpl->totalChecks;
        result.accuracy = perfectRate * 100.0f;

        if (perfectRate > 0.7f) {
            result.feedback = "Excellent crosshair placement";
        } else if (perfectRate > 0.4f) {
            result.feedback = "Good crosshair placement";
        } else {
            result.feedback = "Practice keeping crosshair at head level";
        }
    }

    return result;
}

void PreaimTrainer::resetStats() {
    std::lock_guard<std::mutex> lock(pImpl->statsMutex);
    pImpl->totalChecks = 0;
    pImpl->perfectCount = 0;
    pImpl->goodCount = 0;
    pImpl->badCount = 0;
    pImpl->terribleCount = 0;
    pImpl->deviationSum = 0.0f;
    pImpl->bestAccuracy = 0.0f;
}

void PreaimTrainer::setResultCallback(std::function<void(const PreaimResult&)> callback) {
    pImpl->callback = callback;
}

} // namespace ezcs2
