// CounterStrafeTrainer.cpp - 简化版本
#include "CounterStrafeTrainer.hpp"
#include <cmath>
#include <chrono>

namespace ezcs2 {

CounterStrafeTrainer::CounterStrafeTrainer() : enabled_(false) {
    totalShots = 0;
    perfectStops = 0;
    goodStops = 0;
    insufficientStops = 0;
    movingShots = 0;
    speedSum = 0.0f;
    lastShotsFired = 0;
}

CounterStrafeTrainer::~CounterStrafeTrainer() = default;

void CounterStrafeTrainer::initialize(PlayerDataCollector* collector) {
    dataCollector_ = collector;
}

CounterStrafeResult::Quality CounterStrafeTrainer::evaluateStop(float speed) const {
    if (speed < 5.0f) return CounterStrafeResult::Quality::PERFECT;
    if (speed < 15.0f) return CounterStrafeResult::Quality::GOOD;
    if (speed < 30.0f) return CounterStrafeResult::Quality::INSUFFICIENT;
    return CounterStrafeResult::Quality::MOVING;
}

std::string CounterStrafeTrainer::getFeedbackText(CounterStrafeResult::Quality quality) const {
    switch (quality) {
        case CounterStrafeResult::Quality::PERFECT:
            return "Perfect Counter-Strafe!";
        case CounterStrafeResult::Quality::GOOD:
            return "Good Stop";
        case CounterStrafeResult::Quality::INSUFFICIENT:
            return "Counter-strafe harder";
        case CounterStrafeResult::Quality::MOVING:
            return "STOP before shooting!";
        default:
            return "";
    }
}

float CounterStrafeTrainer::calculateAccuracy(CounterStrafeResult::Quality quality) const {
    switch (quality) {
        case CounterStrafeResult::Quality::PERFECT: return 100.0f;
        case CounterStrafeResult::Quality::GOOD: return 80.0f;
        case CounterStrafeResult::Quality::INSUFFICIENT: return 50.0f;
        case CounterStrafeResult::Quality::MOVING: return 20.0f;
        default: return 0.0f;
    }
}

CounterStrafeResult CounterStrafeTrainer::update() {
    CounterStrafeResult result;
    
    if (!enabled_ || !dataCollector_) {
        result.quality = CounterStrafeResult::Quality::MOVING;
        result.accuracy = 0.0f;
        result.feedback = "Trainer disabled";
        return result;
    }

    LocalPlayerData data = dataCollector_->getCurrentData();
    
    result.horizontalSpeed = data.horizontalSpeed;
    result.wasFiring = data.isFiring;
    
    if (data.shotsFired > lastShotsFired) {
        // Shot fired
        result.quality = evaluateStop(data.horizontalSpeed);
        result.accuracy = calculateAccuracy(result.quality);
        result.feedback = getFeedbackText(result.quality);

        // Use delta in case multiple shots were fired between ticks (e.g., low tickrate)
        int newShots = data.shotsFired - lastShotsFired;
        
        {
            std::lock_guard<std::mutex> lock(statsMutex_);
            totalShots += newShots;
            speedSum += data.horizontalSpeed * newShots;

            switch (result.quality) {
                case CounterStrafeResult::Quality::PERFECT:
                    perfectStops += newShots;
                    break;
                case CounterStrafeResult::Quality::GOOD:
                    goodStops += newShots;
                    break;
                case CounterStrafeResult::Quality::INSUFFICIENT:
                    insufficientStops += newShots;
                    break;
                case CounterStrafeResult::Quality::MOVING:
                    movingShots += newShots;
                    break;
            }
        }

        lastShotTime = std::chrono::steady_clock::now();

        if (callback_) {
            callback_(result);
        }
    } else {
        result.quality = evaluateStop(data.horizontalSpeed);
        result.accuracy = data.horizontalSpeed < 30.0f ? 
            (100.0f - data.horizontalSpeed * (100.0f/30.0f)) : 0.0f;
        
        if (data.horizontalSpeed < 5.0f) {
            result.feedback = "Ready to shoot";
        } else if (data.horizontalSpeed < 15.0f) {
            result.feedback = "Almost stopped";
        } else {
            result.feedback = "Moving...";
        }
    }
    
    // reset shotsFired tracking if player respawns or new round
    if (data.shotsFired < lastShotsFired) {
        lastShotsFired = data.shotsFired;
    } else {
        lastShotsFired = data.shotsFired;
    }

    {
        std::lock_guard<std::mutex> lock(statsMutex_);
        result.totalShots = totalShots;
        result.perfectStops = perfectStops;
        result.goodStops = goodStops;
        result.insufficientStops = insufficientStops;
        result.movingShots = movingShots;
        result.averageSpeed = totalShots > 0 ? speedSum / totalShots : 0.0f;
    }

    return result;
}

void CounterStrafeTrainer::resetStats() {
    std::lock_guard<std::mutex> lock(statsMutex_);
    totalShots = 0;
    perfectStops = 0;
    goodStops = 0;
    movingShots = 0;
    speedSum = 0.0f;
}

void CounterStrafeTrainer::setResultCallback(std::function<void(const CounterStrafeResult&)> callback) {
    callback_ = callback;
}

CounterStrafeResult CounterStrafeTrainer::getStats() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    CounterStrafeResult result;
    result.totalShots = totalShots;
    result.perfectStops = perfectStops;
    result.goodStops = goodStops;
    result.insufficientStops = insufficientStops;
    result.movingShots = movingShots;
    result.averageSpeed = totalShots > 0 ? speedSum / totalShots : 0.0f;
    
    if (totalShots > 0) {
        float perfectRate = static_cast<float>(perfectStops) / totalShots;
        float goodRate = static_cast<float>(goodStops) / totalShots;
        
        if (perfectRate > 0.7f) {
            result.quality = CounterStrafeResult::Quality::PERFECT;
        } else if ((perfectRate + goodRate) > 0.7f) {
            result.quality = CounterStrafeResult::Quality::GOOD;
        } else {
            result.quality = CounterStrafeResult::Quality::INSUFFICIENT;
        }
        
        result.accuracy = static_cast<float>(perfectStops + goodStops) / totalShots * 100.0f;
    }
    
    return result;
}

} // namespace ezcs2