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
     * @brief 设置实时数据提供者（GSI 快照 JSON）
     */
    void setLiveProvider(std::function<std::string()> provider);

    /**
     * @brief 设置评分数据提供者（rating + rating_status JSON）
     *        当事件级数据不足时应返回 {"rating":null,"rating_status":"insufficient_event_data"}
     */
    void setRatingProvider(std::function<std::string()> provider);

    /**
     * @brief 设置 Demo 解析提供者
     *        接收 .dem 文件绝对路径，触发解析 + 评分，返回最新 rating JSON
     *        （或解析失败时的错误 JSON）
     */
    void setDemoParseProvider(std::function<std::string(const std::string& demoPath)> provider);

    /**
     * @brief 设置 Replay 控制提供者（Phase 3）
     *        action: "start" / "stop" / "status" / "parse" / "export"
     *          - start: 开始录制；body 可含 {"label":"..."}
     *          - stop:  停止录制；返回 status JSON
     *          - status: 返回录制状态 JSON
     *          - parse: 停止录制 + 立即评分 + 缓存，返回最新 rating JSON
     *          - export: 返回完整 EZCS2 Replay JSON
     * @param provider 处理函数
     */
    void setReplayControlProvider(std::function<std::string(const std::string& action,
                                                            const std::string& body)> provider);

    /**
     * @brief 设置 Lua 脚本控制提供者（Phase 4）
     *        action: "status" / "reload"
     *          - status: 返回已加载脚本列表 + 计数
     *          - reload: 重新扫描 scripts/lua/ 加载所有 .lua
     */
    void setScriptControlProvider(std::function<std::string(const std::string& action)> provider);

    /**
     * @brief 刷新数据
     */
    void refreshData();

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ezcs2