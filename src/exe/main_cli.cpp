// EZCS2.exe - 带实时CLI的版本
#include <Windows.h>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <thread>
#include <chrono>
#include <atomic>
#include <fstream>
#include <csignal>
#include <conio.h>

#include "cli_console.hpp"
#include "../common/shared_memory.hpp"
#include "../core/DatabaseManager.hpp"
#include "../mcp/MCPService.hpp"
#include "../web/WebDashboard.hpp"
#include "../gsi/GSIServer.hpp"

using namespace ezcs2;

std::atomic<bool> g_Running{true};
std::unique_ptr<CLIConsole> g_CLI;
std::unique_ptr<SharedMemoryManager> g_SHM;

// 日志重定向到CLI
class CLILogStream : public std::streambuf {
public:
    CLILogStream(CLIConsole* cli) : cli_(cli) {}
    
protected:
    virtual int overflow(int c) override {
        if (c == '\n') {
            if (!buffer_.empty()) {
                cli_->LogInfo(buffer_);
                buffer_.clear();
            }
        } else if (c != EOF) {
            buffer_ += static_cast<char>(c);
        }
        return c;
    }
    
private:
    CLIConsole* cli_;
    std::string buffer_;
};

void SignalHandler(int signal) {
    if (g_CLI) {
        g_CLI->LogWarning("Signal received: " + std::to_string(signal));
    }
    g_Running = false;
}

// MCP回调
std::string GameStateProvider() {
    if (!g_SHM || !g_SHM->GetMemory()) {
        return "{\"error\":\"No DLL connection\"}";
    }
    
    GameData data;
    if (!g_SHM->ReadGameData(data)) {
        return "{\"error\":\"No data\"}";
    }
    
    nlohmann::json j;
    j["connected"] = data.isConnected;
    j["in_game"] = data.isInGame;
    j["health"] = data.health;
    j["ammo"] = data.ammo;
    j["speed"] = data.horizontalSpeed;
    j["score"] = data.csScore;
    j["shots"] = data.totalShots;
    j["perfect"] = data.perfectStops;
    
    return j.dump();
}

void MessageHandler(const std::string& msg) {
    if (g_CLI) {
        g_CLI->Log("[AI] " + msg, "AI");
    }
}

// 命令实现
void CmdHelp(const std::vector<std::string>& args) {
    if (!g_CLI) return;
    g_CLI->ShowHelp();
}

void CmdStatus(const std::vector<std::string>& args) {
    if (!g_CLI) return;
    
    if (!g_SHM) {
        g_CLI->LogError("No shared memory connection");
        return;
    }
    
    GameData data;
    if (g_SHM->ReadGameData(data)) {
        g_CLI->LogInfo("=== Game Status ===");
        g_CLI->LogInfo("Connected: " + std::string(data.isConnected ? "Yes" : "No"));
        g_CLI->LogInfo("Health: " + std::to_string(data.health));
        g_CLI->LogInfo("Speed: " + std::to_string(data.horizontalSpeed));
        g_CLI->LogInfo("Score: " + std::to_string(data.csScore));
        g_CLI->LogInfo("Shots: " + std::to_string(data.totalShots));
    } else {
        g_CLI->LogWarning("No data from DLL");
    }
}

void CmdConfig(const std::vector<std::string>& args) {
    if (!g_CLI || !g_SHM) return;
    
    if (args.size() < 2) {
        g_CLI->LogInfo("Usage: config <show|set> [key] [value]");
        return;
    }
    
    if (args[1] == "show") {
        ConfigData config;
        // 读取当前配置
        g_CLI->LogInfo("Current Config:");
        g_CLI->LogInfo("  showMenu: true");
        g_CLI->LogInfo("  enableTraining: true");
        g_CLI->LogInfo("  enableAI: true");
    }
}

void CmdInject(const std::vector<std::string>& args) {
    if (!g_CLI) return;
    g_CLI->LogInfo("Please use your external injector to inject EZCS2.dll");
    g_CLI->LogInfo("DLL Path: EZCS2.dll");
    g_CLI->LogInfo("Target: cs2.exe");
}

void CmdTest(const std::vector<std::string>& args) {
    if (!g_CLI) return;
    g_CLI->LogInfo("Running self-test...");
    
    // 测试共享内存
    if (g_SHM && g_SHM->GetMemory()) {
        g_CLI->LogSuccess("Shared memory: OK");
    } else {
        g_CLI->LogWarning("Shared memory: Waiting for DLL");
    }
    
    g_CLI->LogSuccess("Test complete");
}

void CmdClear(const std::vector<std::string>& args) {
    if (!g_CLI) return;
    g_CLI->Clear();
}

void CmdExit(const std::vector<std::string>& args) {
    if (!g_CLI) return;
    g_CLI->LogInfo("Shutting down...");
    g_Running = false;
}

int main() {
    // 设置控制台
    SetConsoleTitleA("EZCS2 - Real-time CLI");
    SetConsoleOutputCP(CP_UTF8);
    
    // 创建CLI
    g_CLI = std::make_unique<CLIConsole>();
    if (!g_CLI->Initialize()) {
        std::cerr << "Failed to initialize CLI" << std::endl;
        return 1;
    }
    
    // 设置信号处理
    signal(SIGINT, SignalHandler);
    
    // 显示启动画面
    g_CLI->Clear();
    g_CLI->LogSuccess("========================================");
    g_CLI->LogSuccess("  EZCS2 Real-time Training System");
    g_CLI->LogSuccess("  Version 2.0 - DLL + EXE Architecture");
    g_CLI->LogSuccess("========================================");
    g_CLI->LogInfo("");
    g_CLI->LogInfo("Starting services...");
    
    // 初始化共享内存
    g_SHM = std::make_unique<SharedMemoryManager>();
    
    // 尝试打开（如果DLL已运行）或创建（等待DLL）
    if (!g_SHM->Open()) {
        g_CLI->LogInfo("Creating shared memory (waiting for DLL)...");
        if (!g_SHM->Create()) {
            g_CLI->LogError("Failed to create shared memory");
        }
    }
    
    // 初始化服务
    MCPService mcpService;
    WebDashboard webDashboard;
    DatabaseManager dbManager;
    
    // 启动MCP
    if (mcpService.start(8080)) {
        mcpService.setGameStateProvider(GameStateProvider);
        mcpService.setMessageHandler(MessageHandler);
        g_CLI->LogSuccess("MCP Service: http://localhost:8080");
    } else {
        g_CLI->LogError("MCP failed to start");
    }
    
    // 启动Dashboard
    if (webDashboard.start(8081)) {
        g_CLI->LogSuccess("Dashboard: http://localhost:8081");
    }
    
    // 初始化数据库
    if (dbManager.initialize("ezcs2_data.db")) {
        g_CLI->LogSuccess("Database: ezcs2_data.db");
    }
    
    // 注册命令
    g_CLI->RegisterCommand("help", "Show this help message", CmdHelp);
    g_CLI->RegisterCommand("status", "Show current game status", CmdStatus);
    g_CLI->RegisterCommand("config", "View or modify configuration", CmdConfig);
    g_CLI->RegisterCommand("inject", "Show injection instructions", CmdInject);
    g_CLI->RegisterCommand("test", "Run self-test", CmdTest);
    g_CLI->RegisterCommand("clear", "Clear screen", CmdClear);
    g_CLI->RegisterCommand("exit", "Exit EZCS2", CmdExit);
    
    // 启动数据更新线程
    std::thread dataThread([&]() {
        while (g_Running) {
            // 从共享内存读取数据
            if (g_SHM) {
                GameData data;
                if (g_SHM->ReadGameData(data)) {
                    // 更新CLI显示
                    // g_CLI->ShowDataPanel(data);
                    
                    // 检查AI建议
                    static int lastShots = 0;
                    if (data.totalShots != lastShots) {
                        lastShots = data.totalShots;
                        
                        // 简单AI逻辑
                        if (data.movingShots > data.perfectStops && data.totalShots > 10) {
                            g_CLI->LogWarning("[AI] 你移动射击太多了！先急停再开枪。");
                        }
                    }
                }
            }
            
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });
    
    // 显示准备就绪信息
    g_CLI->LogInfo("");
    g_CLI->LogSuccess("Ready!");
    g_CLI->LogInfo("");
    g_CLI->LogInfo("Commands:");
    g_CLI->LogInfo("  help    - Show commands");
    g_CLI->LogInfo("  status  - Show game status");
    g_CLI->LogInfo("  inject  - Show injection guide");
    g_CLI->LogInfo("  test    - Run self-test");
    g_CLI->LogInfo("  exit    - Exit");
    g_CLI->LogInfo("");
    g_CLI->LogInfo("Waiting for DLL connection...");
    g_CLI->LogInfo("Please inject EZCS2.dll into CS2");
    g_CLI->LogInfo("");
    
    // 运行CLI主循环
    g_CLI->Run();
    
    // 清理
    g_Running = false;
    if (dataThread.joinable()) {
        dataThread.join();
    }
    
    g_CLI->LogInfo("Shutting down...");
    webDashboard.stop();
    mcpService.stop();
    dbManager.shutdown();
    g_SHM->Close();
    g_CLI->Shutdown();
    
    return 0;
}