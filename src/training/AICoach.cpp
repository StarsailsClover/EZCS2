#include "AICoach.hpp"
#include <chrono>
#include <algorithm>

namespace ezcs2 {

class AICoach::Impl {
public:
    PlayerDataCollector* collector = nullptr;
    std::function<void(const AICoachAdvice&)> callback;
    bool enabled = false;
    std::vector<AICoachAdvice> history;
    
    std::vector<AICoachAdvice> generateAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.playerData.horizontalSpeed > 80.0f && ctx.playerData.isFiring) {
            AICoachAdvice a;
            a.urgency = AICoachAdvice::Urgency::WARNING;
            a.message = "Stop before shooting!";
            a.category = AICoachAdvice::Category::COUNTER_STRAFE;
            advice.push_back(a);
        }
        
        return advice;
    }
};

AICoach::AICoach() : pImpl(new Impl()) {}
AICoach::~AICoach() { delete pImpl; }

void AICoach::initialize(PlayerDataCollector* collector) {
    pImpl->collector = collector;
}

std::vector<AICoachAdvice> AICoach::update(const GameContext& context) {
    if (!pImpl->enabled) return {};
    return pImpl->generateAdvice(context);
}

void AICoach::setAdviceCallback(std::function<void(const AICoachAdvice&)> cb) {
    pImpl->callback = cb;
}

std::vector<AICoachAdvice> AICoach::getRecentAdvice(int count) const {
    std::vector<AICoachAdvice> result;
    int start = static_cast<int>(pImpl->history.size()) - count;
    if (start < 0) start = 0;
    for (int i = start; i < pImpl->history.size(); ++i) {
        result.push_back(pImpl->history[i]);
    }
    return result;
}

void AICoach::setEnabled(bool enabled) { pImpl->enabled = enabled; }
bool AICoach::isEnabled() const { return pImpl->enabled; }

} // namespace ezcs2