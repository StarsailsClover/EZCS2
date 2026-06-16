// EZCS2 - 使用游戏内覆盖最佳实践
// 参考: 正确的透明覆盖窗口实现

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <iostream>
#include <fstream>
#include <string>
#include <thread>
#include <chrono>
#include <atomic>

#include "core/PlayerData.hpp"
#include "utils/MemoryReader.hpp"
#include "gsi/GSIServer.hpp"
#include "training/CounterStrafeTrainer.hpp"
#include "ui/UIManager.hpp"
#include "mcp/MCPService.hpp"

using namespace ezcs2;

// 全局退出标志
std::atomic<bool> g_running{false};

// 热键监听
void HotkeyThread(UIManager* ui) {
    while (g_running) {
        // Insert - 切换UI显示
        if (GetAsyncKeyState(VK_INSERT) & 1) {
            bool visible = ui->isVisible();
            ui->setVisible(!visible);
        }
        // End - 退出程序
        if (GetAsyncKeyState(VK_END) & 0x8000) {
            g_running = false;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    // 创建日志
    std::ofstream log("ezcs2.log");
    log << "EZCS2 Starting..." << std::endl;

    // 组件初始化
    GSIServer gsiServer;
    PlayerDataCollector dataCollector;
    CounterStrafeTrainer csTrainer;
    UIManager uiManager;
    MCPService mcpService;

    // 1. 启动GSI
    if (!gsiServer.start(3000)) {
        log << "GSI failed" << std::endl;
        return 1;
    }
    log << "GSI: 3000" << std::endl;

    // 2. 数据采集
    dataCollector.start();
    csTrainer.initialize(&dataCollector);
    csTrainer.setEnabled(true);

    // 3. UI (关键: 必须在CS2之后启动才能正确覆盖)
    log << "Waiting for CS2..." << std::endl;
    HWND cs2Hwnd = nullptr;
    for (int i = 0; i < 30 && !cs2Hwnd; i++) {
        cs2Hwnd = FindWindowA("SDL_app", "Counter-Strike 2");
        if (!cs2Hwnd) cs2Hwnd = FindWindowA(NULL, "Counter-Strike 2");
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    
    if (!uiManager.initialize(cs2Hwnd)) {
        log << "UI init failed" << std::endl;
        return 1;
    }
    uiManager.setVisible(true);
    log << "UI ready" << std::endl;

    // 4. MCP
    if (!mcpService.start(8080)) {
        log << "MCP failed" << std::endl;
    }

    // 回调
    csTrainer.setResultCallback([&](const CounterStrafeResult& result) {
        uiManager.setCounterStrafeData(result);
        float score = result.totalShots > 0 ? 
            (static_cast<float>(result.perfectStops) / result.totalShots * 100) : 0;
        uiManager.setScore(score);
    });

    g_running = true;
    log << "Ready! Insert=Toggle End=Exit" << std::endl;

    // 启动热键线程
    std::thread hk(HotkeyThread, &uiManager);

    // 启动训练逻辑线程
    std::thread logicThread([&]() {
        while (g_running) {
            uiManager.setPlayerData(dataCollector.getCurrentData());
            csTrainer.update();
            uiManager.updateLogic();
            std::this_thread::sleep_for(std::chrono::milliseconds(2)); // High frequency
        }
    });

    // 启动渲染线程
    std::thread renderThread([&]() {
        while (g_running) {
            if (uiManager.isRunning()) {
                uiManager.render();
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
            }
        }
    });

    // 主线程：消息循环
    while (g_running && uiManager.isRunning()) {
        uiManager.processMessages();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    g_running = false;
    if (hk.joinable()) hk.join();
    if (logicThread.joinable()) logicThread.join();
    if (renderThread.joinable()) renderThread.join();

    // 清理
    log << "Shutting down..." << std::endl;
    mcpService.stop();
    dataCollector.stop();
    gsiServer.stop();
    uiManager.shutdown();
    
    return 0;
}

int main() {
    return WinMain(GetModuleHandle(nullptr), nullptr, nullptr, 0);
}