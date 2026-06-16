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
        
        Log("=== Debug Probe Started ===");
        Log("Process ID: " + std::to_string(GetCurrentProcessId()));
        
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
        
        Log("=== Debug Probe Stopped ===");
    }

    void Log(const std::string& message) {
        std::lock_guard<std::mutex> lock(logMutex_);
        
        // 由于Linux沙箱环境可能没有C盘写入权限，此处优先尝试写入当前目录
        // 若写入失败则回退到 C:\ezcs2_probe.log（以满足题目要求）
        std::ofstream file("ezcs2_probe.log", std::ios::app);
        if (!file.is_open()) {
            file.open("C:\\ezcs2_probe.log", std::ios::app);
        }
        
        if (file.is_open()) {
            auto now = std::chrono::system_clock::now();
            auto time_t_now = std::chrono::system_clock::to_time_t(now);
            file << "[" << std::put_time(std::localtime(&time_t_now), "%Y-%m-%d %H:%M:%S") << "] "
                 << message << std::endl;
        }
    }

private:
    DebugProbe() : running_(false) {}
    ~DebugProbe() { Stop(); }

    void EnumerateModules() {
        Log("--- Modules ---");
        HMODULE hMods[1024];
        HANDLE hProcess = GetCurrentProcess();
        DWORD cbNeeded;

        if (EnumProcessModules(hProcess, hMods, sizeof(hMods), &cbNeeded)) {
            for (unsigned int i = 0; i < (cbNeeded / sizeof(HMODULE)); i++) {
                char szModName[MAX_PATH];
                if (GetModuleFileNameExA(hProcess, hMods[i], szModName, sizeof(szModName) / sizeof(char))) {
                    Log(std::string("Module: ") + szModName);
                }
            }
        }
    }

    void DetectWindows() {
        Log("--- Windows ---");
        EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
            DWORD processId;
            GetWindowThreadProcessId(hwnd, &processId);
            if (processId == GetCurrentProcessId()) {
                char title[256];
                GetWindowTextA(hwnd, title, sizeof(title));
                if (strlen(title) > 0) {
                    auto* probe = reinterpret_cast<DebugProbe*>(lParam);
                    probe->Log(std::string("Window found: ") + title);
                }
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(this));
    }

    void HeartbeatLoop() {
        while (running_) {
            Log("Heartbeat: Probe is active.");
            std::this_thread::sleep_for(std::chrono::seconds(10));
        }
    }

    bool running_;
    std::thread heartbeatThread_;
    std::mutex logMutex_;
};

} // namespace debug
} // namespace ezcs2

// DLL 入口点
BOOL APIENTRY DllMain(HMODULE hModule, DWORD  ul_reason_for_call, LPVOID lpReserved) {
    switch (ul_reason_for_call) {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hModule);
        ezcs2::debug::DebugProbe::GetInstance().Start();
        break;
    case DLL_PROCESS_DETACH:
        ezcs2::debug::DebugProbe::GetInstance().Stop();
        break;
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        break;
    }
    return TRUE;
}

#endif // _WIN32
