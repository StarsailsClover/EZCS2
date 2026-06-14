// EZCS2
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "AICoach.hpp"
#include <chrono>
#include <deque>
#include <algorithm>

namespace ezcs2 {

class AICoach::Impl {
public:
    PlayerDataCollector* collector = nullptr;
    std::function<void(const AICoachAdvice&)> callback;
    std::deque<AICoachAdvice> history;
    
    bool enabled = false;
    bool voiceEnabled = false;
    
    // 冷却追踪
    std::chrono::steady_clock::time_point lastAdviceTime;
    std::chrono::steady_clock::time_point lastCategoryAdvice[5]; // 按类别冷�?    
    // 统计
    int totalGiven = 0;
    int potentiallyFollowed = 0;
    
    // 检测是否应该给出建�?    bool shouldGiveAdvice(AICoachAdvice::Category category) {
        auto now = std::chrono::steady_clock::now();
        
        // 全局冷却：每5秒最多一条建�?        auto globalCooldown = std::chrono::seconds(5);
        if (now - lastAdviceTime < globalCooldown) {
            return false;
        }
        
        // 类别冷却：每15秒每类别最多一�?        auto categoryCooldown = std::chrono::seconds(15);
        int catIdx = static_cast<int>(category);
        if (catIdx >= 0 && catIdx < 5) {
            if (now - lastCategoryAdvice[catIdx] < categoryCooldown) {
                return false;
            }
        }
        
        return true;
    }
    
    // 生成急停相关建议
    std::vector<AICoachAdvice> generateCounterStrafeAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.playerData.horizontalSpeed > 80.0f && ctx.playerData.isFiring) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::WARNING;
            adv.message = "你在移动中开枪！先急停再射�?;
            adv.context = "移动射击检�?;
            adv.confidence = 95.0f;
            adv.cooldownSeconds = 10;
            adv.category = AICoachAdvice::Category::COUNTER_STRAFE;
            advice.push_back(adv);
        }
        
        if (ctx.csResult.quality == CounterStrafeResult::Quality::MOVING && 
            ctx.csResult.totalShots > 3) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::SUGGESTION;
            adv.message = "你的急停需要练习，试试ADAD急停技�?;
            adv.context = "急停统计";
            adv.confidence = 85.0f;
            adv.cooldownSeconds = 30;
            adv.category = AICoachAdvice::Category::COUNTER_STRAFE;
            advice.push_back(adv);
        }
        
        return advice;
    }
    
    // 生成预瞄相关建议
    std::vector<AICoachAdvice> generatePreaimAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.preaimResult.deviation > 30.0f) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::SUGGESTION;
            adv.message = "预瞄偏差较大，建议练习固定预瞄点";
            adv.context = "预瞄检�?;
            adv.confidence = 80.0f;
            adv.cooldownSeconds = 20;
            adv.category = AICoachAdvice::Category::PREAIM;
            advice.push_back(adv);
        }
        
        return advice;
    }
    
    // 生成移动相关建议
    std::vector<AICoachAdvice> generateMovementAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.playerData.health < 30 && !ctx.playerData.isCrouching) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::WARNING;
            adv.message = "血量危险！寻找掩体或蹲下减小受击面�?;
            adv.context = "低血量检�?;
            adv.confidence = 90.0f;
            adv.cooldownSeconds = 15;
            adv.category = AICoachAdvice::Category::MOVEMENT;
            advice.push_back(adv);
        }
        
        if (ctx.playerData.isInAir) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::INFO;
            adv.message = "跳跃时无法准确射击，落地后再开�?;
            adv.context = "跳跃检�?;
            adv.confidence = 100.0f;
            adv.cooldownSeconds = 10;
            adv.category = AICoachAdvice::Category::MOVEMENT;
            advice.push_back(adv);
        }
        
        return advice;
    }
    
    // 生成位置相关建议
    std::vector<AICoachAdvice> generatePositioningAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.roundKills >= 3) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::INFO;
            adv.message = "表现出色！继续保�?;
            adv.context = "多杀奖励";
            adv.confidence = 100.0f;
            adv.cooldownSeconds = 30;
            adv.category = AICoachAdvice::Category::GENERAL;
            advice.push_back(adv);
        }
        
        return advice;
    }
    
    // 生成一般建�?    std::vector<AICoachAdvice> generateGeneralAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.playerData.ammo < 10 && ctx.playerData.weaponIdx > 0) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::WARNING;
            adv.message = "弹药不足，考虑换弹或换�?;
            adv.context = "低弹药检�?;
            adv.confidence = 95.0f;
            adv.cooldownSeconds = 10;
            adv.category = AICoachAdvice::Category::GENERAL;
            advice.push_back(adv);
        }
        
        return advice;
    }
};

AICoach::AICoach()
    : pImpl(new Impl())
{
}

AICoach::~AICoach() = default;

void AICoach::initialize(PlayerDataCollector* collector) {
    pImpl->collector = collector;
}

std::vector<AICoachAdvice> AICoach::update(const GameContext& context) {
    std::vector<AICoachAdvice> newAdvice;
    
    if (!pImpl->enabled) {
        return newAdvice;
    }
    
    // 收集各类建议
    auto csAdvice = pImpl->generateCounterStrafeAdvice(context);
    auto preaimAdvice = pImpl->generatePreaimAdvice(context);
    auto moveAdvice = pImpl->generateMovementAdvice(context);
    auto posAdvice = pImpl->generatePositioningAdvice(context);
    auto genAdvice = pImpl->generateGeneralAdvice(context);
    
    // 合并并过�?    std::vector<AICoachAdvice> allAdvice;
    allAdvice.insert(allAdvice.end(), csAdvice.begin(), csAdvice.end());
    allAdvice.insert(allAdvice.end(), preaimAdvice.begin(), preaimAdvice.end());
    allAdvice.insert(allAdvice.end(), moveAdvice.begin(), moveAdvice.end());
    allAdvice.insert(allAdvice.end(), posAdvice.begin(), posAdvice.end());
    allAdvice.insert(allAdvice.end(), genAdvice.begin(), genAdvice.end());
    
    // 按紧急程度和置信度排�?    std::sort(allAdvice.begin(), allAdvice.end(),
        [](const AICoachAdvice& a, const AICoachAdvice& b) {
            if (a.urgency != b.urgency) {
                return static_cast<int>(a.urgency) > static_cast<int>(b.urgency);
            }
            return a.confidence > b.confidence;
        });
    
    // 应用冷却过滤并发出建�?    auto now = std::chrono::steady_clock::now();
    for (auto& adv : allAdvice) {
        if (pImpl->shouldGiveAdvice(adv.category)) {
            newAdvice.push_back(adv);
            pImpl->history.push_back(adv);
            pImpl->totalGiven++;
            
            // 更新冷却
            pImpl->lastAdviceTime = now;
            int catIdx = static_cast<int>(adv.category);
            if (catIdx >= 0 && catIdx < 5) {
                pImpl->lastCategoryAdvice[catIdx] = now;
            }
            
            // 回调
            if (pImpl->callback) {
                pImpl->callback(adv);
            }
        }
    }
    
    // 限制历史记录大小
    while (pImpl->history.size() > 50) {
        pImpl->history.pop_front();
    }
    
    return newAdvice;
}

void AICoach::setAdviceCallback(std::function<void(const AICoachAdvice&)> callback) {
    pImpl->callback = callback;
}

void AICoach::setEnabled(bool enabled) {
    pImpl->enabled = enabled;
}

bool AICoach::isEnabled() const {
    return pImpl->enabled;
}

void AICoach::setVoiceEnabled(bool enabled) {
    pImpl->voiceEnabled = enabled;
}

bool AICoach::isVoiceEnabled() const {
    return pImpl->voiceEnabled;
}

std::vector<AICoachAdvice> AICoach::requestAdvice(AICoachAdvice::Category category) {
    // 返回该类别最近的建议模板
    std::vector<AICoachAdvice> templates;
    
    switch (category) {
        case AICoachAdvice::Category::COUNTER_STRAFE:
            templates.push_back({AICoachAdvice::Urgency::SUGGESTION, 
                "练习急停技巧：按相反方向键后立即开�?,
                "急停训练", 90.0f, 0, category});
            break;
        case AICoachAdvice::Category::PREAIM:
            templates.push_back({AICoachAdvice::Urgency::SUGGESTION,
                "记住常用预瞄点位置，保持准星在头线高�?,
                "预瞄训练", 90.0f, 0, category});
            break;
        case AICoachAdvice::Category::MOVEMENT:
            templates.push_back({AICoachAdvice::Urgency::INFO,
                "合理使用静步和蹲下，控制脚步�?,
                "移动技�?, 85.0f, 0, category});
            break;
        case AICoachAdvice::Category::POSITIONING:
            templates.push_back({AICoachAdvice::Urgency::SUGGESTION,
                "选择有掩体的位置，避免暴露在多个枪线�?,
                "站位选择", 90.0f, 0, category});
            break;
        default:
            templates.push_back({AICoachAdvice::Urgency::INFO,
                "保持冷静，专注于每一次对�?,
                "一般建�?, 100.0f, 0, category});
            break;
    }
    
    return templates;
}

std::vector<AICoachAdvice> AICoach::getRecentAdvice(int count) const {
    std::vector<AICoachAdvice> result;
    int start = static_cast<int>(pImpl->history.size()) - count;
    if (start < 0) start = 0;
    
    for (size_t i = start; i < pImpl->history.size(); ++i) {
        result.push_back(pImpl->history[i]);
    }
    
    return result;
}

void AICoach::clearHistory() {
    pImpl->history.clear();
}

AICoach::AdviceStats AICoach::getStats() const {
    AdviceStats stats;
    stats.totalGiven = pImpl->totalGiven;
    stats.followedCount = pImpl->potentiallyFollowed;
    stats.ignoredCount = stats.totalGiven - stats.followedCount;
    
    float totalConfidence = 0.0f;
    for (const auto& adv : pImpl->history) {
        totalConfidence += adv.confidence;
    }
    stats.averageConfidence = pImpl->history.empty() ? 0.0f : 
        totalConfidence / pImpl->history.size();
    
    return stats;
}

} // namespace ezcs2
