#include "shared_memory.hpp"
#include <cstring>

namespace ezcs2 {

SharedMemoryManager::SharedMemoryManager()
    : hMapFile_(nullptr)
    , hMutexDLL_(nullptr)
    , hMutexEXE_(nullptr)
    , pMemory_(nullptr)
    , isCreator_(false)
{
}

SharedMemoryManager::~SharedMemoryManager() {
    Close();
}

bool SharedMemoryManager::Create() {
    // 创建互斥量
    hMutexDLL_ = CreateMutex(nullptr, FALSE, MUTEX_DLL_NAME);
    hMutexEXE_ = CreateMutex(nullptr, FALSE, MUTEX_EXE_NAME);
    
    // 创建共享内存
    hMapFile_ = CreateFileMapping(
        INVALID_HANDLE_VALUE,
        nullptr,
        PAGE_READWRITE,
        0,
        sizeof(SharedMemory),
        SHARED_MEMORY_NAME);
    
    if (!hMapFile_) {
        return false;
    }
    
    // 映射视图
    pMemory_ = (SharedMemory*)MapViewOfFile(
        hMapFile_,
        FILE_MAP_ALL_ACCESS,
        0, 0, sizeof(SharedMemory));
    
    if (!pMemory_) {
        CloseHandle(hMapFile_);
        hMapFile_ = nullptr;
        return false;
    }
    
    // 初始化
    ZeroMemory(pMemory_, sizeof(SharedMemory));
    pMemory_->dllSequence = 0;
    pMemory_->exeSequence = 0;
    pMemory_->initialized = true;
    pMemory_->gameData.version = SHARED_MEMORY_VERSION;
    
    isCreator_ = true;
    return true;
}

bool SharedMemoryManager::Open() {
    // 打开互斥量
    hMutexDLL_ = OpenMutex(MUTEX_ALL_ACCESS, FALSE, MUTEX_DLL_NAME);
    hMutexEXE_ = OpenMutex(MUTEX_ALL_ACCESS, FALSE, MUTEX_EXE_NAME);
    
    // 打开共享内存
    hMapFile_ = OpenFileMapping(FILE_MAP_ALL_ACCESS, FALSE, SHARED_MEMORY_NAME);
    if (!hMapFile_) {
        return false;
    }
    
    // 映射视图
    pMemory_ = (SharedMemory*)MapViewOfFile(
        hMapFile_,
        FILE_MAP_ALL_ACCESS,
        0, 0, sizeof(SharedMemory));
    
    if (!pMemory_) {
        CloseHandle(hMapFile_);
        hMapFile_ = nullptr;
        return false;
    }
    
    // 检查版本
    if (!pMemory_->initialized || pMemory_->gameData.version != SHARED_MEMORY_VERSION) {
        UnmapViewOfFile(pMemory_);
        CloseHandle(hMapFile_);
        pMemory_ = nullptr;
        hMapFile_ = nullptr;
        return false;
    }
    
    isCreator_ = false;
    return true;
}

void SharedMemoryManager::Close() {
    if (pMemory_) {
        UnmapViewOfFile(pMemory_);
        pMemory_ = nullptr;
    }
    if (hMapFile_) {
        CloseHandle(hMapFile_);
        hMapFile_ = nullptr;
    }
    if (hMutexDLL_) {
        CloseHandle(hMutexDLL_);
        hMutexDLL_ = nullptr;
    }
    if (hMutexEXE_) {
        CloseHandle(hMutexEXE_);
        hMutexEXE_ = nullptr;
    }
}

bool SharedMemoryManager::WriteGameData(const GameData& data) {
    if (!pMemory_) return false;
    
    // 序列化写入
    pMemory_->dllSequence++;
    memcpy(&pMemory_->gameData, &data, sizeof(GameData));
    pMemory_->gameData.timestamp = GetTickCount64();
    
    return true;
}

bool SharedMemoryManager::ReadConfig(ConfigData& data) {
    if (!pMemory_) return false;
    
    // 检查是否有更新
    if (pMemory_->configData.updated) {
        memcpy(&data, &pMemory_->configData, sizeof(ConfigData));
        pMemory_->configData.updated = false;
        return true;
    }
    return false;
}

bool SharedMemoryManager::ReadGameData(GameData& data) {
    if (!pMemory_) return false;
    
    // 检查新数据
    static uint32_t lastSequence = 0;
    if (pMemory_->dllSequence != lastSequence) {
        memcpy(&data, &pMemory_->gameData, sizeof(GameData));
        lastSequence = pMemory_->dllSequence.load();
        return true;
    }
    return false;
}

bool SharedMemoryManager::WriteConfig(const ConfigData& data) {
    if (!pMemory_) return false;
    
    pMemory_->exeSequence++;
    memcpy(&pMemory_->configData, &data, sizeof(ConfigData));
    pMemory_->configData.updated = true;
    
    return true;
}

bool SharedMemoryManager::WriteAIAdvice(const AIAdvice& advice) {
    if (!pMemory_) return false;
    
    memcpy(&pMemory_->aiAdvice, &advice, sizeof(AIAdvice));
    return true;
}

bool SharedMemoryManager::ReadAIAdvice(AIAdvice& advice) {
    if (!pMemory_) return false;
    
    if (pMemory_->aiAdvice.hasNewAdvice) {
        memcpy(&advice, &pMemory_->aiAdvice, sizeof(AIAdvice));
        pMemory_->aiAdvice.hasNewAdvice = false;
        return true;
    }
    return false;
}

SharedMemory* SharedMemoryManager::GetMemory() {
    return pMemory_;
}

} // namespace ezcs2