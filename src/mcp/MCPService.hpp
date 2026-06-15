#pragma once

#include <memory>
#include <string>
#include <functional>
#include <nlohmann/json.hpp>

namespace ezcs2 {

/**
 * @brief MCP (Model Context Protocol) 服务
 * 
 * 提供本地AI访问游戏数据的接口
 * 合规性：仅返回本地玩家数据，无外部连接
 */
class MCPService {
public:
    MCPService();
    ~MCPService();

    /**
     * @brief 启动MCP服务
     * @param port 服务端口 (默认8080)
     * @return 是否成功
     */
    bool start(int port = 8080);

    /**
     * @brief 停止服务
     */
    void stop();

    /**
     * @brief 检查服务是否运行
     */
    bool isRunning() const;

    /**
     * @brief 设置游戏状态JSON提供者
     * @param provider 返回当前游戏状态的回调
     */
    void setGameStateProvider(std::function<std::string()> provider);

    /**
     * @brief 设置训练统计提供者
     * @param provider 返回训练统计的回调
     */
    void setTrainingStatsProvider(std::function<std::string()> provider);

    /**
     * @brief 设置事件订阅处理器
     * @param handler 处理事件订阅请求
     */
    void setEventSubscriptionHandler(std::function<std::string(const std::string&)> handler);

    /**
     * @brief 设置消息发送处理器
     * @param handler 处理发送到游戏中的消息
     */
    void setMessageHandler(std::function<void(const std::string&, int, int)> handler);

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ezcs2