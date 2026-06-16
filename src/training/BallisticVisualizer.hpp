#pragma once

#include "../core/PlayerData.hpp"
#include <vector>
#include <deque>

namespace ezcs2 {

/**
 * @brief 弹道点
 */
struct BulletPoint {
    float position[3];          // 子弹位置
    float time;                 // 发射时间 (相对于开始射击)
    int bulletIndex;            // 第几颗子弹
};

/**
 * @brief 武器后坐力模式
 */
struct RecoilPattern {
    int weaponId;
    std::string weaponName;
    std::vector<std::pair<float, float>> pattern;  // (x偏移, y偏移) 数组
    int bulletsInPattern;       // 模式包含多少发
    float compensationScale;    // 补偿比例
};

/**
 * @brief 弹道可视化数据
 */
struct BallisticData {
    // 实际弹道
    std::deque<BulletPoint> actualTrajectory;
    
    // 理论后坐力模式
    RecoilPattern theoreticalPattern;
    
    // 对比数据
    float deviation;              // 与理论模式的偏差
    float controlScore;           // 控枪评分 (0-100)
    
    // 统计
    int shotsInBurst;
    float sprayTime;
    bool isControlling;           // 是否在进行压枪
};

/**
 * @brief 弹道可视化器
 * 
 * 功能：记录并可视化弹道轨迹
 * 合规性：仅记录本地玩家的弹道，用于训练反馈
 */
class BallisticVisualizer {
public:
    BallisticVisualizer();
    ~BallisticVisualizer();

    /**
     * @brief 初始化
     * @param collector 数据采集器
     */
    void initialize(PlayerDataCollector* collector);

    /**
     * @brief 更新（每帧调用）
     */
    void update();

    /**
     * @brief 获取当前弹道数据
     */
    BallisticData getData() const;

    /**
     * @brief 获取最近N次连射的数据
     * @param count 次数
     */
    std::vector<BallisticData> getRecentSprays(int count = 5) const;

    /**
     * @brief 重置当前记录
     */
    void reset();

    /**
     * @brief 是否正在记录
     */
    bool isRecording() const;

    /**
     * @brief 加载武器后坐力模式
     * @param weaponId 武器ID
     */
    RecoilPattern getPattern(int weaponId) const;

    /**
     * @brief 设置是否启用
     */
    void setEnabled(bool enabled);
    bool isEnabled() const;

    /**
     * @brief 渲染ImGui弹道图
     * @param width 图表宽度
     * @param height 图表高度
     */
    void renderBallisticGraph(float width = 300, float height = 200);

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ezcs2