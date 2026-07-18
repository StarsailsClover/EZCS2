#include "CounterStrafeTrainer.hpp"
#include <cmath>
#include <chrono>

namespace ezcs2 {

// Pimpl implementation
class CounterStrafeTrainer::Impl {
public:
    PlayerDataCollector* dataCollector_ = nullptr;
    std::function<void(const CounterStrafeResult&)> callback_;
    bool enabled_ = false;
    mutable std::mutex statsMutex_;

    int totalShots = 0;
    int perfectStops = 0;
    int goodStops = 0;
    int insufficientStops = 0;
    int movingShots = 0;
    float speedSum = 0.0f;

    int lastShotsFired = 0;
    std::chrono::steady_clock::time_point lastShotTime;
    bool wasFiring = false;
};

CounterStrafeTrainer::CounterStrafeTrainer() : pImpl(new Impl()) {}
CounterStrafeTrainer::~CounterStrafeTrainer() { delete pImpl; }

void CounterStrafeTrainer::initialize(PlayerDataCollector* collector) {
    pImpl->dataCollector_ = collector;
}

CounterStrafeResult::Quality CounterStrafeTrainer::evaluateStop(float speed) const {
    if (speed < 5.0f) return CounterStrafeResult::Quality::PERFECT;
    if (speed < 30.0f) return CounterStrafeResult::Quality::GOOD;
    if (speed < 80.0f) return CounterStrafeResult::Quality::INSUFFICIENT;
    return CounterStrafeResult::Quality::MOVING;
}

CounterStrafeResult CounterStrafeTrainer::update() {
    CounterStrafeResult result;
    
    if (!pImpl->enabled_ || !pImpl->dataCollector_) {
        result.quality = CounterStrafeResult::Quality::MOVING;
        return result;
    }

    LocalPlayerData data = pImpl->dataCollector_->getCurrentData();
    result.horizontalSpeed = data.horizontalSpeed;
    result.wasFiring = data.isFiring;
    
    if (data.isFiring && !pImpl->wasFiring) {
        result.quality = evaluateStop(data.horizontalSpeed);
        pImpl->totalShots++;
        // 累加速度用于计算 averageSpeed（之前漏了，导致 averageSpeed 永远是 0）
        pImpl->speedSum += data.horizontalSpeed;

        switch (result.quality) {
            case CounterStrafeResult::Quality::PERFECT: pImpl->perfectStops++; break;
            case CounterStrafeResult::Quality::GOOD: pImpl->goodStops++; break;
            case CounterStrafeResult::Quality::INSUFFICIENT: pImpl->insufficientStops++; break;
            case CounterStrafeResult::Quality::MOVING: pImpl->movingShots++; break;
        }

        pImpl->lastShotTime = std::chrono::steady_clock::now();
        if (pImpl->callback_) pImpl->callback_(result);
    }

    pImpl->wasFiring = data.isFiring;
    result.totalShots = pImpl->totalShots;
    result.perfectStops = pImpl->perfectStops;
    result.goodStops = pImpl->goodStops;
    result.insufficientStops = pImpl->insufficientStops;
    result.movingShots = pImpl->movingShots;
    result.averageSpeed = pImpl->totalShots > 0 ? pImpl->speedSum / pImpl->totalShots : 0.0f;
    
    return result;
}

void CounterStrafeTrainer::resetStats() {
    pImpl->totalShots = 0;
    pImpl->perfectStops = 0;
    pImpl->goodStops = 0;
    pImpl->movingShots = 0;
    pImpl->speedSum = 0.0f;
}

void CounterStrafeTrainer::setResultCallback(std::function<void(const CounterStrafeResult&)> cb) {
    pImpl->callback_ = cb;
}

void CounterStrafeTrainer::setEnabled(bool enabled) { pImpl->enabled_ = enabled; }
bool CounterStrafeTrainer::isEnabled() const { return pImpl->enabled_; }

CounterStrafeResult CounterStrafeTrainer::getStats() const {
    CounterStrafeResult r;
    r.totalShots = pImpl->totalShots;
    r.perfectStops = pImpl->perfectStops;
    r.goodStops = pImpl->goodStops;
    r.movingShots = pImpl->movingShots;
    r.averageSpeed = pImpl->totalShots > 0 ? pImpl->speedSum / pImpl->totalShots : 0.0f;
    return r;
}

} // namespace ezcs2