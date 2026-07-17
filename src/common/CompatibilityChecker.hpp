#pragma once

#include <Windows.h>
#include <string>
#include <vector>
#include <algorithm>
#include <psapi.h>
#include "Logger.hpp"

#pragma comment(lib, "psapi.lib")

namespace ezcs2 {

class CompatibilityChecker {
public:
    struct ConflictInfo {
        std::string name;
        std::string modulePath;
        std::string reason;
    };

    static std::vector<ConflictInfo> CheckForConflicts() {
        std::vector<ConflictInfo> conflicts;
        
        LOG_INFO("Checking for conflicting mods...");
        
        // Known conflicting mod signatures
        const char* knownConflicts[] = {
            "Enigma", "Legit", "Aimware", "Onetap", "Neverlose",
            "Skeet", "Gamesense", "Fatality", "Fantasy"
        };
        
        HANDLE hProcess = GetCurrentProcess();
        HMODULE hMods[1024];
        DWORD cbNeeded;
        
        if (EnumProcessModules(hProcess, hMods, sizeof(hMods), &cbNeeded)) {
            int modCount = (int)(cbNeeded / sizeof(HMODULE));
            
            for (int i = 0; i < modCount && i < 1024; i++) {
                char modName[MAX_PATH];
                if (GetModuleFileNameExA(hProcess, hMods[i], modName, sizeof(modName))) {
                    std::string name = modName;
                    std::string lowerName = name;
                    std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(), ::tolower);
                    
                    for (int j = 0; j < 9; j++) {
                        std::string lowerConflict = knownConflicts[j];
                        std::transform(lowerConflict.begin(), lowerConflict.end(), lowerConflict.begin(), ::tolower);
                        
                        if (lowerName.find(lowerConflict) != std::string::npos) {
                            ConflictInfo info;
                            info.name = knownConflicts[j];
                            info.modulePath = name;
                            info.reason = "Known conflicting mod detected in loaded modules";
                            conflicts.push_back(info);
                            LOG_WARNING("Conflict detected: " + name);
                        }
                    }
                }
            }
        }
        
        CloseHandle(hProcess);
        
        // Check ExLoader cache for other CS2 mods
        CheckExLoaderCache(conflicts);
        
        return conflicts;
    }
    
    static bool HasConflicts() {
        return !CheckForConflicts().empty();
    }
    
    static void LogConflicts(const std::vector<ConflictInfo>& conflicts) {
        if (conflicts.empty()) {
            LOG_INFO("No mod conflicts detected");
            return;
        }
        
        LOG_ERROR("=== MOD CONFLICTS DETECTED ===");
        for (const auto& c : conflicts) {
            LOG_ERROR("[CRITICAL] " + c.name + ": " + c.reason);
            if (!c.modulePath.empty()) {
                LOG_ERROR("  Path: " + c.modulePath);
            }
        }
        LOG_ERROR("================================");
        LOG_ERROR("Please disable other mods before using EZCS2");
    }

private:
    static void CheckExLoaderCache(std::vector<ConflictInfo>& conflicts) {
        char* userProfile = nullptr;
        size_t len = 0;
        _dupenv_s(&userProfile, &len, "USERPROFILE");
        
        if (userProfile) {
            std::string cachePath = std::string(userProfile) + 
                "\\AppData\\Roaming\\com.swiftsoft\\ExLoader\\modifications";
            free(userProfile);
            
            WIN32_FIND_DATAA findData;
            HANDLE hFind = FindFirstFileA((cachePath + "\\*.dat").c_str(), &findData);
            
            if (hFind != INVALID_HANDLE_VALUE) {
                do {
                    std::string fileName = findData.cFileName;
                    
                    // Skip our own files
                    if (fileName.find("EZCS2") != std::string::npos) {
                        continue;
                    }
                    
                    std::string lowerFile = fileName;
                    std::transform(lowerFile.begin(), lowerFile.end(), lowerFile.begin(), ::tolower);
                    
                    // Check for known conflicts in cache
                    if (lowerFile.find("enigma") != std::string::npos ||
                        lowerFile.find("legit") != std::string::npos) {
                        LOG_WARNING("Potential conflict found in ExLoader cache: " + cachePath + "\\" + fileName);
                    }
                } while (FindNextFileA(hFind, &findData));
                FindClose(hFind);
            }
        }
    }
};

inline bool CheckModCompatibility() {
    auto conflicts = CompatibilityChecker::CheckForConflicts();
    CompatibilityChecker::LogConflicts(conflicts);
    return conflicts.empty();
}

} // namespace ezcs2
