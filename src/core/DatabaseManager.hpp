#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>

namespace ezcs2 {

/**
 * @brief 数据库会话记录
 */
struct TrainingSession {
    int id;
    std::string startTime;
    std::string endTime;
    int durationSeconds;
    
    // 急停统计
    int totalShots;
    int perfectStops;
    int goodStops;
    int movingShots;
    float averageSpeed;
    float csScore;
    
    // 预瞄统计
    float preaimAccuracy;
    float averageDeviation;
    int preaimChecks;
    
    // 回合数据
    int roundsPlayed;
    int kills;
    int deaths;
    float kdr;
};

/**
 * @brief 单发数据记录
 */
struct ShotRecord {
    int id;
    int sessionId;
    std::string timestamp;
    float position[3];
    float viewAngles[2];
    float horizontalSpeed;
    bool wasMoving;
    float deviation;  // 准星偏差
    int weaponId;
};

/**
 * @brief SQLite数据库管理器
 */
class DatabaseManager {
public:
    DatabaseManager();
    ~DatabaseManager();

    /**
     * @brief 初始化数据库
     * @param dbPath 数据库文件路径
     * @return 是否成功
     */
    bool initialize(const std::string& dbPath = "ezcs2_data.db");

    /**
     * @brief 关闭数据库
     */
    void shutdown();

    /**
     * @brief 开始新会话
     * @return 会话ID
     */
    int startSession();

    /**
     * @brief 结束会话
     * @param sessionId 会话ID
     * @param stats 统计数据
     */
    void endSession(int sessionId, const TrainingSession& stats);

    /**
     * @brief 记录射击数据
     * @param sessionId 会话ID
     * @param record 射击记录
     */
    void recordShot(int sessionId, const ShotRecord& record);

    /**
     * @brief 获取历史会话
     * @param limit 最大数量
     * @return 会话列表
     */
    std::vector<TrainingSession> getSessions(int limit = 50);

    /**
     * @brief 获取会话的射击记录
     * @param sessionId 会话ID
     * @return 射击记录列表
     */
    std::vector<ShotRecord> getShots(int sessionId);

    /**
     * @brief 获取统计数据
     * @return 总体统计
     */
    TrainingSession getOverallStats();

    /**
     * @brief 删除旧数据
     * @param daysToKeep 保留天数
     */
    void cleanupOldData(int daysToKeep = 30);

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ezcs2