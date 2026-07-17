// EZCS2_DLL_C - 完整行为记录版
// 功能：Hook关键行为，记录数据，游戏关闭后自动输出分析日志

#include <Windows.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>
#include <map>
#include <queue>
#include <thread>
#include <chrono>
#include <atomic>
#include <mutex>
#include <algorithm>

// MinHook
#include <MinHook.h>
#pragma comment(lib, "MinHook.lib")

namespace ezcs2 {

// ============================================
// 特征码扫描器
// ============================================
class PatternScanner {
public:
    static uintptr_t Find(uintptr_t start, size_t size, const char* pattern, const char* mask) {
        size_t patternLen = strlen(mask);
        for (size_t i = 0; i < size - patternLen; i++) {
            bool found = true;
            for (size_t j = 0; j < patternLen; j++) {
                if (mask[j] == 'x' && pattern[j] != *(char*)(start + i + j)) {
                    found = false;
                    break;
                }
            }
            if (found) return start + i;
        }
        return 0;
    }
    
    static uintptr_t FindInModule(const char* moduleName, const char* pattern, const char* mask) {
        HMODULE hMod = GetModuleHandleA(moduleName);
        if (!hMod) return 0;
        
        MODULEINFO modInfo;
        GetModuleInformation(GetCurrentProcess(), hMod, &modInfo, sizeof(modInfo));
        
        return Find((uintptr_t)hMod, modInfo.SizeOfImage, pattern, mask);
    }
};

// ============================================
// 数据记录器
// ============================================
struct GameEvent {
    uint64_t timestamp;
    std::string type;
    std::string data;
    std::map<std::string, std::string> fields;
};

class DataRecorder {
public:
    std::vector<GameEvent> events;
    std::mutex mutex;
    std::atomic<uint64_t> totalEvents{0};
    
    void Record(const std::string& type, const std::string& data) {
        std::lock_guard<std::mutex> lock(mutex);
        GameEvent evt;
        evt.timestamp = GetTickCount64();
        evt.type = type;
        evt.data = data;
        events.push_back(evt);
        totalEvents++;
        
        // 限制内存使用，保留最近10000条
        if (events.size() > 10000) {
            events.erase(events.begin(), events.begin() + 1000);
        }
    }
    
    void RecordWithFields(const std::string& type, const std::map<std::string, std::string>& fields) {
        std::lock_guard<std::mutex> lock(mutex);
        GameEvent evt;
        evt.timestamp = GetTickCount64();
        evt.type = type;
        evt.fields = fields;
        
        // 构建data字符串
        std::stringstream ss;
        for (const auto& [key, val] : fields) {
            ss << key << "=" << val << ";";
        }
        evt.data = ss.str();
        
        events.push_back(evt);
        totalEvents++;
        
        if (events.size() > 10000) {
            events.erase(events.begin(), events.begin() + 1000);
        }
    }
    
    void ExportToFile(const std::string& filename) {
        std::lock_guard<std::mutex> lock(mutex);
        std::ofstream file(filename, std::ios::app);
        if (!file.is_open()) return;
        
        for (const auto& evt : events) {
            file << "[" << evt.timestamp << "] " << evt.type << ": ";
            if (!evt.fields.empty()) {
                file << "{ ";
                for (const auto& [key, val] : evt.fields) {
                    file << "\"" << key << "\":\"" << val << "\" ";
                }
                file << "}";
            } else {
                file << evt.data;
            }
            file << std::endl;
        }
        
        file << "\n=== Total Events: " << events.size() << " ===\n" << std::endl;
    }
    
    void GenerateReport(const std::string& filename) {
        std::lock_guard<std::mutex> lock(mutex);
        std::ofstream file(filename);
        if (!file.is_open()) return;
        
        // 统计
        std::map<std::string, int> eventCounts;
        std::map<std::string, std::vector<uint64_t>> timestamps;
        
        for (const auto& evt : events) {
            eventCounts[evt.type]++;
            timestamps[evt.type].push_back(evt.timestamp);
        }
        
        // 输出报告
        file << "========================================" << std::endl;
        file << "EZCS2 Game Behavior Analysis Report" << std::endl;
        file << "Generated: " << GetTimestamp() << std::endl;
        file << "Total Events: " << events.size() << std::endl;
        file << "========================================" << std::endl << std::endl;
        
        file << "Event Statistics:" << std::endl;
        for (const auto& [type, count] : eventCounts) {
            file << "  " << type << ": " << count << std::endl;
        }
        file << std::endl;
        
        // 详细事件
        file << "Detailed Events:" << std::endl;
        for (const auto& evt : events) {
            file << "[" << evt.timestamp << "] " << evt.type << ": " << evt.data << std::endl;
        }
        
        file.close();
    }
    
    std::string GetTimestamp() {
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        struct tm timeinfo;
        localtime_s(&timeinfo, &time);
        char buf[256];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
        return buf;
    }
};

// 全局记录器
DataRecorder g_Recorder;

// ============================================
// Hook实现
// ============================================

// 1. ConMsg Hook - 控制台输出
using ConMsgFn = void(*)(const char* fmt, ...);
ConMsgFn oConMsg = nullptr;

void hkConMsg(const char* fmt, ...) {
    char buf[2048];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    
    // 记录
    std::string msg(buf);
    g_Recorder.Record("ConsoleOutput", msg);
    
    // 分析关键事件
    if (msg.find("killed") != std::string::npos) {
        g_Recorder.RecordWithFields("KillDetected", {
            {"raw", msg}
        });
    }
    if (msg.find("damage") != std::string::npos) {
        g_Recorder.RecordWithFields("DamageDetected", {
            {"raw", msg}
        });
    }
    
    // 调用原函数
    if (oConMsg) {
        va_start(args, fmt);
        oConMsg(fmt, args);
        va_end(args);
    }
}

// 2. 输入Hook - 鼠标移动
using MouseMoveFn = void(*)(int x, int y);
MouseMoveFn oMouseMove = nullptr;
int g_LastMouseX = 0, g_LastMouseY = 0;
uint64_t g_LastMouseTime = 0;

void hkMouseMove(int x, int y) {
    uint64_t now = GetTickCount64();
    if (now - g_LastMouseTime > 100) { // 100ms采样
        int dx = x - g_LastMouseX;
        int dy = y - g_LastMouseY;
        float speed = std::sqrt(dx*dx + dy*dy);
        
        g_Recorder.RecordWithFields("MouseMove", {
            {"x", std::to_string(x)},
            {"y", std::to_string(y)},
            {"dx", std::to_string(dx)},
            {"dy", std::to_string(dy)},
            {"speed", std::to_string(speed)}
        });
        
        g_LastMouseX = x;
        g_LastMouseY = y;
        g_LastMouseTime = now;
    }
    
    if (oMouseMove) oMouseMove(x, y);
}

// 3. 武器开火Hook
using WeaponFireFn = void(*)(void* thisPtr, bool primary);
WeaponFireFn oWeaponFire = nullptr;
uint64_t g_LastFireTime = 0;

void hkWeaponFire(void* thisPtr, bool primary) {
    uint64_t now = GetTickCount64();
    float timeSinceLast = (now - g_LastFireTime) / 1000.0f;
    
    g_Recorder.RecordWithFields("WeaponFire", {
        {"primary", primary ? "true" : "false"},
        {"timeSinceLast", std::to_string(timeSinceLast)}
    });
    
    g_LastFireTime = now;
    
    if (oWeaponFire) oWeaponFire(thisPtr, primary);
}

// 4. 玩家移动Hook
using PlayerMoveFn = void(*)(void* thisPtr, float forwardMove, float sideMove);
PlayerMoveFn oPlayerMove = nullptr;

void hkPlayerMove(void* thisPtr, float forwardMove, float sideMove) {
    float speed = std::sqrt(forwardMove*forwardMove + sideMove*sideMove);
    
    g_Recorder.RecordWithFields("PlayerMove", {
        {"forward", std::to_string(forwardMove)},
        {"side", std::to_string(sideMove)},
        {"speed", std::to_string(speed)}
    });
    
    if (oPlayerMove) oPlayerMove(thisPtr, forwardMove, sideMove);
}

// ============================================
// Hook管理器
// ============================================
class HookManager {
public:
    bool Initialize() {
        if (MH_Initialize() != MH_OK) {
            return false;
        }
        
        // Hook ConMsg
        uintptr_t conMsgAddr = PatternScanner::FindInModule("tier0.dll", 
            "\x48\x89\x5C\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xEC\x20",
            "xxxxxxxxxxxxxxx");
        
        if (conMsgAddr) {
            MH_CreateHook((LPVOID)conMsgAddr, (LPVOID)hkConMsg, (LPVOID*)&oConMsg);
            MH_EnableHook((LPVOID)conMsgAddr);
        }
        
        // Hook更多函数...
        // 这里添加其他Hook
        
        return true;
    }
    
    void Shutdown() {
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
    }
};

// ============================================
// 游戏状态监控
// ============================================
class GameMonitor {
public:
    std::atomic<bool> running{false};
    std::thread thread;
    
    void Start() {
        running = true;
        thread = std::thread([this]() {
            uint64_t lastGameTick = GetTickCount64();
            
            while (running) {
                // 检测游戏是否仍在运行
                HWND cs2 = FindWindowA("SDL_app", nullptr);
                if (!cs2) {
                    // 游戏窗口关闭
                    OnGameExit();
                    break;
                }
                
                // 每秒记录一次游戏状态
                static uint64_t lastRecord = 0;
                uint64_t now = GetTickCount64();
                if (now - lastRecord > 1000) {
                    g_Recorder.RecordWithFields("GameState", {
                        {"tick", std::to_string(now)},
                        {"events", std::to_string(g_Recorder.totalEvents.load())}
                    });
                    lastRecord = now;
                }
                
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        });
    }
    
    void Stop() {
        running = false;
        if (thread.joinable()) {
            thread.join();
        }
    }
    
    void OnGameExit() {
        // 游戏退出，导出日志
        std::string timestamp = g_Recorder.GetTimestamp();
        std::string rawLog = "ezcs2_raw_" + timestamp + ".log";
        std::string report = "ezcs2_report_" + timestamp + ".txt";
        
        g_Recorder.ExportToFile(rawLog);
        g_Recorder.GenerateReport(report);
        
        // 弹出提示
        MessageBoxA(nullptr, 
            ("Game session recorded!\n\n" +
             "Raw log: " + rawLog + "\n" +
             "Report: " + report + "\n\n" +
             "Total events: " + std::to_string(g_Recorder.events.size())).c_str(),
            "EZCS2 Analysis", MB_OK);
    }
};

} // namespace ezcs2

// ============================================
// DLL入口
// ============================================
using namespace ezcs2;

HMODULE g_hModule = nullptr;
HookManager g_HookMgr;
GameMonitor g_Monitor;
std::ofstream g_DebugLog;

void DllLog(const std::string& msg) {
    if (g_DebugLog.is_open()) {
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        struct tm timeinfo;
        localtime_s(&timeinfo, &time);
        char buf[256];
        strftime(buf, sizeof(buf), "%H:%M:%S", &timeinfo);
        g_DebugLog << "[" << buf << "] " << msg << std::endl;
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ulReasonForCall, LPVOID lpReserved) {
    switch (ulReasonForCall) {
    case DLL_PROCESS_ATTACH:
        g_hModule = hModule;
        DisableThreadLibraryCalls(hModule);
        
        // 打开调试日志
        g_DebugLog.open("ezcs2_dll_debug.log");
        DllLog("DLL Attached");
        
        // 初始化Hook
        if (g_HookMgr.Initialize()) {
            DllLog("Hooks initialized");
            
            // 启动监控
            g_Monitor.Start();
            DllLog("Monitor started");
            
            // 初始记录
            g_Recorder.RecordWithFields("SessionStart", {
                {"dll_version", "2.0"},
                {"mode", "analysis"}
            });
            
            DllLog("Recording started - play the game!");
        } else {
            DllLog("Hook initialization failed");
        }
        break;
        
    case DLL_PROCESS_DETACH:
        DllLog("DLL Detaching...");
        g_Monitor.Stop();
        g_HookMgr.Shutdown();
        
        // 强制导出（如果游戏异常退出）
        if (!g_Recorder.events.empty()) {
            std::string emergency = "ezcs2_emergency_" + g_Recorder.GetTimestamp() + ".log";
            g_Recorder.ExportToFile(emergency);
        }
        
        if (g_DebugLog.is_open()) {
            g_DebugLog.close();
        }
        break;
    }
    
    return TRUE;
}

// 导出函数
extern "C" __declspec(dllexport) void EZCS2_GetStatus(char* buffer, int size) {
    std::string status = "Events recorded: " + std::to_string(g_Recorder.totalEvents.load());
    strncpy_s(buffer, size, status.c_str(), size);
}

extern "C" __declspec(dllexport) void EZCS2_ExportLog() {
    std::string filename = "ezcs2_manual_" + g_Recorder.GetTimestamp() + ".log";
    g_Recorder.ExportToFile(filename);
}