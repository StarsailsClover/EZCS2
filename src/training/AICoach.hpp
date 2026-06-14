#pragma once

#include "../core/PlayerData.hpp"
#include "CounterStrafeTrainer.hpp"
#include "PreaimTrainer.hpp"
#include <string>
#include <vector>
#include <functional>

namespace ezcs2 {

/**
 * @brief AI建议消息
 */
struct AICoachAdvice {
    enum class Urgency {
        INFO,       // 普通信息
        SUGGESTION, // 建议
        WARNING,    // 警告
        CRITICAL    // 重要警告
    };

    Urgency urgency;
    std::string message;        // 提示内容
    std::string context;        // 触发情境
    float confidence;           // AI置信度 (0-100)
    int cooldownSeconds;        // 冷却时间(避免重复提示)

    // 分类
    enum class Category {
        COUNTER_STRAFE,     // 急停相关
        PREAIM,             // 预瞄相关
        MOVEMENT,           // 移动相关
        UTILITY,            // 道具相关
        POSITIONING,        // 站位相关
        GENERAL             // 一般建议
    };
    Category category;
};

/**
 * @brief 游戏状态上下文
 */
struct GameContext {
    LocalPlayerData playerData;
    CounterStrafeResult csResult;
    PreaimResult preaimResult;
    
    // GSI数据
    int roundKills;
    int roundDeaths;
    std::string gamePhase;
    int roundNumber;
    
    // 计算数据
    float recentAccuracy;         // 最近准确度
    float avgSpeed;             // 平均速度
    bool isInDanger;            // 是否处于危险状态
};

/**
 * @brief AI教练助手
 * 
 * 功能：分析游戏状态，提供实时建议
 * 合规性：仅提供建议，不执行任何操作
 */
class AICoach {
public:
    AICoach();
    ~AICoach();

    /**
     * @brief 初始化
     * @param collector 数据采集器
     */
    void initialize(PlayerDataCollector* collector);

    /**
     * @brief 更新（每帧调用）
     * @param context 游戏上下文
     * @return 新的建议（如果有）
     */
    std::vector<AICoachAdvice> update(const GameContext& context);

    /**
     * @brief 设置建议回调
     * @param callback 回调函数
     */
    void setAdviceCallback(std::function<void(const AICoachAdvice&)> callback);

    /**
     * @brief 设置是否启用
     */
    void setEnabled(bool enabled);
    bool isEnabled() const;

    /**
     * @brief 设置语音输出
     * @param enabled 是否启用TTS
     */
    void setVoiceEnabled(bool enabled);
    bool isVoiceEnabled() const;

    /**
     * @brief 手动请求建议
     * @param category 建议类别
     * @return 建议列表
     */
    std::vector<AICoachAdvice> requestAdvice(AICoachAdvice::Category category);

    /**
     * @brief获取最近的历史建议
     * @param count 数量
     */
    std::vector<AICoachAdvice> getRecentAdvice(int count = 10) const;

    /**
     * @brief 清除建议历史
     */
    void clearHistory();

    /**
     * @brief 获取当前会话的建议统计
     */
    struct AdviceStats {
        int totalGiven;
        int followedCount;      // 估计被采纳的数量
        int ignoredCount;
        float averageConfidence;
    };
    AdviceStats getStats() const;

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ezcs2