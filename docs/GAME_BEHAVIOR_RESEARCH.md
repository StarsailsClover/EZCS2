# EZCS2 游戏行为研究方案
## 完整Hook与数据分析架构

---

## 研究目标分层

### Level 1: 合规研究 (推荐) ✅
- **GSI官方API** - 回合数据、玩家统计
- **内存只读** - 本地玩家位置、速度
- **控制台日志** - 游戏事件输出

### Level 2: 深度分析 ⚠️
- **函数Hook** - 拦截游戏调用
- **数据包分析** - 网络通信
- **渲染Hook** - 画面分析

### Level 3: 自动化 🚫 (不推荐)
- 自动瞄准、射击
- 透视敌方位置
- 修改游戏数据

---

## 推荐方案: 分层Hook架构

```
┌─────────────────────────────────────────────┐
│  CS2 游戏进程                                │
│  ┌─────────────────────────────────────┐     │
│  │  EZCS2.dll (分层Hook)               │     │
│  │                                     │     │
│  │  Level 1 (合规)                     │     │
│  │  • GSI数据捕获      ← 官方API       │     │
│  │  • LocalPlayer内存  ← ReadProcess  │     │
│  │  • 控制台Hook       ← ConMsg       │     │
│  │                                     │     │
│  │  Level 2 (研究)                     │     │
│  │  • 事件Hook         ← 击杀/伤害    │     │
│  │  • 输入Hook         ← 键盘/鼠标    │     │
│  │  • 渲染Hook         ← FramePresent │     │
│  │                                     │     │
│  │  Level 3 (禁用)                     │     │
│  │  • 自动化操作       ← 禁止         │     │
│  │  • 数据修改         ← 禁止         │     │
│  └─────────────────────────────────────┘     │
└─────────────────────────────────────────────┘
                    │
                    │ 日志/数据流
                    ▼
┌─────────────────────────────────────────────┐
│  日志分析系统                                 │
│  • 行为模式识别                              │
│  • 训练数据提取                              │
│  • AI训练数据集生成                          │
└─────────────────────────────────────────────┘
```

---

## Level 1: 合规Hook实现

### 1. GSI增强捕获

```cpp
// 已实现的GSI捕获
// 捕获: 回合数据、玩家统计、武器信息
```

### 2. 内存读取 (LocalPlayer)

```cpp
// 已实现的MemoryReader
// 读取: 位置、速度、视角、血量
```

### 3. 控制台Hook (ConMsg)

```cpp
// 已设计的ConsoleHook
// 捕获: 游戏事件输出
```

**合规性**: ✅ 只读，不修改游戏

---

## Level 2: 深度研究Hook

### A. 游戏事件Hook

```cpp
// Hook击杀事件
// 位置: client.dll
// 函数: CCSEntity::OnKilled 或类似

void hkOnKilled(void* thisPtr, void* attacker, void* inflictor, float damage, int damageType) {
    // 记录: 击杀者、受害者、武器、伤害、位置
    LogEvent("kill", {
        {"attacker", GetPlayerName(attacker)},
        {"victim", GetPlayerName(thisPtr)},
        {"weapon", GetWeaponName(inflictor)},
        {"damage", damage},
        {"headshot", damageType & DMG_HEADSHOT}
    });
    
    // 调用原函数
    oOnKilled(thisPtr, attacker, inflictor, damage, damageType);
}
```

**查找方法**:
1. 搜索字符串 "killed" 或 "death"
2. 查看调用堆栈
3. 分析参数

### B. 输入事件Hook

```cpp
// Hook鼠标/键盘输入
// 位置: inputsystem.dll
// 用途: 分析玩家操作模式

void hkMouseInput(int x, int y, bool clicked) {
    // 记录: 鼠标移动轨迹、点击时机
    LogInput("mouse", {x, y, clicked});
    
    oMouseInput(x, y, clicked);
}

void hkKeyboardInput(int key, bool pressed) {
    // 记录: 按键序列、急停时机
    LogInput("keyboard", {key, pressed});
    
    oKeyboardInput(key, pressed);
}
```

**训练用途**: 分析急停时机、瞄准模式

### C. 渲染帧Hook

```cpp
// Hook Present帧
// 位置: dxgi.dll 或 d3d11.dll
// 用途: 帧时间分析、性能监控

HRESULT hkPresent(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags) {
    static auto lastFrame = std::chrono::high_resolution_clock::now();
    auto now = std::chrono::high_resolution_clock::now();
    float deltaTime = std::chrono::duration<float>(now - lastFrame).count();
    lastFrame = now;
    
    // 记录: FPS、帧时间
    LogRender("frame", {"deltaTime", deltaTime, "fps", 1.0f / deltaTime});
    
    return oPresent(swapChain, syncInterval, flags);
}
```

**训练用途**: 检测卡顿对瞄准的影响

---

## Level 2 Hook查找指南

### 工具推荐

1. **x64dbg** - 动态调试
   - 附加CS2进程
   - 搜索字符串
   - 设置断点
   - 查看调用堆栈

2. **Cheat Engine** - 内存扫描
   - 找到变量地址
   - 查找指针链
   - 分析数据结构

3. **IDA Pro / Ghidra** - 静态分析
   - 分析DLL文件
   - 识别函数
   - 生成伪代码

4. **Source SDK** (CS:GO) - 参考
   - CS:GO开源代码可作为参考
   - CS2架构类似但有变化

### 查找步骤

**示例: 查找击杀事件**

1. **附加调试器**
   - 启动CS2
   - 附加x64dbg

2. **搜索字符串**
   - 在内存中搜索 "killed" 或 "eliminated"
   - 找到引用该字符串的代码

3. **设置断点**
   - 在字符串引用处设置断点
   - 击杀敌人，触发断点

4. **分析调用堆栈**
   - 查看谁调用了该函数
   - 找到上层事件处理函数

5. **Hook点**
   - 通常是类似 `CCSPlayer::Event_Killed` 的函数
   - 或 `CGameRules::PlayerKilled`

---

## 日志系统设计

### 结构化日志格式

```json
{
    "timestamp": "2025-06-15T12:34:56.789Z",
    "event": "kill",
    "data": {
        "round": 12,
        "time": 45.5,
        "attacker": {
            "name": "Player1",
            "steamid": "76561198...",
            "team": "CT",
            "weapon": "ak47",
            "position": [100.5, 200.3, 50.0],
            "aim": [pitch, yaw]
        },
        "victim": {
            "name": "Player2",
            "team": "T",
            "position": [150.2, 180.5, 50.0]
        },
        "shot": {
            "hitbox": "head",
            "damage": 100,
            "distance": 25.5,
            "moving": false,
            "in_air": false
        }
    }
}
```

### 日志类型

| 类型 | 描述 | 用途 |
|------|------|------|
| `kill` | 击杀事件 | 统计KD、分析击杀位置 |
| `shot` | 开枪事件 | 分析命中率、急停质量 |
| `movement` | 移动事件 | 分析走位模式 |
| `aim` | 瞄准事件 | 分析瞄准速度、平滑度 |
| `weapon` | 武器事件 | 武器切换、换弹时机 |
| `round` | 回合事件 | 回合经济、战术分析 |

---

## 数据分析用途

### 1. 个人能力分析
- **瞄准速度** - 从瞄准开始到开枪的时间
- **急停质量** - 停止移动后多久开枪
- **压枪控制** - 连射时的准星偏移
- **预瞄精度** - 准星与敌人出现位置的偏差

### 2. 对战分析
- **击杀位置热图** - 你在哪里击杀/被击杀
- **武器效率** - 每种武器的击杀/死亡比
- **经济效率** - 每美元伤害输出
- **回合贡献** - 胜利回合中的贡献度

### 3. AI训练数据
- 生成训练数据集
- 训练瞄准预测模型
- 训练走位决策模型

---

## 合规边界声明

### ✅ 允许的研究行为
1. **只读Hook** - 观察不修改
2. **本地数据分析** - 不传输到外部
3. **自我训练** - 提升自己的技能
4. **日志记录** - 分析自己的游戏行为

### 🚫 禁止的行为
1. **自动化操作** - 自动瞄准、射击、移动
2. **透视信息** - 获取本不应知道的信息
3. **数据修改** - 修改游戏内存
4. **外挂功能** - 任何给不公平优势的功能
5. **网络作弊** - 修改数据包、延迟攻击

---

## 您的注入+日志方案评估

### ✅ 优点
- **完整数据** - 可以获得比GSI更多的数据
- **实时性** - 毫秒级延迟
- **自定义** - 可以Hook任何感兴趣的行为
- **离线分析** - 生成详细的训练报告

### ⚠️ 风险
- **VAC风险** - 任何DLL注入都有风险
- **稳定性** - Hook可能导致游戏崩溃
- **版本依赖** - 游戏更新可能破坏Hook
- **开发难度** - 需要逆向工程技能

### 🎯 建议
1. **先从Level 1开始** - 验证架构可行性
2. **逐步添加Level 2** - 按需添加Hook
3. **始终只读** - 绝不修改游戏数据
4. **本地使用** - 不分享、不上传

---

## 实施建议

### 方案A: 保守方案 (推荐)
- GSI + 内存读取 + 控制台Hook
- 风险最低
- 数据足够训练分析

### 方案B: 平衡方案
- 增加输入Hook（急停分析）
- 增加渲染Hook（FPS监控）
- 中等风险，更多数据

### 方案C: 完整方案
- 添加事件Hook（击杀/伤害）
- 完整行为分析
- 需要更多逆向工程

---

## 下一步

**您希望选择哪个方案？**

A. **保守方案** - 完善Level 1，开始测试
B. **平衡方案** - 添加输入/渲染Hook
C. **完整方案** - 全部Hook实现
D. **先搜索资料** - 我帮您搜索CS2逆向分析资料

**或者您已有：**
- 特定的Hook点地址？
- 逆向分析资料？
- 特定的研究目标？

请告诉我，我相应调整开发方向。