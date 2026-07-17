# EZCS2 新架构 - DLL + EXE 分离模式

## 问题诊断

**原DLL问题：**
- DX11 Hook复杂，需要注入Present函数
- ImGui在游戏内渲染容易出问题
- 热键处理与游戏冲突
- **症状**：DLL注入后无响应，Insert键无效

**解决方案：**
分离架构 - DLL专注游戏内，EXE专注服务

---

## 新架构优势

```
┌─────────────────────────────────────────┐
│  CS2游戏进程                              │
│  ┌─────────────────────────────────────┐│
│  │  EZCS2.dll (简化版)                  ││
│  │  • 内存读取                          ││
│  │  • 共享内存写入                      ││
│  │  • (可选) 最小化ImGui渲染           ││
│  └─────────────────────────────────────┘│
└─────────────────────────────────────────┘
                    │
                    │ 共享内存
                    ▼
┌─────────────────────────────────────────┐
│  EZCS2.exe (外部进程)                    │
│  ┌─────────────────────────────────────┐│
│  │  • MCP服务 (AI接口)                 ││
│  │  • HTTP Dashboard (Web界面)         ││
│  │  • SQLite存储                      ││
│  │  • 控制台UI                        ││
│  │  • AI建议生成                      ││
│  └─────────────────────────────────────┘│
└─────────────────────────────────────────┘
```

**优势：**
1. **DLL简化** - 只做内存读取和数据传输，不做复杂渲染
2. **EXE安全** - 不在CS2进程，不会被VAC检测
3. **功能完整** - EXE可以提供丰富的网络服务和AI接口
4. **热键可用** - EXE有自己的窗口，热键不会与游戏冲突
5. **稳定可靠** - 分离架构，互不影响

---

## 使用方式

### 方式1：DLL + EXE 组合 (推荐)

**步骤：**
1. 启动 EZCS2.exe (外部服务)
2. 启动 CS2
3. 使用注入器注入 EZCS2.dll
4. DLL自动连接EXE

**效果：**
- EXE显示控制台界面，显示实时数据
- 访问 http://localhost:8081 查看Dashboard
- AI通过MCP接口分析数据

### 方式2：仅EXE (无注入，功能受限)

**步骤：**
1. 启动 EZCS2.exe
2. 启动 CS2
3. 配置GSI

**效果：**
- 通过GSI获取数据（数据有限，无内存读取）
- 提供Dashboard和AI接口
- **优势**：完全安全，不会被VAC检测

### 方式3：仅DLL (最小化)

**效果：**
- 只做内存读取和基础统计
- 写入共享内存
- 无网络服务

---

## 通信协议

**共享内存结构：**

```cpp
// DLL写入 (每秒60次)
struct GameData {
    float position[3];
    float velocity[3];
    float viewAngles[2];
    int health;
    int ammo;
    bool isAlive;
    bool isFiring;
    float horizontalSpeed;
    int totalShots;
    int perfectStops;
    // ...
};

// EXE写入 (配置更新)
struct ConfigData {
    bool showMenu;
    bool enableTraining;
    bool enableAI;
    int keyToggleMenu;
    int keyExit;
    // ...
};

// EXE写入 (AI建议)
struct AIAdvice {
    bool hasNewAdvice;
    char message[512];
    float duration;
    int urgency;
};
```

---

## 编译

### 编译DLL
```bash
cmake -DBUILD_DLL=ON ..
```

### 编译EXE
```bash
cmake -DBUILD_EXE=ON ..
```

### 编译全部
```bash
cmake -DBUILD_DLL=ON -DBUILD_EXE=ON ..
```

---

## 配置注入器

```
目标进程: cs2.exe
DLL路径: C:\...\EZCS2.dll
自动注入: 可选
延迟注入: 建议5-10秒(等待CS2初始化)
```

---

## 调试

**DLL日志：** 无（最小化设计，避免写文件被检测）

**EXE日志：** ezcs2_exe.log

**共享内存监控：** 可使用Process Hacker查看

---

## 下一步开发

1. **完善共享内存协议**
2. **实现DLL最小化版本**（只做内存读取）
3. **完善EXE服务**（MCP, Dashboard, AI）
4. **添加配置系统**
5. **测试联调**

**是否继续开发实现？**