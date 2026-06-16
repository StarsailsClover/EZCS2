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
#include <mutex>

namespace ezcs2 {

class AICoach::Impl {
public:
    PlayerDataCollector* collector = nullptr;
    std::function<void(const AICoachAdvice&)> callback;
    std::deque<AICoachAdvice> history;
    std::mutex dataMutex;
    
    bool enabled = false;
    bool voiceEnabled = false;
    
    // å†·å´è¿½è¸ª
    std::chrono::steady_clock::time_point lastAdviceTime;
    std::chrono::steady_clock::time_point lastCategoryAdvice[5]; // æŒ‰ç±»åˆ«å†·å?    
    // ç»Ÿè®¡
    int totalGiven = 0;
    int potentiallyFollowed = 0;
    
    // æ£€æµ‹æ˜¯å¦åº”è¯¥ç»™å‡ºå»ºè®?    bool shouldGiveAdvice(AICoachAdvice::Category category) {
        auto now = std::chrono::steady_clock::now();
        
        // å…¨å±€å†·å´ï¼šæ¯5ç§’æœ€å¤šä¸€æ¡å»ºè®?        auto globalCooldown = std::chrono::seconds(5);
        if (now - lastAdviceTime < globalCooldown) {
            return false;
        }
        
        // ç±»åˆ«å†·å´ï¼šæ¯15ç§’æ¯ç±»åˆ«æœ€å¤šä¸€æ?        auto categoryCooldown = std::chrono::seconds(15);
        int catIdx = static_cast<int>(category);
        if (catIdx >= 0 && catIdx < 5) {
            if (now - lastCategoryAdvice[catIdx] < categoryCooldown) {
                return false;
            }
        }
        
        return true;
    }
    
    // ç”Ÿæˆæ€¥åœç›¸å…³å»ºè®®
    std::vector<AICoachAdvice> generateCounterStrafeAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.playerData.horizontalSpeed > 80.0f && ctx.playerData.isFiring) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::WARNING;
            adv.message = "ä½ åœ¨ç§»åŠ¨ä¸­å¼€æžªï¼å…ˆæ€¥åœå†å°„å‡?;
            adv.context = "ç§»åŠ¨å°„å‡»æ£€æµ?;
            adv.confidence = 95.0f;
            adv.cooldownSeconds = 10;
            adv.category = AICoachAdvice::Category::COUNTER_STRAFE;
            advice.push_back(adv);
        }
        
        if (ctx.csResult.quality == CounterStrafeResult::Quality::MOVING && 
            ctx.csResult.totalShots > 3) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::SUGGESTION;
            adv.message = "ä½ çš„æ€¥åœéœ€è¦ç»ƒä¹ ï¼Œè¯•è¯•ADADæ€¥åœæŠ€å·?;
            adv.context = "æ€¥åœç»Ÿè®¡";
            adv.confidence = 85.0f;
            adv.cooldownSeconds = 30;
            adv.category = AICoachAdvice::Category::COUNTER_STRAFE;
            advice.push_back(adv);
        }
        
        return advice;
    }
    
    // ç”Ÿæˆé¢„çž„ç›¸å…³å»ºè®®
    std::vector<AICoachAdvice> generatePreaimAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.preaimResult.deviation > 30.0f) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::SUGGESTION;
            adv.message = "é¢„çž„åå·®è¾ƒå¤§ï¼Œå»ºè®®ç»ƒä¹ å›ºå®šé¢„çž„ç‚¹";
            adv.context = "é¢„çž„æ£€æµ?;
            adv.confidence = 80.0f;
            adv.cooldownSeconds = 20;
            adv.category = AICoachAdvice::Category::PREAIM;
            advice.push_back(adv);
        }
        
        return advice;
    }
    
    // ç”Ÿæˆç§»åŠ¨ç›¸å…³å»ºè®®
    std::vector<AICoachAdvice> generateMovementAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.playerData.health < 30 && !ctx.playerData.isCrouching) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::WARNING;
            adv.message = "è¡€é‡å±é™©ï¼å¯»æ‰¾æŽ©ä½“æˆ–è¹²ä¸‹å‡å°å—å‡»é¢ç§?;
            adv.context = "ä½Žè¡€é‡æ£€æµ?;
            adv.confidence = 90.0f;
            adv.cooldownSeconds = 15;
            adv.category = AICoachAdvice::Category::MOVEMENT;
            advice.push_back(adv);
        }
        
        if (ctx.playerData.isInAir) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::INFO;
            adv.message = "è·³è·ƒæ—¶æ— æ³•å‡†ç¡®å°„å‡»ï¼Œè½åœ°åŽå†å¼€ç?;
            adv.context = "è·³è·ƒæ£€æµ?;
            adv.confidence = 100.0f;
            adv.cooldownSeconds = 10;
            adv.category = AICoachAdvice::Category::MOVEMENT;
            advice.push_back(adv);
        }
        
        return advice;
    }
    
    // ç”Ÿæˆä½ç½®ç›¸å…³å»ºè®®
    std::vector<AICoachAdvice> generatePositioningAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.roundKills >= 3) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::INFO;
            adv.message = "è¡¨çŽ°å‡ºè‰²ï¼ç»§ç»­ä¿æŒ?;
            adv.context = "å¤šæ€å¥–åŠ±";
            adv.confidence = 100.0f;
            adv.cooldownSeconds = 30;
            adv.category = AICoachAdvice::Category::GENERAL;
            advice.push_back(adv);
        }
        
        return advice;
    }
    
    // ç”Ÿæˆä¸€èˆ¬å»ºè®?    std::vector<AICoachAdvice> generateGeneralAdvice(const GameContext& ctx) {
        std::vector<AICoachAdvice> advice;
        
        if (ctx.playerData.ammo < 10 && ctx.playerData.weaponIdx > 0) {
            AICoachAdvice adv;
            adv.urgency = AICoachAdvice::Urgency::WARNING;
            adv.message = "å¼¹è¯ä¸è¶³ï¼Œè€ƒè™‘æ¢å¼¹æˆ–æ¢æž?;
            adv.context = "ä½Žå¼¹è¯æ£€æµ?;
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
    
    // æ”¶é›†å„ç±»å»ºè®®
    auto csAdvice = pImpl->generateCounterStrafeAdvice(context);
    auto preaimAdvice = pImpl->generatePreaimAdvice(context);
    auto moveAdvice = pImpl->generateMovementAdvice(context);
    auto posAdvice = pImpl->generatePositioningAdvice(context);
    auto genAdvice = pImpl->generateGeneralAdvice(context);
    
    // åˆå¹¶å¹¶è¿‡æ»?    std::vector<AICoachAdvice> allAdvice;
    allAdvice.insert(allAdvice.end(), csAdvice.begin(), csAdvice.end());
    allAdvice.insert(allAdvice.end(), preaimAdvice.begin(), preaimAdvice.end());
    allAdvice.insert(allAdvice.end(), moveAdvice.begin(), moveAdvice.end());
    allAdvice.insert(allAdvice.end(), posAdvice.begin(), posAdvice.end());
    allAdvice.insert(allAdvice.end(), genAdvice.begin(), genAdvice.end());
    
    // æŒ‰ç´§æ€¥ç¨‹åº¦å’Œç½®ä¿¡åº¦æŽ’åº?    std::sort(allAdvice.begin(), allAdvice.end(),
        [](const AICoachAdvice& a, const AICoachAdvice& b) {
            if (a.urgency != b.urgency) {
                return static_cast<int>(a.urgency) > static_cast<int>(b.urgency);
            }
            return a.confidence > b.confidence;
        });
    
    // åº”ç”¨å†·å´è¿‡æ»¤å¹¶å‘å‡ºå»ºè®?    auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
    for (auto& adv : allAdvice) {
        if (pImpl->shouldGiveAdvice(adv.category)) {
            newAdvice.push_back(adv);
            pImpl->history.push_back(adv);
            pImpl->totalGiven++;
            
            // æ›´æ–°å†·å´
            pImpl->lastAdviceTime = now;
            int catIdx = static_cast<int>(adv.category);
            if (catIdx >= 0 && catIdx < 5) {
                pImpl->lastCategoryAdvice[catIdx] = now;
            }
            
            // å›žè°ƒ
            if (pImpl->callback) {
                pImpl->callback(adv);
            }
        }
    }
    
    // é™åˆ¶åŽ†å²è®°å½•å¤§å°
    while (pImpl->history.size() > 50) {
        pImpl->history.pop_front();
    }
    
    return newAdvice;
}

void AICoach::setAdviceCallback(std::function<void(const AICoachAdvice&)> callback) {
    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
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
    // è¿”å›žè¯¥ç±»åˆ«æœ€è¿‘çš„å»ºè®®æ¨¡æ¿
    std::vector<AICoachAdvice> templates;
    
    switch (category) {
        case AICoachAdvice::Category::COUNTER_STRAFE:
            templates.push_back({AICoachAdvice::Urgency::SUGGESTION, 
                "ç»ƒä¹ æ€¥åœæŠ€å·§ï¼šæŒ‰ç›¸åæ–¹å‘é”®åŽç«‹å³å¼€æž?,
                "æ€¥åœè®­ç»ƒ", 90.0f, 0, category});
            break;
        case AICoachAdvice::Category::PREAIM:
            templates.push_back({AICoachAdvice::Urgency::SUGGESTION,
                "è®°ä½å¸¸ç”¨é¢„çž„ç‚¹ä½ç½®ï¼Œä¿æŒå‡†æ˜Ÿåœ¨å¤´çº¿é«˜åº?,
                "é¢„çž„è®­ç»ƒ", 90.0f, 0, category});
            break;
        case AICoachAdvice::Category::MOVEMENT:
            templates.push_back({AICoachAdvice::Urgency::INFO,
                "åˆç†ä½¿ç”¨é™æ­¥å’Œè¹²ä¸‹ï¼ŒæŽ§åˆ¶è„šæ­¥å£?,
                "ç§»åŠ¨æŠ€å·?, 85.0f, 0, category});
            break;
        case AICoachAdvice::Category::POSITIONING:
            templates.push_back({AICoachAdvice::Urgency::SUGGESTION,
                "é€‰æ‹©æœ‰æŽ©ä½“çš„ä½ç½®ï¼Œé¿å…æš´éœ²åœ¨å¤šä¸ªæžªçº¿ä¸?,
                "ç«™ä½é€‰æ‹©", 90.0f, 0, category});
            break;
        default:
            templates.push_back({AICoachAdvice::Urgency::INFO,
                "ä¿æŒå†·é™ï¼Œä¸“æ³¨äºŽæ¯ä¸€æ¬¡å¯¹æž?,
                "ä¸€èˆ¬å»ºè®?, 100.0f, 0, category});
            break;
    }
    
    return templates;
}

std::vector<AICoachAdvice> AICoach::getRecentAdvice(int count) const {
    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
    std::vector<AICoachAdvice> result;
    int start = static_cast<int>(pImpl->history.size()) - count;
    if (start < 0) start = 0;
    
    for (size_t i = start; i < pImpl->history.size(); ++i) {
        result.push_back(pImpl->history[i]);
    }
    
    return result;
}

void AICoach::clearHistory() {
    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
    pImpl->history.clear();
}

AICoach::AdviceStats AICoach::getStats() const {
    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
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
