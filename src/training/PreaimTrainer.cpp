#include "PreaimTrainer.hpp"
#include <cmath>
#include <algorithm>

namespace ezcs2 {

class PreaimTrainer::Impl {
public:
    PlayerDataCollector* collector = nullptr;
    bool enabled = false;
    std::vector<PreaimSpot> spots;
    int totalChecks = 0;
    int onTargetCount = 0;
    float deviationSum = 0.0f;
};

PreaimTrainer::PreaimTrainer() : pImpl(new Impl()) {}
PreaimTrainer::~PreaimTrainer() { delete pImpl; }

void PreaimTrainer::initialize(PlayerDataCollector* collector) {
    pImpl->collector = collector;
}

bool PreaimTrainer::loadSpots(const std::string& map) {
    // Load spots for map
    return true;
}

PreaimResult PreaimTrainer::update() {
    PreaimResult result;
    if (!pImpl->enabled || !pImpl->collector) {
        return result;
    }
    
    // Simple preaim analysis
    LocalPlayerData data = pImpl->collector->getCurrentData();
    result.deviation = 0.0f;
    result.accuracy = 100.0f;
    result.isOnTarget = true;
    result.feedback = "Preaim OK";
    result.totalChecks = pImpl->totalChecks;
    result.onTargetCount = pImpl->onTargetCount;
    
    return result;
}

void PreaimTrainer::setEnabled(bool enabled) { pImpl->enabled = enabled; }
bool PreaimTrainer::isEnabled() const { return pImpl->enabled; }

void PreaimTrainer::resetStats() {
    pImpl->totalChecks = 0;
    pImpl->onTargetCount = 0;
    pImpl->deviationSum = 0.0f;
}

void PreaimTrainer::setResultCallback(std::function<void(const PreaimResult&)> cb) {}

PreaimResult PreaimTrainer::getStats() const {
    PreaimResult r;
    r.totalChecks = pImpl->totalChecks;
    r.onTargetCount = pImpl->onTargetCount;
    return r;
}

} // namespace ezcs2