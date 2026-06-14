// CounterStrafeTrainer.cpp - 简化版本
#include "CounterStrafeTrainer.hpp"
#include <cmath>
#include <chrono>

namespace ezcs2 {

CounterStrafeTrainer::CounterStrafeTrainer() : dataCollector_(nullptr), enabled_(false) {
    totalShots = 0;
    perfectStops = 0;
    goodStops = 0;
    insufficientStops = 0;
    movingShots = 0;
    speedSum = 0.0f;
    wasFiring = false;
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
    const int previousShotsFired = data.shotsFired < lastShotsFired ? 0 : lastShotsFired;
    const bool isNewShot = data.shotsFired > previousShotsFired;
    
    result.horizontalSpeed = data.horizontalSpeed;
    result.wasFiring = data.isFiring;
    
    if (isNewShot) {
        result.quality = evaluateStop(data.horizontalSpeed);
        result.accuracy = calculateAccuracy(result.quality);
        result.feedback = getFeedbackText(result.quality);
        
        totalShots++;
        speedSum += data.horizontalSpeed;
        
        switch (result.quality) {
            case CounterStrafeResult::Quality::PERFECT:
                perfectStops++;
                break;
            case CounterStrafeResult::Quality::GOOD:
                goodStops++;
                break;
            case CounterStrafeResult::Quality::INSUFFICIENT:
                insufficientStops++;
                break;
            case CounterStrafeResult::Quality::MOVING:
                movingShots++;
                break;
        }
        
        lastShotTime = std::chrono::steady_clock::now();
    } else {
        result.quality = evaluateStop(data.horizontalSpeed);
        result.accuracy = calculateAccuracy(result.quality);
        
        if (data.horizontalSpeed < 5.0f) {
            result.feedback = "Ready to shoot";
        } else if (data.horizontalSpeed < 15.0f) {
            result.feedback = "Almost stopped";
        } else if (data.horizontalSpeed < 30.0f) {
            result.feedback = "Need a cleaner stop";
        } else {
            result.feedback = "Moving...";
        }
    }
    
    wasFiring = data.isFiring;
    lastShotsFired = data.shotsFired;
    
    result.totalShots = totalShots;
    result.perfectStops = perfectStops;
    result.goodStops = goodStops;
    result.insufficientStops = insufficientStops;
    result.movingShots = movingShots;
    result.averageSpeed = totalShots > 0 ? speedSum / totalShots : 0.0f;

    if (isNewShot && callback_) {
        callback_(result);
    }
    
    return result;
}

void CounterStrafeTrainer::resetStats() {
    totalShots = 0;
    perfectStops = 0;
    goodStops = 0;
    insufficientStops = 0;
    movingShots = 0;
    speedSum = 0.0f;
    wasFiring = false;
    lastShotsFired = 0;
}

void CounterStrafeTrainer::setResultCallback(std::function<void(const CounterStrafeResult&)> callback) {
    callback_ = callback;
}

CounterStrafeResult CounterStrafeTrainer::getStats() const {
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
        float insufficientRate = static_cast<float>(insufficientStops) / totalShots;
        
        if (perfectRate > 0.7f) {
            result.quality = CounterStrafeResult::Quality::PERFECT;
        } else if ((perfectRate + goodRate) > 0.7f) {
            result.quality = CounterStrafeResult::Quality::GOOD;
        } else if ((perfectRate + goodRate + insufficientRate) > 0.7f) {
            result.quality = CounterStrafeResult::Quality::INSUFFICIENT;
        } else {
            result.quality = CounterStrafeResult::Quality::MOVING;
        }
        
        result.accuracy = (perfectStops * 100.0f + goodStops * 80.0f +
                          insufficientStops * 50.0f +
                          movingShots * 20.0f) / totalShots;
    }
    
    return result;
}

} // namespace ezcs2
