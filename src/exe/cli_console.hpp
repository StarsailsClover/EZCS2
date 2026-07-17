#pragma once

#include <string>
#include <vector>
#include <functional>
#include <mutex>
#include <queue>

namespace ezcs2 {

// 日志级别
enum class LogLevel {
    DEBUG,
    INFO,
    WARNING,
    ERROR,
    SUCCESS
};

// 日志条目
struct LogEntry {
    std::string timestamp;
    LogLevel level;
    std::string message;
    std::string source; // "DLL", "EXE", "SYSTEM"
};

// CLI命令回调
using CommandHandler = std::function<void(const std::vector<std::string>& args)>;

// 实时CLI控制台
class CLIConsole {
public:
    CLIConsole();
    ~CLIConsole();

    // 初始化控制台
    bool Initialize();
    
    // 关闭控制台
    void Shutdown();
    
    // 运行主循环（阻塞）
    void Run();
    
    // 停止运行
    void Stop();
    
    // 添加日志（线程安全）
    void Log(LogLevel level, const std::string& message, const std::string& source = "EXE");
    void LogInfo(const std::string& msg);
    void LogWarning(const std::string& msg);
    void LogError(const std::string& msg);
    void LogDebug(const std::string& msg);
    void LogSuccess(const std::string& msg);
    
    // 注册命令
    void RegisterCommand(const std::string& name, const std::string& description, CommandHandler handler);
    
    // 设置数据更新回调
    void SetDataUpdateCallback(std::function<void()> callback);
    
    // 获取用户输入（非阻塞）
    bool GetInput(std::string& input);
    
    // 清屏
    void Clear();
    
    // 显示帮助
    void ShowHelp();
    
    // 显示实时数据面板
    void ShowDataPanel(const struct GameData& data);
    
private:
    void RenderHeader();
    void RenderLogWindow();
    void RenderCommandInput();
    void RenderStatusBar();
    void ProcessCommand(const std::string& input);
    void ExecuteCommand(const std::string& name, const std::vector<std::string>& args);
    std::string GetLevelString(LogLevel level);
    int GetLevelColor(LogLevel level);
    
    struct Command {
        std::string name;
        std::string description;
        CommandHandler handler;
    };
    
    std::vector<Command> commands_;
    std::queue<LogEntry> logBuffer_;
    std::mutex logMutex_;
    
    bool running_;
    bool initialized_;
    HANDLE hConsole_;
    HANDLE hConsoleInput_;
    CONSOLE_SCREEN_BUFFER_INFO consoleInfo_;
    
    std::function<void()> dataUpdateCallback_;
    
    // 窗口区域
    SMALL_RECT logWindowRect_;
    SMALL_RECT inputRect_;
    SMALL_RECT statusRect_;
    
    static constexpr int MAX_LOG_LINES = 100;
    std::vector<LogEntry> logHistory_;
};

} // namespace ezcs2