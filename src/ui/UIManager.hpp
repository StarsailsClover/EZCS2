#pragma once

#include "../training/CounterStrafeTrainer.hpp"
#include "../training/PreaimTrainer.hpp"
#include "../core/PlayerData.hpp"
#include <memory>
#include <functional>
#include <string>
#include <Windows.h>

namespace ezcs2 {

/**
 * @brief 游戏内覆盖UI管理器
 * 
 * 最佳实践:
 * - 使用CS2窗口作为父窗口
 * - 透明层叠窗口
 * - D3D11渲染
 */
class UIManager {
public:
    UIManager();
    ~UIManager();

    /**
     * @brief 初始化UI
     * @param gameHwnd 游戏窗口句柄 (可选,用于作为父窗口)
     * @return 是否成功
     */
    bool initialize(HWND gameHwnd = nullptr);

    /**
     * @brief 关闭UI
     */
    void shutdown();

    /**
     * @brief 渲染一帧
     */
    void render();

    /**
     * @brief 检查是否运行
     */
    bool isRunning() const;
    void processMessages();

    /**
     * @brief 切换显示
     */
    void toggle();

    /**
     * @brief 设置可见性
     */
    void toggle();
    void setVisible(bool visible);
    bool isVisible() const;
    
    // 供内部注入版本调用的渲染函数
    void drawOverlay();

    // 数据设置
    void setCounterStrafeData(const CounterStrafeResult& data);
    void setPlayerData(const LocalPlayerData& data);
    void addMessage(const std::string& message, float duration = 5.0f);
    void setScore(float score);

    /**
     * @brief 获取窗口句柄
     */
    HWND getHwnd() const;

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ezcs2