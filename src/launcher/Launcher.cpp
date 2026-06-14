// EZCS2
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "Launcher.hpp"
#include <Windows.h>
#include <shlobj.h>
#include <fstream>
#include <sstream>
#include <iostream>
#include <thread>
#include <chrono>

#pragma comment(lib, "shell32.lib")

namespace ezcs2 {

// GSI配置文件内容
const char* GSI_CONFIG_CONTENT = R"({
    "uri" "http://localhost:3000",
    "timeout" "5.0",
    "buffer" "0.1",
    "throttle" "0.5",
    "heartbeat" "30.0",
    "data": {
        "provider" "1",
        "map" "1",
        "round" "1",
        "scene" "1",
        "player_id" "1",
        "player_state" "1",
        "player_weapons" "1",
        "player_match_stats" "1"
    }
})";

class Launcher::Impl {
public:
    std::function<void(const DeployStatus&)> callback;
    DeployStatus currentStatus;
    std::string lastError;
    
    void updateStatus(DeployStatus::Status status, const std::string& msg, int progress = -1) {
        currentStatus.status = status;
        currentStatus.message = msg;
        if (progress >= 0) currentStatus.progress = progress;
        
        std::cout << "[Launcher] " << msg << std::endl;
        
        if (callback) {
            callback(currentStatus);
        }
    }
    
    // 获取Steam安装路径
    std::string getSteamPath() {
        HKEY hKey;
        char path[MAX_PATH];
        DWORD pathLen = MAX_PATH;
        
        // 尝试读取注册�?        if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            if (RegQueryValueExA(hKey, "SteamPath", nullptr, nullptr, (LPBYTE)path, &pathLen) == ERROR_SUCCESS) {
                RegCloseKey(hKey);
                return std::string(path);
            }
            RegCloseKey(hKey);
        }
        
        // 默认路径
        char programFiles[MAX_PATH];
        SHGetFolderPathA(nullptr, CSIDL_PROGRAM_FILESX86, nullptr, 0, programFiles);
        return std::string(programFiles) + "\\Steam";
    }
    
    // 获取CS2路径
    std::string getCS2Path() {
        std::string steamPath = getSteamPath();
        return steamPath + "\\steamapps\\common\\Counter-Strike Global Offensive\\game\\bin\\win64";
    }
    
    // 获取CS2 cfg路径
    std::string getCS2CfgPath() {
        std::string steamPath = getSteamPath();
        return steamPath + "\\steamapps\\common\\Counter-Strike Global Offensive\\game\\csgo\\cfg";
    }
    
    // 获取桌面路径
    std::string getDesktopPath() {
        char path[MAX_PATH];
        SHGetFolderPathA(nullptr, CSIDL_DESKTOP, nullptr, 0, path);
        return std::string(path);
    }
    
    // 检查文件是否存�?    bool fileExists(const std::string& path) {
        DWORD attribs = GetFileAttributesA(path.c_str());
        return (attribs != INVALID_FILE_ATTRIBUTES && !(attribs & FILE_ATTRIBUTE_DIRECTORY));
    }
    
    // 检查目录是否存�?    bool dirExists(const std::string& path) {
        DWORD attribs = GetFileAttributesA(path.c_str());
        return (attribs != INVALID_FILE_ATTRIBUTES && (attribs & FILE_ATTRIBUTE_DIRECTORY));
    }
    
    // 复制文件
    bool copyFile(const std::string& src, const std::string& dst) {
        return CopyFileA(src.c_str(), dst.c_str(), FALSE) != 0;
    }
    
    // 写入文件
    bool writeFile(const std::string& path, const std::string& content) {
        std::ofstream file(path);
        if (!file.is_open()) return false;
        file << content;
        return file.good();
    }
    
    // 检查进程是否运�?    bool isProcessRunning(const std::string& processName) {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) return false;
        
        PROCESSENTRY32 pe;
        pe.dwSize = sizeof(pe);
        
        if (Process32First(snapshot, &pe)) {
            do {
                if (_stricmp(pe.szExeFile, processName.c_str()) == 0) {
                    CloseHandle(snapshot);
                    return true;
                }
            } while (Process32Next(snapshot, &pe));
        }
        
        CloseHandle(snapshot);
        return false;
    }
};

Launcher::Launcher()
    : pImpl(new Impl())
{
    pImpl->currentStatus.status = DeployStatus::Status::PENDING;
    pImpl->currentStatus.progress = 0;
    pImpl->currentStatus.canLaunch = false;
}

Launcher::~Launcher() = default;

bool Launcher::runDeployment() {
    pImpl->updateStatus(DeployStatus::Status::CHECKING, "Starting deployment...", 0);
    
    // 1. 检查环�?    pImpl->updateStatus(DeployStatus::Status::CHECKING, "Checking environment...", 10);
    auto checks = checkEnvironment();
    
    bool allCriticalPassed = true;
    for (const auto& check : checks) {
        if (check.isCritical && !check.passed) {
            allCriticalPassed = false;
            pImpl->lastError = check.name + ": " + check.message;
            pImpl->updateStatus(DeployStatus::Status::ERROR, 
                "Critical check failed: " + check.name, 10);
            return false;
        }
    }
    
    // 2. 部署配置文件
    pImpl->updateStatus(DeployStatus::Status::DEPLOYING, "Deploying config files...", 30);
    if (!deployConfigFiles()) {
        pImpl->updateStatus(DeployStatus::Status::ERROR, 
            "Failed to deploy config files", 30);
        return false;
    }
    
    // 3. 检查CS2
    pImpl->updateStatus(DeployStatus::Status::CHECKING, "Checking CS2...", 50);
    if (!isCS2Installed()) {
        pImpl->lastError = "CS2 not found. Please install CS2 via Steam.";
        pImpl->updateStatus(DeployStatus::Status::ERROR, pImpl->lastError, 50);
        return false;
    }
    
    // 4. 启动CS2
    pImpl->updateStatus(DeployStatus::Status::DEPLOYING, "Launching CS2...", 70);
    if (!isProcessRunning("cs2.exe")) {
        if (!launchCS2ViaSteam()) {
            pImpl->updateStatus(DeployStatus::Status::ERROR, 
                "Failed to launch CS2", 70);
            return false;
        }
        
        // 等待CS2启动
        pImpl->updateStatus(DeployStatus::Status::DEPLOYING, 
            "Waiting for CS2 to start...", 80);
        if (!waitForCS2(60000)) {
            pImpl->lastError = "CS2 failed to start within timeout.";
            pImpl->updateStatus(DeployStatus::Status::ERROR, pImpl->lastError, 80);
            return false;
        }
    }
    
    // 5. 创建快捷方式
    pImpl->updateStatus(DeployStatus::Status::DEPLOYING, "Creating shortcuts...", 90);
    createDesktopShortcut();
    
    // 完成
    pImpl->currentStatus.canLaunch = true;
    pImpl->updateStatus(DeployStatus::Status::READY, 
        "Deployment complete! Ready to launch.", 100);
    
    return true;
}

std::vector<CheckResult> Launcher::checkEnvironment() {
    std::vector<CheckResult> results;
    
    // 检�?: 管理员权�?    {
        CheckResult check;
        check.name = "Administrator Privileges";
        check.isCritical = true;
        BOOL isAdmin = FALSE;
        PSID administratorsGroup = nullptr;
        SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
        
        if (AllocateAndInitializeSid(&ntAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &administratorsGroup)) {
            CheckTokenMembership(nullptr, administratorsGroup, &isAdmin);
            FreeSid(administratorsGroup);
        }
        
        check.passed = isAdmin;
        check.message = isAdmin ? "Running as administrator" : 
            "Not running as administrator. Some features may not work.";
        results.push_back(check);
    }
    
    // 检�?: EZCS2可执行文�?    {
        CheckResult check;
        check.name = "EZCS2 Executable";
        check.isCritical = true;
        check.passed = pImpl->fileExists("EZCS2.exe") || pImpl->fileExists("EZCS2d.exe");
        check.message = check.passed ? "EZCS2 executable found" : 
            "EZCS2.exe not found in current directory";
        results.push_back(check);
    }
    
    // 检�?: 配置文件
    {
        CheckResult check;
        check.name = "Config Files";
        check.isCritical = false;
        check.passed = pImpl->dirExists("config");
        check.message = check.passed ? "Config directory exists" : 
            "Config directory not found";
        results.push_back(check);
    }
    
    // 检�?: 依赖�?    {
        CheckResult check;
        check.name = "Dependencies";
        check.isCritical = false;
        check.passed = true;  // 简化检�?        check.message = "Dependencies check skipped (runtime validated)";
        results.push_back(check);
    }
    
    // 检�?: Steam
    {
        CheckResult check;
        check.name = "Steam Installation";
        check.isCritical = true;
        std::string steamPath = pImpl->getSteamPath();
        check.passed = pImpl->dirExists(steamPath);
        check.message = check.passed ? "Steam found at: " + steamPath : 
            "Steam not found. Please install Steam.";
        results.push_back(check);
    }
    
    return results;
}

bool Launcher::deployConfigFiles() {
    try {
        // 获取CS2 cfg路径
        std::string cfgPath = pImpl->getCS2CfgPath();
        
        // 确保目录存在
        if (!pImpl->dirExists(cfgPath)) {
            // 尝试创建目录
            std::string cmd = "mkdir \"" + cfgPath + "\"";
            system(cmd.c_str());
        }
        
        // 部署GSI配置文件
        std::string gsiConfigPath = cfgPath + "\\gamestate_integration_ezcs2.cfg";
        if (!pImpl->writeFile(gsiConfigPath, GSI_CONFIG_CONTENT)) {
            // 如果没有权限，尝试以其他方式
            return false;
        }
        
        // 创建本地配置目录
        if (!pImpl->dirExists("ezcs2_data")) {
            CreateDirectoryA("ezcs2_data", nullptr);
        }
        
        return true;
    } catch (...) {
        return false;
    }
}

bool Launcher::isCS2Installed() {
    std::string cs2Path = pImpl->getCS2Path();
    return pImpl->dirExists(cs2Path) || pImpl->fileExists(cs2Path + "\\cs2.exe");
}

std::string Launcher::getCS2Path() {
    return pImpl->getCS2Path();
}

bool Launcher::launchCS2(const std::string& launchOptions) {
    std::string cs2Path = pImpl->getCS2Path();
    std::string exePath = cs2Path + "\\cs2.exe";
    
    if (!pImpl->fileExists(exePath)) {
        return false;
    }
    
    // 构建启动命令
    std::string cmd = "\"" + exePath + "\"";
    if (!launchOptions.empty()) {
        cmd += " " + launchOptions;
    }
    
    // 启动进程
    STARTUPINFOA si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    
    BOOL result = CreateProcessA(nullptr, (LPSTR)cmd.c_str(), nullptr, nullptr, FALSE,
        CREATE_NEW_CONSOLE, nullptr, nullptr, &si, &pi);
    
    if (result) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    
    return result;
}

bool Launcher::launchCS2ViaSteam() {
    // 使用Steam协议启动CS2
    std::string steamCmd = "steam://rungameid/730";
    
    HINSTANCE result = ShellExecuteA(nullptr, "open", steamCmd.c_str(), 
        nullptr, nullptr, SW_SHOWNORMAL);
    
    return (reinterpret_cast<intptr_t>(result) > 32);
}

bool Launcher::waitForCS2(int timeoutMs) {
    auto start = std::chrono::steady_clock::now();
    
    while (true) {
        if (pImpl->isProcessRunning("cs2.exe")) {
            return true;
        }
        
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        
        if (elapsed > timeoutMs) {
            return false;
        }
        
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        
        // 更新进度
        int progress = static_cast<int>(70 + (elapsed * 10 / timeoutMs));
        pImpl->updateStatus(DeployStatus::Status::DEPLOYING, 
            "Waiting for CS2...", progress);
    }
}

void Launcher::setStatusCallback(std::function<void(const DeployStatus&)> callback) {
    pImpl->callback = callback;
}

DeployStatus Launcher::getStatus() const {
    return pImpl->currentStatus;
}

std::string Launcher::getLastError() const {
    return pImpl->lastError;
}

bool Launcher::createDesktopShortcut() {
    try {
        std::string desktopPath = pImpl->getDesktopPath();
        std::string shortcutPath = desktopPath + "\\EZCS2.lnk";
        
        // 获取当前可执行文件路�?        char exePath[MAX_PATH];
        GetModuleFileNameA(nullptr, exePath, MAX_PATH);
        
        // 创建快捷方式
        IShellLinkA* pShellLink = nullptr;
        IPersistFile* pPersistFile = nullptr;
        
        HRESULT hr = CoInitialize(nullptr);
        if (FAILED(hr)) return false;
        
        hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
            IID_IShellLink, (void**)&pShellLink);
        
        if (SUCCEEDED(hr)) {
            pShellLink->SetPath(exePath);
            pShellLink->SetWorkingDirectory(".");
            pShellLink->SetDescription("EZCS2 Training Tool");
            pShellLink->SetIconLocation(exePath, 0);
            
            hr = pShellLink->QueryInterface(IID_IPersistFile, (void**)&pPersistFile);
            if (SUCCEEDED(hr)) {
                WCHAR wszShortcutPath[MAX_PATH];
                MultiByteToWideChar(CP_ACP, 0, shortcutPath.c_str(), -1, 
                    wszShortcutPath, MAX_PATH);
                
                hr = pPersistFile->Save(wszShortcutPath, TRUE);
                pPersistFile->Release();
            }
            pShellLink->Release();
        }
        
        CoUninitialize();
        return SUCCEEDED(hr);
    } catch (...) {
        return false;
    }
}

bool Launcher::setAutoStart(bool enable) {
    HKEY hKey;
    const char* keyPath = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    const char* valueName = "EZCS2";
    
    if (RegOpenKeyExA(HKEY_CURRENT_USER, keyPath, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    
    if (enable) {
        // 获取当前可执行文件路�?        char exePath[MAX_PATH];
        GetModuleFileNameA(nullptr, exePath, MAX_PATH);
        
        RegSetValueExA(hKey, valueName, 0, REG_SZ, 
            (const BYTE*)exePath, static_cast<DWORD>(strlen(exePath) + 1));
    } else {
        RegDeleteValueA(hKey, valueName);
    }
    
    RegCloseKey(hKey);
    return true;
}

} // namespace ezcs2
