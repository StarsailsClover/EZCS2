// EZCS2 DebugProbe Module - Diagnostic Tool
// Features: Module enumeration, window detection, heartbeat logging

#ifdef _WIN32

#include <windows.h>
#include <psapi.h>
#include <fstream>
#include <string>
#include <thread>
#include <chrono>
#include <mutex>
#include <ctime>
#include <iomanip>
#include <vector>
#include <sstream>
#include <iostream>

#include "../common/Logger.hpp"

#pragma comment(lib, "psapi.lib")

namespace ezcs2 {
namespace debug {

class DebugProbe {
public:
    static DebugProbe& GetInstance() {
        static DebugProbe instance;
        return instance;
    }

    void Start() {
        if (running_) return;
        running_ = true;
        
        LOG_INFO("=== Debug Probe Started ===");
        LOG_INFO("Process ID: " + std::to_string(GetCurrentProcessId()));
        
        EnumerateModules();
        DetectWindows();

        heartbeatThread_ = std::thread(&DebugProbe::HeartbeatLoop, this);
    }

    void Stop() {
        if (!running_) return;
        running_ = false;
        
        if (heartbeatThread_.joinable()) {
            heartbeatThread_.join();
        }
        
        LOG_INFO("=== Debug Probe Stopped ===");
    }

    void Log(const std::string& message) {
        LOG_INFO("[Probe] " + message);
    }

private:
    DebugProbe() : running_(false) {}
    ~DebugProbe() { Stop(); }

    void EnumerateModules() {
        LOG_INFO("--- Enumerating Loaded Modules ---");
        
        HMODULE hMods[1024];
        DWORD cbNeeded;
        
        HANDLE hProcess = GetCurrentProcess();
        
        if (EnumProcessModules(hProcess, hMods, sizeof(hMods), &cbNeeded)) {
            int modCount = cbNeeded / sizeof(HMODULE);
            LOG_INFO("Total modules: " + std::to_string(modCount));
            
            for (int i = 0; i < modCount && i < 50; i++) {
                char modName[MAX_PATH];
                if (GetModuleFileNameExA(hProcess, hMods[i], modName, sizeof(modName))) {
                    std::string name = modName;
                    size_t pos = name.find_last_of("\\");
                    if (pos != std::string::npos) {
                        name = name.substr(pos + 1);
                    }
                    
                    // Get module info
                    MODULEINFO modInfo;
                    if (GetModuleInformation(hProcess, hMods[i], &modInfo, sizeof(modInfo))) {
                        std::stringstream ss;
                        ss << "  " << name 
                           << " [Base: 0x" << std::hex << (uintptr_t)modInfo.lpBaseOfDll
                           << ", Size: 0x" << modInfo.SizeOfImage << std::dec << "]";
                        LOG_INFO(ss.str());
                    }
                }
            }
        }
        
        CloseHandle(hProcess);
    }

    void DetectWindows() {
        LOG_INFO("--- Enumerating Windows ---");
        
        struct EnumData {
            std::vector<std::string> windows;
            int count;
        };
        
        EnumData data;
        data.count = 0;
        
        auto callback = [](HWND hwnd, LPARAM lParam) -> BOOL {
            EnumData* d = reinterpret_cast<EnumData*>(lParam);
            
            char title[256];
            char className[256];
            GetWindowTextA(hwnd, title, sizeof(title));
            GetClassNameA(hwnd, className, sizeof(className));
            
            if (strlen(title) > 0 && IsWindowVisible(hwnd)) {
                std::stringstream ss;
                ss << "  [" << std::dec << d->count << "] " 
                   << "Title: \"" << title << "\""
                   << " Class: \"" << className << "\""
                   << " Handle: 0x" << std::hex << (uintptr_t)hwnd;
                d->windows.push_back(ss.str());
                d->count++;
            }
            return TRUE;
        };
        
        EnumWindows(callback, reinterpret_cast<LPARAM>(&data));
        
        LOG_INFO("Found " + std::to_string(data.count) + " visible windows");
        for (const auto& win : data.windows) {
            LOG_INFO(win);
        }
    }

    void HeartbeatLoop() {
        int beatCount = 0;
        while (running_) {
            std::this_thread::sleep_for(std::chrono::seconds(5));
            if (!running_) break;
            
            beatCount++;
            LOG_INFO("Heartbeat [" + std::to_string(beatCount) + "] - Process alive");
            
            // Check if CS2 window exists
            HWND cs2Hwnd = FindWindowA("SDL_app", "Counter-Strike 2");
            if (!cs2Hwnd) {
                cs2Hwnd = FindWindowA(NULL, "Counter-Strike 2");
            }
            
            if (cs2Hwnd) {
                LOG_INFO("CS2 window detected: 0x" + std::to_string(reinterpret_cast<uintptr_t>(cs2Hwnd)));
            }
        }
    }

    bool running_;
    std::thread heartbeatThread_;
};

} // namespace debug
} // namespace ezcs2

using namespace ezcs2::debug;

// Export functions for external control
extern "C" __declspec(dllexport) void StartDebugProbe() {
    DebugProbe::GetInstance().Start();
}

extern "C" __declspec(dllexport) void StopDebugProbe() {
    DebugProbe::GetInstance().Stop();
}

extern "C" __declspec(dllexport) void SetProbeLogDirectory(const char* logDir) {
    if (logDir) {
        LOG_INIT("DebugProbe", std::string(logDir));
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        
        // Initialize logger with default path
        LOG_INIT("DebugProbe", "");
        LOG_INFO("DebugProbe DLL attached to process");
        LOG_INFO("Process ID: " + std::to_string(GetCurrentProcessId()));
        
        // Start automatically
        DebugProbe::GetInstance().Start();
    } else if (ul_reason_for_call == DLL_PROCESS_DETACH) {
        LOG_INFO("DebugProbe DLL detached from process");
        DebugProbe::GetInstance().Stop();
        LOG_SHUTDOWN();
    }
    return TRUE;
}

#endif // _WIN32
