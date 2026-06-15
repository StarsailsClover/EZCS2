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
    
    result.horizontalSpeed = data.horizontalSpeed;
    result.wasFiring = data.isFiring;
    
    bool isNewShot = data.shotsFired > 0 && lastShotsFired == 0;
    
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
        
        if (callback_) {
            callback_(result);
        }
    } else {
        result.quality = evaluateStop(data.horizontalSpeed);
        result.accuracy = data.horizontalSpeed < 80.0f ? 
            (100.0f - data.horizontalSpeed) : 0.0f;
        
        if (data.horizontalSpeed < 5.0f) {
            result.feedback = "Ready to shoot";
        } else if (data.horizontalSpeed < 30.0f) {
            result.feedback = "Almost stopped";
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
    
    return result;
}

void CounterStrafeTrainer::resetStats() {
    totalShots = 0;
    perfectStops = 0;
    goodStops = 0;
    insufficientStops = 0;
    movingShots = 0;
    speedSum = 0.0f;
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
        
        if (perfectRate > 0.7f) {
            result.quality = CounterStrafeResult::Quality::PERFECT;
        } else if ((perfectRate + goodRate) > 0.7f) {
            result.quality = CounterStrafeResult::Quality::GOOD;
        } else {
            result.quality = CounterStrafeResult::Quality::INSUFFICIENT;
        }
        
        result.accuracy = (perfectStops + goodStops) * 100.0f / totalShots;
    }
    
    return result;
}

} // namespace ezcs2