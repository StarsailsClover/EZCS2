#pragma once

#include <Windows.h>
#include <string>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace ezcs2 {

/**
 * @brief Windows内存读取器
 * 
 * 用于读取CS2进程内存（只读）
 * 合规性：仅ReadProcessMemory，无写入
 */
class MemoryReader {
public:
    MemoryReader();
    ~MemoryReader();

    /**
     * @brief 附加到CS2进程
     * @return 是否成功
     */
    bool attach();

    /**
     * @brief 分离进程
     */
    void detach();

    /**
     * @brief 检查是否已附加
     */
    bool isAttached() const;

    /**
     * @brief 获取进程ID
     */
    DWORD getProcessId() const;

    /**
     * @brief 获取进程句柄
     */
    HANDLE getProcessHandle() const;

    /**
     * @brief 获取模块基址
     * @param moduleName 模块名称（如L"client.dll"）
     * @return 模块基址
     */
    uintptr_t getModuleBase(const std::wstring& moduleName) const;

    /**
     * @brief 读取内存
     * @param address 目标地址
     * @param value 读取值
     * @return 是否成功
     */
    template<typename T>
    bool read(uintptr_t address, T& value) const {
        if (!address) return false;
        
#ifdef BUILD_DLL
        // 内部读取直接解引用
        if (address < 0x10000 || address > 0x7FFFFFFFFFFF) return false;
        __try {
            value = *reinterpret_cast<T*>(address);
            return true;
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
#else
        if (!processHandle_ || processHandle_ == INVALID_HANDLE_VALUE) {
            return false;
        }
        SIZE_T bytesRead = 0;
        return ReadProcessMemory(processHandle_, reinterpret_cast<LPCVOID>(address),
                                &value, sizeof(T), &bytesRead) && bytesRead == sizeof(T);
#endif
    }

    /**
     * @brief 读取指针链
     * @param base 基址
     * @param offsets 偏移数组
     * @return 最终地址
     */
    uintptr_t readPointerChain(uintptr_t base, const std::vector<uintptr_t>& offsets) const;

    /**
     * @brief 读取字符串
     * @param address 地址
     * @param size 最大长度
     * @return 字符串
     */
    std::string readString(uintptr_t address, size_t maxSize = 64) const;

    /**
     * @brief 获取本地玩家Pawn
     * @return 本地玩家Pawn地址
     */
    uintptr_t getLocalPlayerPawn() const;

    /**
     * @brief 获取本地玩家控制器
     * @return 本地玩家控制器地址
     */
    uintptr_t getLocalPlayerController() const;

    /**
     * @brief 获取Client.dll基址
     */
    uintptr_t getClientBase() const { return clientBase_; }

    /**
     * @brief 获取Engine.dll基址
     */
    uintptr_t getEngineBase() const { return engineBase_; }

private:
    DWORD processId_;
    HANDLE processHandle_;
    uintptr_t clientBase_;
    uintptr_t engineBase_;
    uintptr_t inputSystemBase_;
    
    mutable std::mutex mutex_;
};

} // namespace ezcs2