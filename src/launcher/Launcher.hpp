#pragma once

#include <string>
#include <vector>
#include <functional>

namespace ezcs2 {

/**
 * @brief 部署状态
 */
struct DeployStatus {
    enum class Status {
        PENDING,      // 等待中
        CHECKING,     // 检查中
        DEPLOYING,    // 部署中
        READY,        // 就绪
        ERROR         // 错误
    };
    
    Status status;
    std::string message;
    int progress;  // 0-100
    bool canLaunch;
};

/**
 * @brief 检查项结果
 */
struct CheckResult {
    std::string name;
    bool passed;
    std::string message;
    bool isCritical;  // 是否关键项
};

/**
 * @brief EZCS2智能启动器
 * 
 * 功能：
 * - 自动检查环境
 * - 自动部署配置文件
 * - 自动启动CS2
 * - 一键完成所有准备
 */
class Launcher {
public:
    Launcher();
    ~Launcher();

    /**
     * @brief 运行完整部署流程
     * @return 是否成功
     */
    bool runDeployment();

    /**
     * @brief 检查所有依赖
     * @return 检查结果列表
     */
    std::vector<CheckResult> checkEnvironment();

    /**
     * @brief 部署配置文件
     * @return 是否成功
     */
    bool deployConfigFiles();

    /**
     * @brief 检查CS2是否安装
     * @return 是否安装
     */
    bool isCS2Installed();

    /**
     * @brief 获取CS2安装路径
     * @return 安装路径
     */
    std::string getCS2Path();

    /**
     * @brief 启动CS2
     * @param launchOptions 启动参数
     * @return 是否成功启动
     */
    bool launchCS2(const std::string& launchOptions = "");

    /**
     * @brief 通过Steam启动CS2
     * @return 是否成功
     */
    bool launchCS2ViaSteam();

    /**
     * @brief 等待CS2启动
     * @param timeoutMs 超时时间(毫秒)
     * @return 是否成功
     */
    bool waitForCS2(int timeoutMs = 30000);

    /**
     * @brief 设置状态回调
     * @param callback 回调函数
     */
    void setStatusCallback(std::function<void(const DeployStatus&)> callback);

    /**
     * @brief 获取当前状态
     */
    DeployStatus getStatus() const;

    /**
     * @brief 获取最后错误信息
     */
    std::string getLastError() const;

    /**
     * @brief 创建桌面快捷方式
     * @return 是否成功
     */
    bool createDesktopShortcut();

    /**
     * @brief 注册自动启动（可选）
     * @param enable 是否启用
     * @return 是否成功
     */
    bool setAutoStart(bool enable);

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ezcs2