# EZCS2 CS2控制台Hook开发指南

## 目标
Hook CS2游戏内控制台，实现：
1. 捕获控制台输出（游戏事件、击杀信息等）
2. 拦截玩家输入的命令
3. 发送命令到游戏
4. 分析数据用于训练

---

## 技术原理

### CS2控制台系统
CS2使用Source 2引擎，控制台系统分布在以下DLL中：
- `tier0.dll` - 基础控制台输出（ConMsg, Warning, DevMsg等）
- `engine2.dll` - 引擎控制台处理
- `client.dll` - 客户端控制台命令

### Hook点选择

#### 方案1: Hook ConMsg (推荐)
**位置**: `tier0.dll`
**函数**: `ConMsg`, `ConWarning`, `DevMsg`
**优点**: 简单，稳定，能捕获所有控制台输出
**缺点**: 无法区分输入和输出

#### 方案2: Hook CGameConsole
**位置**: `engine2.dll`
**类**: `CGameConsole`
**方法**: `Print`, `ExecuteCommand`
**优点**: 完整控制控制台
**缺点**: 需要更多逆向工程

#### 方案3: Hook输入缓冲区
**位置**: `inputsystem.dll`
**方法**: 拦截键盘输入到控制台
**优点**: 能捕获原始输入
**缺点**: 复杂，容易出错

---

## 实施步骤

### Step 1: 查找函数地址

#### 方法A: 通过导出表
```cpp
HMODULE tier0 = GetModuleHandleA("tier0.dll");
auto conMsg = GetProcAddress(tier0, "ConMsg");
```

#### 方法B: 通过特征码扫描
```cpp
// ConMsg特征码 (x64)
// 48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B F1

uintptr_t FindPattern(HMODULE module, const char* pattern, const char* mask) {
    // 实现特征码扫描
}
```

#### 方法C: 通过字符串引用
```cpp
// 搜索控制台输出的字符串，找到引用它的代码
// 例如："Unknown command" "CVar" 等
```

### Step 2: 实现Hook

```cpp
// 原始函数类型
using ConMsgFn = void(*)(const char* fmt, ...);
ConMsgFn oConMsg = nullptr;

// Hook函数
void hkConMsg(const char* fmt, ...) {
    // 解析变参
    va_list args;
    va_start(args, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    
    // 记录日志
    LogToFile(buf);
    
    // 调用原函数
    if (oConMsg) {
        va_start(args, fmt);
        oConMsg(fmt, args);
        va_end(args);
    }
}
```

### Step 3: 数据分析

```cpp
// 分析控制台输出，提取有用信息

void AnalyzeConsoleOutput(const std::string& msg) {
    // 检测击杀
    if (msg.find("killed") != std::string::npos) {
        // 解析: "Player killed Enemy with ak47"
        ParseKillMessage(msg);
    }
    
    // 检测武器切换
    if (msg.find("switched to") != std::string::npos) {
        ParseWeaponSwitch(msg);
    }
    
    // 检测伤害
    if (msg.find("damage") != std::string::npos) {
        ParseDamage(msg);
    }
    
    // 检测回合信息
    if (msg.find("Round") != std::string::npos) {
        ParseRoundInfo(msg);
    }
}
```

---

## 关键Hook位置详解

### 1. ConMsg (tier0.dll)
```cpp
// 函数签名
void ConMsg(const char* fmt, ...);
void ConWarning(const char* fmt, ...);
void DevMsg(const char* fmt, ...);
```

**查找方法**:
```bash
# 使用dumpbin
dumpbin /exports tier0.dll | findstr ConMsg

# 或使用x64dbg搜索字符串
# 搜索 "ConVar" 或 "Unknown command"
```

### 2. CEngineClient::ExecuteClientCmd (engine2.dll)
```cpp
// 执行客户端命令
void ExecuteClientCmd(const char* cmd);
```

**查找方法**:
```cpp
// 搜索字符串 "host_framerate" 的引用
// 通常能找到命令执行函数
```

### 3. CGameConsole::Print (client.dll)
```cpp
// 游戏内控制台打印
void Print(const char* msg);
```

---

## 代码修改位置

### 需要修改的文件

1. **src/dll/dll_hook.cpp** - 主要Hook实现
   - 实现ConsoleHook类
   - 初始化Hook
   - 数据处理

2. **src/common/shared_memory.hpp** - 共享内存协议
   - 添加控制台日志字段
   - 定义命令结构

3. **src/exe/main_cli.cpp** - EXE接收处理
   - 接收控制台日志
   - 显示在CLI中
   - 分析数据

### 修改示例

**添加控制台日志到共享内存**:
```cpp
// shared_memory.hpp
struct ConsoleLog {
    bool hasNewLog;
    char type[16];    // "OUTPUT", "INPUT", "ERROR"
    char message[1024];
    uint64_t timestamp;
};

struct SharedMemory {
    // ...
    ConsoleLog consoleLog;
};
```

**DLL写入日志**:
```cpp
// dll_hook.cpp
void hkConMsg(const char* msg) {
    // 写入共享内存
    if (g_SHM && g_SHM->GetMemory()) {
        auto& log = g_SHM->GetMemory()->consoleLog;
        strncpy(log.message, msg, sizeof(log.message));
        log.type = "OUTPUT";
        log.hasNewLog = true;
    }
}
```

**EXE读取显示**:
```cpp
// main_cli.cpp
void CmdConsole(const std::vector<std::string>& args) {
    if (!g_SHM) return;
    
    auto& log = g_SHM->GetMemory()->consoleLog;
    if (log.hasNewLog) {
        g_CLI->LogInfo("[CS2 Console] " + std::string(log.message));
        log.hasNewLog = false;
    }
}
```

---

## 调试技巧

### 1. 验证Hook成功
```cpp
// 在Hook函数中添加标记
void hkConMsg(const char* msg) {
    static bool tested = false;
    if (!tested) {
        MessageBoxA(nullptr, "Hook working!", "EZCS2", MB_OK);
        tested = true;
    }
    // ...
}
```

### 2. 日志追踪
```cpp
// 所有操作都记录到文件
void Log(const std::string& msg) {
    std::ofstream("ezcs2_debug.log", std::ios::app) 
        << GetTimestamp() << " " << msg << std::endl;
}
```

### 3. 使用x64dbg
1. 附加到CS2进程
2. 在tier0.dll中找到ConMsg
3. 设置断点，查看调用堆栈
4. 复制函数地址用于Hook

---

## 风险与注意事项

### 1. VAC检测风险
- **低风险**: 只Hook控制台输出（只读操作）
- **中风险**: 拦截命令（可能影响游戏）
- **高风险**: 发送命令到游戏（可能被检测）

**建议**:
- 先实现只读Hook（输出捕获）
- 测试稳定后再考虑发送命令
- 使用共享内存与EXE通信，避免网络

### 2. 稳定性问题
- Hook可能与其他修改器冲突
- 游戏更新可能改变函数地址
- 需要特征码扫描提高兼容性

### 3. 性能问题
- 控制台输出频繁，Hook代码要高效
- 避免在Hook函数中做耗时操作
- 使用队列异步处理

---

## 测试流程

1. **编译DLL**
   ```bash
   cmake -DBUILD_DLL=ON ..
   cmake --build . --config Release
   ```

2. **准备测试**
   - 启动CS2
   - 打开控制台（~键）
   - 输入一些命令测试

3. **注入DLL**
   - 使用注入器
   - 观察日志文件

4. **验证Hook**
   - 在CS2控制台输入命令
   - 检查ezcs2_hook.log是否记录
   - 检查EXE是否收到数据

5. **功能测试**
   - 击杀敌人，查看是否捕获
   - 切换武器，查看是否记录
   - 检查数据是否正确

---

## 下一步

1. **实现基础Hook** (ConMsg捕获)
2. **数据解析** (击杀、武器等)
3. **共享内存集成**
4. **EXE接收显示**
5. **高级Hook** (命令发送)

**是否开始实现基础Hook？**