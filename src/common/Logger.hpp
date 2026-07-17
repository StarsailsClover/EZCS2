#pragma once

#include <string>
#include <fstream>
#include <mutex>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <iostream>
#include <Windows.h>
#include <shlobj.h>

namespace ezcs2 {

/**
 * @brief Unified file logger for all EZCS2 modules
 * 
 * Features:
 * - Thread-safe file logging
 * - Auto-flush on each write (readable even if process crashes)
 * - UTF-8 compatible (English only messages)
 */
class Logger {
public:
    enum class Level {
        LVL_DEBUG,
        LVL_INFO,
        LVL_WARNING,
        LVL_ERROR,
        LVL_FATAL
    };

    static Logger& GetInstance() {
        static Logger instance;
        return instance;
    }

    /**
     * @brief Initialize logger with module name
     * @param moduleName Module name (e.g., "Internal", "External", "DebugProbe")
     * @param logDir Optional custom log directory (default: Documents/EZCS2/logs)
     * @return true if initialized successfully
     */
    bool Initialize(const std::string& moduleName, const std::string& logDir = "") {
        std::lock_guard<std::mutex> lock(mutex_);
        
        if (initialized_) return true;

        moduleName_ = moduleName;
        
        // Determine log directory
        if (!logDir.empty()) {
            logDir_ = logDir;
        } else {
            // Default: Documents/EZCS2/logs
            logDir_ = GetDefaultLogDir();
        }

        // Create directory
        CreateDirectoryRecursive(logDir_);

        // Open log file with timestamp in name
        auto now = std::chrono::system_clock::now();
        auto time_t_now = std::chrono::system_clock::to_time_t(now);
        std::stringstream ss;
        ss << logDir_ << "\\" << moduleName_ << "_" 
           << std::put_time(std::localtime(&time_t_now), "%Y%m%d_%H%M%S") << ".log";
        
        logFile_.open(ss.str(), std::ios::app);
        if (!logFile_.is_open()) {
            return false;
        }

        initialized_ = true;
        LogUnlocked(Level::LVL_INFO, "Logger initialized for module: " + moduleName_);
        LogUnlocked(Level::LVL_INFO, "Log file: " + ss.str());
        return true;
    }

    /**
     * @brief Shutdown logger and close file
     */
    void Shutdown() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (logFile_.is_open()) {
            LogUnlocked(Level::LVL_INFO, "Logger shutdown");
            logFile_.close();
        }
        initialized_ = false;
    }

    /**
     * @brief Write log message
     * @param level Log level
     * @param message Log message (English only, no emoji)
     */
    void Log(Level level, const std::string& message) {
        std::lock_guard<std::mutex> lock(mutex_);
        LogUnlocked(level, message);
    }

    void Debug(const std::string& msg) { Log(Level::LVL_DEBUG, msg); }
    void Info(const std::string& msg) { Log(Level::LVL_INFO, msg); }
    void Warning(const std::string& msg) { Log(Level::LVL_WARNING, msg); }
    void Error(const std::string& msg) { Log(Level::LVL_ERROR, msg); }
    void Fatal(const std::string& msg) { Log(Level::LVL_FATAL, msg); }

private:
    void LogUnlocked(Level level, const std::string& message) {
        if (!initialized_ || !logFile_.is_open()) {
            std::cout << "[" << LevelToString(level) << "] " << message << std::endl;
            return;
        }

        auto now = std::chrono::system_clock::now();
        auto time_t_now = std::chrono::system_clock::to_time_t(now);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()) % 1000;

        logFile_ << "[" 
                 << std::put_time(std::localtime(&time_t_now), "%Y-%m-%d %H:%M:%S")
                 << "." << std::setfill('0') << std::setw(3) << ms.count()
                 << " | " << std::left << std::setw(7) << LevelToString(level) << "] "
                 << message << std::endl;
        
        // CRITICAL: Flush immediately to ensure logs are readable even if process crashes
        logFile_.flush();
    }
    Logger() : initialized_(false) {}
    ~Logger() { Shutdown(); }

    std::string LevelToString(Level level) {
        switch (level) {
            case Level::LVL_DEBUG:   return "DEBUG";
            case Level::LVL_INFO:    return "INFO";
            case Level::LVL_WARNING: return "WARNING";
            case Level::LVL_ERROR:   return "ERROR";
            case Level::LVL_FATAL:   return "FATAL";
            default:                 return "UNKNOWN";
        }
    }

    std::string GetDefaultLogDir() {
        // Use Documents folder
        char path[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_PERSONAL, nullptr, 0, path))) {
            return std::string(path) + "\\EZCS2\\logs";
        }
        return "C:\\EZCS2\\logs";
    }

    void CreateDirectoryRecursive(const std::string& path) {
        size_t pos = 0;
        do {
            pos = path.find_first_of("\\/", pos + 1);
            std::string subdir = path.substr(0, pos);
            CreateDirectoryA(subdir.c_str(), nullptr);
        } while (pos != std::string::npos);
    }

    bool initialized_;
    std::string moduleName_;
    std::string logDir_;
    std::ofstream logFile_;
    std::mutex mutex_;
};

// Convenience macros for easy logging
#define LOG_INIT(module, dir)     ezcs2::Logger::GetInstance().Initialize(module, dir)
#define LOG_SHUTDOWN()            ezcs2::Logger::GetInstance().Shutdown()
#define LOG_DEBUG(msg)            ezcs2::Logger::GetInstance().Debug(msg)
#define LOG_INFO(msg)             ezcs2::Logger::GetInstance().Info(msg)
#define LOG_WARNING(msg)          ezcs2::Logger::GetInstance().Warning(msg)
#define LOG_ERROR(msg)            ezcs2::Logger::GetInstance().Error(msg)
#define LOG_FATAL(msg)            ezcs2::Logger::GetInstance().Fatal(msg)

} // namespace ezcs2
