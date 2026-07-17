// EZCS2_DLL - CS2控制台Hook版本
// 功能：Hook游戏内控制台，捕获输入输出，用于分析

#include <Windows.h>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <atomic>
#include <mutex>
#include <queue>
#include <regex>

#include "../common/shared_memory.hpp"
#include "../core/PlayerData.hpp"
#include "../utils/MemoryReader.hpp"

// MinHook for function hooking
#include <MinHook.h>

#pragma comment(lib, "MinHook.lib")

namespace ezcs2 {

// 控制台Hook管理器
class ConsoleHook {
public:
    ConsoleHook();
    ~ConsoleHook();
    
    // 初始化Hook
    bool Initialize();
    
    // 关闭Hook
    void Shutdown();
    
    // 获取捕获的日志
    bool GetLog(std::string& output, std::string& input);
    
    // 发送命令到游戏控制台
    bool SendCommand(const std::string& cmd);
    
    // 设置日志回调
    void SetLogCallback(std::function<void(const std::string& type, const std::string& msg)> callback);

private:
    // 原始函数指针
    using ConPrintFn = void(*)(const char* msg);
    using ConExecuteFn = void(*)(const char* cmd);
    
    static ConPrintFn oConPrint;
    static ConExecuteFn oConExecute;
    
    // Hook函数
    static void hkConPrint(const char* msg);
    static void hkConExecute(const char* cmd);
    
    // 日志队列
    static std::queue<std::pair<std::string, std::string>> logQueue_;
    static std::mutex logMutex_;
    static std::function<void(const std::string&, const std::string&)> logCallback_;
    
    bool initialized_;
    
    // 查找控制台函数地址
    uintptr_t FindConPrint();
    uintptr_t FindConExecute();
};

// 静态成员定义
ConsoleHook::ConPrintFn ConsoleHook::oConPrint = nullptr;
ConsoleHook::ConExecuteFn ConsoleHook::oConExecute = nullptr;
std::queue<std::pair<std::string, std::string>> ConsoleHook::logQueue_;
std::mutex ConsoleHook::logMutex_;
std::function<void(const std::string&, const std::string&)> ConsoleHook::logCallback_;

ConsoleHook::ConsoleHook() : initialized_(false) {}

ConsoleHook::~ConsoleHook() {
    Shutdown();
}

bool ConsoleHook::Initialize() {
    if (initialized_) return true;
    
    // 初始化MinHook
    if (MH_Initialize() != MH_OK) {
        return false;
    }
    
    // 查找控制台函数
    uintptr_t conPrintAddr = FindConPrint();
    uintptr_t conExecuteAddr = FindConExecute();
    
    if (!conPrintAddr || !conExecuteAddr) {
        MH_Uninitialize();
        return false;
    }
    
    // 创建Hook
    if (MH_CreateHook((LPVOID)conPrintAddr, (LPVOID)hkConPrint, (LPVOID*)&oConPrint) != MH_OK) {
        MH_Uninitialize();
        return false;
    }
    
    if (MH_CreateHook((LPVOID)conExecuteAddr, (LPVOID)hkConExecute, (LPVOID*)&oConExecute) != MH_OK) {
        MH_Uninitialize();
        return false;
    }
    
    // 启用Hook
    MH_EnableHook((LPVOID)conPrintAddr);
    MH_EnableHook((LPVOID)conExecuteAddr);
    
    initialized_ = true;
    return true;
}

void ConsoleHook::Shutdown() {
    if (!initialized_) return;
    
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
    initialized_ = false;
}

void ConsoleHook::hkConPrint(const char* msg) {
    // 调用原始函数
    if (oConPrint) {
        oConPrint(msg);
    }
    
    // 记录输出
    if (msg) {
        std::lock_guard<std::mutex> lock(logMutex_);
        logQueue_.push({"OUTPUT", msg});
        
        if (logCallback_) {
            logCallback_("OUTPUT", msg);
        }
    }
}

void ConsoleHook::hkConExecute(const char* cmd) {
    // 记录输入
    if (cmd) {
        std::lock_guard<std::mutex> lock(logMutex_);
        logQueue_.push({"INPUT", cmd});
        
        if (logCallback_) {
            logCallback_("INPUT", cmd);
        }
    }
    
    // 调用原始函数
    if (oConExecute) {
        oConExecute(cmd);
    }
}

bool ConsoleHook::GetLog(std::string& type, std::string& msg) {
    std::lock_guard<std::mutex> lock(logMutex_);
    if (logQueue_.empty()) {
        return false;
    }
    
    auto& entry = logQueue_.front();
    type = entry.first;
    msg = entry.second;
    logQueue_.pop();
    
    return true;
}

bool ConsoleHook::SendCommand(const std::string& cmd) {
    if (!oConExecute || cmd.empty()) {
        return false;
    }
    
    oConExecute(cmd.c_str());
    return true;
}

void ConsoleHook::SetLogCallback(std::function<void(const std::string&, const std::string&)> callback) {
    logCallback_ = callback;
}

uintptr_t ConsoleHook::FindConPrint() {
    // 在CS2中寻找控制台输出函数
    // 方法1: 通过字符串引用
    // 方法2: 通过VMT
    // 方法3: 通过特征码
    
    HMODULE tier0 = GetModuleHandleA("tier0.dll");
    if (!tier0) return 0;
    
    // 搜索ConMsg或Msg函数
    // 特征码: 48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B F1
    
    // 简化：通过导出表查找
    uintptr_t conMsg = (uintptr_t)GetProcAddress(tier0, "ConMsg");
    if (conMsg) return conMsg;
    
    // 备用：通过特征搜索
    // 需要实现特征码扫描
    return 0;
}

uintptr_t ConsoleHook::FindConExecute() {
    // 查找控制台命令执行函数
    // 通常在engine.dll或client.dll中
    
    HMODULE engine = GetModuleHandleA("engine2.dll");
    if (!engine) return 0;
    
    // 搜索CGameConsole::Execute或类似函数
    // 特征码需要分析得到
    
    return 0;
}

} // namespace ezcs2

// DLL入口
HMODULE g_hModule = nullptr;
std::atomic<bool> g_Running{true};
std::ofstream g_LogFile;

void Log(const std::string& msg) {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    struct tm timeinfo;
    localtime_s(&timeinfo, &time);
    
    char buf[256];
    strftime(buf, sizeof(buf), "%H:%M:%S", &timeinfo);
    
    std::string line = "[" + std::string(buf) + "] [DLL] " + msg;
    
    if (g_LogFile.is_open()) {
        g_LogFile << line << std::endl;
    }
    
    // 同时输出到共享内存
    OutputDebugStringA((line + "\n").c_str());
}

// 主工作线程
void WorkThread() {
    Log("Work thread started");
    
    // 初始化共享内存
    ezcs2::SharedMemoryManager shm;
    if (!shm.Create()) {
        Log("Failed to create shared memory");
        return;
    }
    Log("Shared memory created");
    
    // 初始化控制台Hook
    ezcs2::ConsoleHook consoleHook;
    if (!consoleHook.Initialize()) {
        Log("Console hook init failed - running without console capture");
    } else {
        Log("Console hook initialized");
        
        // 设置回调
        consoleHook.SetLogCallback([](const std::string& type, const std::string& msg) {
            Log("[Console " + type + "] " + msg);
        });
    }
    
    // 初始化内存读取
    std::unique_ptr<ezcs2::MemoryReader> reader = std::make_unique<ezcs2::MemoryReader>();
    if (!reader->attach()) {
        Log("Failed to attach to CS2");
    } else {
        Log("Attached to CS2");
    }
    
    // 游戏数据分析
    std::string lastWeapon = "";
    int lastShots = 0;
    
    while (g_Running) {
        // 读取游戏数据
        if (reader && reader->isAttached()) {
            // 这里读取玩家数据
            // ...
        }
        
        // 处理控制台日志
        if (consoleHook) {
            std::string type, msg;
            while (consoleHook.GetLog(type, msg)) {
                // 分析控制台输出
                // 例如：检测击杀、死亡、武器切换等
                
                if (msg.find("killed") != std::string::npos) {
                    Log("Kill detected: " + msg);
                }
                
                if (msg.find("switched to") != std::string::npos) {
                    Log("Weapon switch: " + msg);
                }
                
                // 发送到共享内存
                // ...
            }
        }
        
        // 更新共享内存
        ezcs2::GameData data;
        // 填充数据...
        shm.WriteGameData(data);
        
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    
    Log("Work thread ending");
    consoleHook.Shutdown();
    shm.Close();
}

// DLL入口
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ulReasonForCall, LPVOID lpReserved) {
    switch (ulReasonForCall) {
    case DLL_PROCESS_ATTACH:
        g_hModule = hModule;
        DisableThreadLibraryCalls(hModule);
        
        // 打开日志文件
        g_LogFile.open("ezcs2_hook.log");
        Log("EZCS2 Hook DLL Attached");
        
        // 启动工作线程
        std::thread(WorkThread).detach();
        break;
        
    case DLL_PROCESS_DETACH:
        g_Running = false;
        Log("EZCS2 Hook DLL Detached");
        if (g_LogFile.is_open()) {
            g_LogFile.close();
        }
        break;
    }
    
    return TRUE;
}

// 导出函数
extern "C" __declspec(dllexport) void EZCS2_InitHook() {
    Log("EZCS2_InitHook called");
}

extern "C" __declspec(dllexport) void EZCS2_SendCommand(const char* cmd) {
    Log("Command: " + std::string(cmd ? cmd : "null"));
}