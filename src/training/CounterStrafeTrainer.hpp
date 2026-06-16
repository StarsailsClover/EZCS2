#pragma once

#include "../core/PlayerData.hpp"
#include <string>
#include <vector>
#include <functional>
#include <mutex>

namespace ezcs2 {

struct CounterStrafeResult {
    enum class Quality {
        PERFECT,
        GOOD,
        INSUFFICIENT,
        MOVING
    };

    Quality quality;
    std::string feedback;
    float accuracy;
    float horizontalSpeed;
    bool wasFiring;

    int totalShots;
    int perfectStops;
    int goodStops;
    int insufficientStops;
    int movingShots;
    float averageSpeed;

    CounterStrafeResult() :
        quality(Quality::MOVING), accuracy(0.0f),
        horizontalSpeed(0.0f), wasFiring(false),
        totalShots(0), perfectStops(0), goodStops(0), insufficientStops(0),
        movingShots(0), averageSpeed(0.0f) {}
};

class CounterStrafeTrainer {
public:
    CounterStrafeTrainer();
    ~CounterStrafeTrainer();

    void initialize(PlayerDataCollector* collector);
    CounterStrafeResult update();
    void resetStats();
    void setResultCallback(std::function<void(const CounterStrafeResult&)> callback);
    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool isEnabled() const { return enabled_; }
    CounterStrafeResult getStats() const;

private:
    PlayerDataCollector* dataCollector_;
    std::function<void(const CounterStrafeResult&)> callback_;
    bool enabled_;
    mutable std::mutex statsMutex_;

    int totalShots;
    int perfectStops;
    int goodStops;
    int insufficientStops;
    int movingShots;
    float speedSum;

    // Internal state
    int lastShotsFired;
    std::chrono::steady_clock::time_point lastShotTime;

    CounterStrafeResult::Quality evaluateStop(float speed) const;
    std::string getFeedbackText(CounterStrafeResult::Quality quality) const;
    float calculateAccuracy(CounterStrafeResult::Quality quality) const;
};

} // namespace ezcs2