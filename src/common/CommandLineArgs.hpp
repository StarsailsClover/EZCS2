#pragma once

#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <algorithm>

namespace ezcs2 {

/**
 * @brief Command line argument parser for EZCS2 modules
 * 
 * Supports:
 * - --log-dir=PATH : Custom log directory
 * - --log-level=LEVEL : Log level (DEBUG, INFO, WARNING, ERROR)
 * - --module=NAME : Module name override
 * - --enable-feature : Boolean flags
 * - --help : Show help
 */
class CommandLineArgs {
public:
    CommandLineArgs() {}
    
    /**
     * @brief Parse command line arguments
     * @param argc Argument count
     * @param argv Argument values
     */
    void Parse(int argc, char* argv[]) {
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            
            // Check for key=value format
            size_t pos = arg.find('=');
            if (pos != std::string::npos) {
                std::string key = arg.substr(0, pos);
                std::string value = arg.substr(pos + 1);
                args_[key] = value;
            } else if (arg.substr(0, 2) == "--") {
                // Boolean flag
                args_[arg] = "true";
            }
        }
        
        programName_ = (argc > 0) ? argv[0] : "unknown";
    }
    
    /**
     * @brief Parse Windows command line string
     * @param cmdLine Windows command line string
     */
    void Parse(const std::string& cmdLine) {
        std::vector<std::string> tokens;
        std::stringstream ss(cmdLine);
        std::string token;
        
        // Simple tokenization by space (doesn't handle quotes perfectly)
        while (ss >> token) {
            tokens.push_back(token);
        }
        
        // Convert to char* array for reuse
        std::vector<char*> ptrs;
        for (auto& t : tokens) {
            ptrs.push_back(const_cast<char*>(t.c_str()));
        }
        
        if (!ptrs.empty()) {
            Parse(static_cast<int>(ptrs.size()), ptrs.data());
        }
    }
    
    /**
     * @brief Get string value
     * @param key Argument key (e.g., "--log-dir")
     * @param defaultValue Default value if not found
     * @return Value or default
     */
    std::string GetString(const std::string& key, const std::string& defaultValue = "") const {
        auto it = args_.find(key);
        return (it != args_.end()) ? it->second : defaultValue;
    }
    
    /**
     * @brief Get boolean value
     * @param key Argument key
     * @param defaultValue Default value
     * @return true if value is "true", "1", "yes" (case insensitive)
     */
    bool GetBool(const std::string& key, bool defaultValue = false) const {
        auto it = args_.find(key);
        if (it == args_.end()) return defaultValue;
        
        std::string value = it->second;
        std::transform(value.begin(), value.end(), value.begin(), ::tolower);
        return value == "true" || value == "1" || value == "yes";
    }
    
    /**
     * @brief Check if argument exists
     * @param key Argument key
     * @return true if exists
     */
    bool HasArg(const std::string& key) const {
        return args_.find(key) != args_.end();
    }
    
    /**
     * @brief Get log directory from args
     * @return Log directory path or empty string
     */
    std::string GetLogDirectory() const {
        return GetString("--log-dir", "");
    }
    
    /**
     * @brief Get log level from args
     * @return Log level string or "INFO"
     */
    std::string GetLogLevel() const {
        return GetString("--log-level", "INFO");
    }
    
    /**
     * @brief Get module name from args
     * @return Module name or empty string
     */
    std::string GetModuleName() const {
        return GetString("--module", "");
    }
    
    /**
     * @brief Print help message
     */
    std::string GetHelp() const {
        std::stringstream ss;
        ss << "EZCS2 Module Usage: " << programName_ << " [options]\n\n";
        ss << "Options:\n";
        ss << "  --log-dir=PATH      Set custom log directory\n";
        ss << "  --log-level=LEVEL   Set log level (DEBUG, INFO, WARNING, ERROR)\n";
        ss << "  --module=NAME       Set module name\n";
        ss << "  --help              Show this help message\n";
        return ss.str();
    }

private:
    std::string programName_;
    std::map<std::string, std::string> args_;
};

} // namespace ezcs2
