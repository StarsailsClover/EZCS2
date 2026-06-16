#pragma once

#include "Launcher.hpp"
#include <memory>

namespace ezcs2 {

/**
 * @brief 启动器UI
 * 
 * 提供可视化的部署界面
 */
class LauncherUI {
public:
    LauncherUI();
    ~LauncherUI();

    /**
     * @brief 初始化
     * @return 是否成功
     */
    bool initialize();

    /**
     * @brief 显示启动器窗口
     * @return 用户是否选择启动主程序
     */
    bool show();

    /**
     * @brief 关闭
     */
    void shutdown();

    /**
     * @brief 设置启动完成回调
     */
    void setLaunchCallback(std::function<void()> callback);

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ezcs2