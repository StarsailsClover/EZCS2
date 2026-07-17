#pragma once

// EZCS2 共享内存通信协议
// 用于DLL和EXE之间的进程间通信

#include <Windows.h>
#include <cstdint>
#include <atomic>

namespace ezcs2 {

// 共享内存名称
constexpr const wchar_t* SHARED_MEMORY_NAME = L"Global\\EZCS2_SharedMemory";
constexpr const wchar_t* MUTEX_DLL_NAME = L"Global\\EZCS2_Mutex_DLL";
constexpr const wchar_t* MUTEX_EXE_NAME = L"Global\\EZCS2_Mutex_EXE";

// 版本号
constexpr uint32_t SHARED_MEMORY_VERSION = 0x00010001; // 1.0.1

// 游戏数据结构 (DLL写入, EXE读取)
struct GameData {
    // 基础信息
    uint64_t timestamp;
    uint32_t version;
    bool isConnected;
    bool isInGame;
    
    // 玩家状态
    float position[3];
    float velocity[3];
    float horizontalSpeed;
    float viewAngles[2];
    int health;
    int ammo;
    int reserveAmmo;
    bool isAlive;
    bool isScoped;
    bool isFiring;
    
    // 训练统计
    int totalShots;
    int perfectStops;
    int goodStops;
    int movingShots;
    float csScore;
    float averageSpeed;
    
    // GSI数据
    int roundKills;
    int roundDeaths;
    int currentRound;
    
    // 状态
    char feedback[256];
    char weaponName[64];
    char gamePhase[64];
};

// 配置数据 (EXE写入, DLL读取)
struct ConfigData {
    bool showMenu;
    bool enableTraining;
    bool enablePreaim;
    bool enableAI;
    bool enableBallistic;
    
    // 热键
    int keyToggleMenu;
    int keyExit;
    int keyToggleAI;
    
    // 训练参数
    float csPerfectThreshold;
    float csGoodThreshold;
    float csMovingThreshold;
    
    // 标志
    volatile bool updated;
};

// AI建议 (EXE写入, DLL读取显示)
struct AIAdvice {
    bool hasNewAdvice;
    char message[512];
    float duration;
    int urgency; // 0=info, 1=suggestion, 2=warning, 3=critical
};

// 共享内存主结构
struct SharedMemory {
    // 同步标志
    std::atomic<uint32_t> dllSequence;
    std::atomic<uint32_t> exeSequence;
    
    // 数据区域
    GameData gameData;
    ConfigData configData;
    AIAdvice aiAdvice;
    
    // 初始化标志
    bool initialized;
};

// 共享内存管理器
class SharedMemoryManager {
public:
    SharedMemoryManager();
    ~SharedMemoryManager();
    
    // DLL端: 创建共享内存
    bool Create();
    
    // EXE端: 打开共享内存
    bool Open();
    
    // 关闭
    void Close();
    
    // DLL写入游戏数据
    bool WriteGameData(const GameData& data);
    
    // DLL读取配置
    bool ReadConfig(ConfigData& data);
    
    // EXE读取游戏数据
    bool ReadGameData(GameData& data);
    
    // EXE写入配置
    bool WriteConfig(const ConfigData& data);
    
    // EXE写入AI建议
    bool WriteAIAdvice(const AIAdvice& advice);
    
    // DLL读取AI建议
    bool ReadAIAdvice(AIAdvice& advice);
    
    // 获取原始指针 (高级用法)
    SharedMemory* GetMemory();
    
private:
    HANDLE hMapFile_;
    HANDLE hMutexDLL_;
    HANDLE hMutexEXE_;
    SharedMemory* pMemory_;
    bool isCreator_;
};

} // namespace ezcs2