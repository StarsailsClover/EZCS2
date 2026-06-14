#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>

namespace ezcs2 {

struct TrainingSession;
struct ShotRecord;

/**
 * @brief Web仪表盘服务
 * 
 * 提供本地HTTP服务，展示训练数据
 * 合规性：仅本地访问 (127.0.0.1)
 */
class WebDashboard {
public:
    WebDashboard();
    ~WebDashboard();

    /**
     * @brief 启动Web服务
     * @param port 端口 (默认8081)
     * @return 是否成功
     */
    bool start(int port = 8081);

    /**
     * @brief 停止服务
     */
    void stop();

    /**
     * @brief 检查是否运行
     */
    bool isRunning() const;

    /**
     * @brief 获取服务URL
     */
    std::string getURL() const;

    /**
     * @brief 设置数据提供者
     * @param provider 返回会话列表的回调
     */
    void setSessionProvider(std::function<std::vector<TrainingSession>()> provider);

    /**
     * @brief 设置射击记录提供者
     * @param provider 返回射击记录的回调
     */
    void setShotProvider(std::function<std::vector<ShotRecord>(int sessionId)> provider);

    /**
     * @brief 设置统计数据提供者
     * @param provider 返回总体统计的回调
     */
    void setStatsProvider(std::function<std::string()> provider);

    /**
     * @brief 刷新数据
     */
    void refreshData();

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ezcs2