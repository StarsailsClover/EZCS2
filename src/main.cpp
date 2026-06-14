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
#include <mutex>

#include "core/PlayerData.hpp"
#include "utils/MemoryReader.hpp"
#include "gsi/GSIServer.hpp"
#include "training/CounterStrafeTrainer.hpp"
#include "ui/UIManager.hpp"
#include "mcp/MCPService.hpp"

using namespace ezcs2;

// 全局退出标志
std::atomic<bool> g_running{false};
std::atomic<bool> g_toggleRequested{false};

// 热键监听
void HotkeyThread(UIManager* ui) {
    while (g_running) {
        // Insert - 切换UI显示
        if (GetAsyncKeyState(VK_INSERT) & 1) {
            g_toggleRequested = true;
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
    if (!dataCollector.start()) {
        log << "Data collector failed" << std::endl;
        gsiServer.stop();
        return 1;
    }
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
        dataCollector.stop();
        gsiServer.stop();
        return 1;
    }
    uiManager.setVisible(true);
    log << "UI ready" << std::endl;

    // 4. MCP
    if (!mcpService.start(8080)) {
        log << "MCP failed" << std::endl;
    }

    std::mutex trainingMutex;
    CounterStrafeResult latestTrainingResult;
    float latestScore = 0.0f;

    g_running = true;
    log << "Ready! Insert=Toggle End=Exit" << std::endl;

    // 启动热键线程
    std::thread hk(HotkeyThread, &uiManager);
    std::thread trainingThread([&]() {
        while (g_running) {
            CounterStrafeResult result = csTrainer.update();
            float score = result.totalShots > 0 ?
                ((result.perfectStops * 100.0f) +
                 (result.goodStops * 80.0f) +
                 (result.insufficientStops * 50.0f) +
                 (result.movingShots * 20.0f)) / result.totalShots :
                0.0f;
            {
                std::lock_guard<std::mutex> lock(trainingMutex);
                latestTrainingResult = result;
                latestScore = score;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    });

    // 主线程负责消息循环和 UI 渲染，训练更新放到后台线程。
    while (g_running && uiManager.isRunning()) {
        if (g_toggleRequested.exchange(false)) {
            uiManager.toggle();
        }
        uiManager.setPlayerData(dataCollector.getCurrentData());
        {
            std::lock_guard<std::mutex> lock(trainingMutex);
            uiManager.setCounterStrafeData(latestTrainingResult);
            uiManager.setScore(latestScore);
        }
        uiManager.render();
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }

    g_running = false;
    if (hk.joinable()) hk.join();
    if (trainingThread.joinable()) trainingThread.join();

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
