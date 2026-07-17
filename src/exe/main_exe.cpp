// EZCS2.exe - 外部进程版本
// 负责: MCP服务, HTTP Dashboard, SQLite存储, 控制台UI
// 通过共享内存与DLL通信

#include <Windows.h>
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include <fstream>
#include <csignal>

#include "../common/shared_memory.hpp"
#include "../core/DatabaseManager.hpp"
#include "../mcp/MCPService.hpp"
#include "../web/WebDashboard.hpp"
#include "../gsi/GSIServer.hpp"

using namespace ezcs2;

std::atomic<bool> g_Running{true};
std::ofstream g_Log;

void Log(const std::string& msg) {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    struct tm timeinfo;
    localtime_s(&timeinfo, &time);
    
    char buf[256];
    strftime(buf, sizeof(buf), "%H:%M:%S", &timeinfo);
    
    std::string line = "[" + std::string(buf) + "] " + msg;
    std::cout << line << std::endl;
    
    if (g_Log.is_open()) {
        g_Log << line << std::endl;
    }
}

void SignalHandler(int signal) {
    Log("Signal received: " + std::to_string(signal));
    g_Running = false;
}

// MCP回调 - 提供游戏状态
std::string GameStateProvider() {
    // 从共享内存读取数据
    static SharedMemoryManager shm;
    static bool opened = false;
    
    if (!opened) {
        opened = shm.Open();
    }
    
    if (!opened) {
        return "{\"error\":\"Shared memory not available\"}";
    }
    
    GameData data;
    if (!shm.ReadGameData(data)) {
        return "{\"error\":\"No data\"}";
    }
    
    // 构建JSON
    nlohmann::json j;
    j["connected"] = data.isConnected;
    j["in_game"] = data.isInGame;
    j["health"] = data.health;
    j["ammo"] = data.ammo;
    j["speed"] = data.horizontalSpeed;
    j["score"] = data.csScore;
    j["total_shots"] = data.totalShots;
    j["perfect_stops"] = data.perfectStops;
    j["kills"] = data.roundKills;
    j["deaths"] = data.roundDeaths;
    
    return j.dump();
}

// MCP回调 - 接收消息
void MessageHandler(const std::string& msg) {
    Log("[AI Message] " + msg);
}

int main() {
    // 设置控制台
    SetConsoleTitleA("EZCS2 - External Process");
    SetConsoleOutputCP(CP_UTF8);
    
    // 打开日志
    g_Log.open("ezcs2_exe.log");
    
    Log("========================================");
    Log("  EZCS2 External Process v1.0");
    Log("  Architecture: DLL + EXE");
    Log("========================================");
    
    // 信号处理
    signal(SIGINT, SignalHandler);
    
    // 组件初始化
    SharedMemoryManager shm;
    MCPService mcpService;
    WebDashboard webDashboard;
    GSIServer gsiServer;
    DatabaseManager dbManager;
    
    // 等待DLL连接 (通过共享内存)
    Log("Waiting for DLL connection...");
    bool dllConnected = false;
    for (int i = 0; i < 60 && g_Running; i++) {
        if (shm.Open()) {
            dllConnected = true;
            Log("DLL connected!");
            break;
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    
    if (!dllConnected) {
        Log("Warning: DLL not connected, running in standalone mode");
    }
    
    // 启动GSI (如果DLL未连接)
    if (!dllConnected) {
        if (gsiServer.start(3000)) {
            Log("GSI Server: http://localhost:3000");
        }
    }
    
    // 启动MCP
    if (mcpService.start(8080)) {
        mcpService.setGameStateProvider(GameStateProvider);
        mcpService.setMessageHandler(MessageHandler);
        Log("MCP Service: http://localhost:8080");
    } else {
        Log("MCP failed to start");
    }
    
    // 启动Web Dashboard
    if (webDashboard.start(8081)) {
        Log("Dashboard: http://localhost:8081");
    }
    
    // 初始化数据库
    if (dbManager.initialize("ezcs2_data.db")) {
        Log("Database initialized");
    }
    
    // 主循环
    Log("");
    Log("Ready! Press Ctrl+C to exit");
    Log("Commands:");
    Log("  - View Dashboard: http://localhost:8081");
    Log("  - MCP API: http://localhost:8080");
    if (dllConnected) {
        Log("  - DLL is connected");
    } else {
        Log("  - GSI: http://localhost:3000 (DLL not connected)");
    }
    Log("");
    
    // 默认配置
    ConfigData config;
    config.showMenu = true;
    config.enableTraining = true;
    config.enableAI = true;
    config.keyToggleMenu = VK_INSERT;
    config.keyExit = VK_END;
    
    if (dllConnected) {
        shm.WriteConfig(config);
    }
    
    int sessionId = -1;
    if (dbManager.isInitialized()) {
        sessionId = dbManager.startSession();
        Log("Started session: " + std::to_string(sessionId));
    }
    
    // 主循环
    while (g_Running) {
        // 从DLL读取游戏数据
        if (dllConnected) {
            GameData gameData;
            if (shm.ReadGameData(gameData)) {
                // 存储到数据库
                if (sessionId >= 0 && gameData.totalShots > 0) {
                    // 这里可以存储射击数据
                }
                
                // 检查是否需要发送AI建议
                static int shotCount = 0;
                if (gameData.totalShots != shotCount) {
                    shotCount = gameData.totalShots;
                    
                    // 简单的AI逻辑
                    if (gameData.movingShots > gameData.perfectStops) {
                        AIAdvice advice;
                        advice.hasNewAdvice = true;
                        strncpy_s(advice.message, "你移动射击太多了！先急停再开枪。", sizeof(advice.message));
                        advice.duration = 5.0f;
                        advice.urgency = 2; // warning
                        shm.WriteAIAdvice(advice);
                    }
                }
            }
        }
        
        // 检查控制台输入
        if (_kbhit()) {
            int ch = _getch();
            if (ch == 'q' || ch == 'Q') {
                g_Running = false;
            }
        }
        
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    // 清理
    Log("Shutting down...");
    
    if (sessionId >= 0) {
        TrainingSession stats;
        // 填充统计数据...
        dbManager.endSession(sessionId, stats);
    }
    
    webDashboard.stop();
    mcpService.stop();
    gsiServer.stop();
    dbManager.shutdown();
    shm.Close();
    
    Log("EZCS2.exe terminated");
    
    if (g_Log.is_open()) {
        g_Log.close();
    }
    
    return 0;
}