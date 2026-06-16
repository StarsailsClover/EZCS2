#pragma once

#include "../core/PlayerData.hpp"
#include <string>
#include <vector>
#include <functional>

namespace ezcs2 {

/**
 * @brief 预瞄点定义
 */
struct PreaimSpot {
    std::string name;           // 点位名称 (如 "Mirage A Site Default")
    std::string map;            // 地图名称
    float position[3];          // 预瞄位置
    float idealAngles[2];       // 理想视角 (pitch, yaw)
    float tolerance;            // 容差角度
    std::string description;    // 描述
};

/**
 * @brief 预瞄检查结果
 */
struct PreaimResult {
    enum class Quality {
        PERFECT,
        GOOD,
        BAD,
        TERRIBLE
    };

    Quality quality;
    float deviation;            // 当前准星与理想预瞄点的角度偏差
    float accuracy;             // 准确度 (100 - deviation)
    bool isOnTarget;            // 是否在目标范围内
    std::string feedback;       // 反馈信息
    
    // 统计
    int totalChecks;
    int perfectCount;
    int goodCount;
    int badCount;
    int terribleCount;
    float averageDeviation;
    float bestAccuracy;
    
    PreaimResult() : 
        quality(Quality::TERRIBLE), deviation(0.0f), accuracy(0.0f), isOnTarget(false),
        totalChecks(0), perfectCount(0), goodCount(0), badCount(0), terribleCount(0),
        averageDeviation(0.0f), bestAccuracy(0.0f) {}
};

/**
 * @brief 预瞄训练器
 * 
 * 功能：检测玩家预瞄位置是否准确
 * 合规性：仅分析本地玩家视角，不读取敌方位置
 */
class PreaimTrainer {
public:
    PreaimTrainer();
    ~PreaimTrainer();

    /**
     * @brief 初始化
     * @param collector 数据采集器
     */
    void initialize(PlayerDataCollector* collector);

    /**
     * @brief 加载预瞄点数据库
     * @param map 地图名称
     * @return 是否成功
     */
    bool loadSpots(const std::string& map);

    /**
     * @brief 更新预瞄检查
     * @return 当前检查结果
     */
    PreaimResult update();

    /**
     * @brief 获取当前地图的所有预瞄点
     */
    std::vector<PreaimSpot> getSpots() const;

    /**
     * @brief 添加自定义预瞄点
     * @param spot 预瞄点
     */
    void addSpot(const PreaimSpot& spot);

    /**
     * @brief 设置是否启用
     */
    void setEnabled(bool enabled);
    bool isEnabled() const;

    /**
     * @brief 获取统计数据
     */
    PreaimResult getStats() const;

    /**
     * @brief 重置统计
     */
    void resetStats();

    /**
     * @brief 设置结果回调
     */
    void setResultCallback(std::function<void(const PreaimResult&)> callback);

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ezcs2