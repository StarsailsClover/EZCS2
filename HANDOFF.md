# EZCS2 项目交接文档

## 📋 项目概述

**项目名称**: EZCS2 (EZ CS2 Training Tool)  
**当前版本**: v2.0 (DLL + EXE 分离架构)  
**状态**: 编译中，存在错误需要修复

---

## 🏗️ 架构设计

### 三目标架构 (CMakeLists.txt已配置)

1. **EZCS2_External.exe** - 外部进程
   - 职责: MCP服务、HTTP Dashboard、CLI控制台、SQLite存储
   - 位置: `src/main.cpp`, `src/exe/`
   - 安全: 不在CS2进程内，不会被VAC检测

2. **EZCS2_Internal.dll** - 注入DLL
   - 职责: DX11 Hook、游戏内UI、内存读取、训练逻辑
   - 位置: `src/core/dllmain.cpp`
   - 风险: 需要注入，有VAC风险

3. **EZCS2_DebugProbe.dll** - 调试探针
   - 职责: 模块枚举、窗口检测、心跳监控
   - 位置: `src/debug/EZCS2_DebugProbe.cpp`

4. **EZCS2_Analyzer.dll** - 分析DLL (新增)
   - 职责: 纯数据记录，无Hook
   - 位置: `src/dll/dll_analysis.cpp`

---

## 📁 项目结构

```
EZCS2/
├── CMakeLists.txt          # 多目标构建配置
├── src/
│   ├── main.cpp            # EXE入口
│   ├── core/
│   │   ├── dllmain.cpp     # DLL入口 (Internal)
│   │   ├── PlayerData.cpp/hpp
│   │   └── DatabaseManager.cpp/hpp
│   ├── utils/
│   │   └── MemoryReader.cpp/hpp
│   ├── gsi/
│   │   └── GSIServer.cpp/hpp
│   ├── training/
│   │   ├── CounterStrafeTrainer.cpp/hpp
│   │   ├── PreaimTrainer.cpp/hpp
│   │   ├── BallisticVisualizer.cpp/hpp
│   │   └── AICoach.cpp/hpp
│   ├── ui/
│   │   └── UIManager.cpp/hpp
│   ├── mcp/
│   │   └── MCPService.cpp/hpp
│   ├── web/
│   │   └── WebDashboard.cpp/hpp
│   ├── hook/
│   │   ├── IRenderHook.hpp
│   │   ├── RenderHook_Generic.cpp/hpp  (MinHook)
│   │   └── HookFactory.cpp
│   ├── debug/
│   │   └── EZCS2_DebugProbe.cpp
│   ├── dll/
│   │   ├── dll_analysis.cpp  # 分析版DLL
│   │   └── dll_hook.cpp
│   ├── exe/
│   │   ├── main_exe.cpp
│   │   └── main_cli.cpp
│   └── common/
│       └── shared_memory.hpp/cpp
├── dependencies/
│   ├── MinHook/          # Hook库 (已就绪)
│   ├── cpp-httplib/      # HTTP服务
│   ├── imgui/            # UI框架
│   ├── nlohmann-json/    # JSON处理
│   └── sqlite3/          # 数据库
├── include/
│   └── offsets.hpp       # CS2偏移量
└── config/
    └── gamestate_integration_ezcs2.cfg
```

---

## 🔧 当前编译状态

### 最后编译错误 (2026-06-17)

**错误文件:**
1. `src/training/BallisticVisualizer.cpp` - 语法错误
2. `src/training/AICoach.cpp` - 字符串字面量换行
3. `src/core/DatabaseManager.cpp` - SQL语法错误
4. `src/core/dllmain.cpp` - 存储类重复定义

**状态**: 编译失败，需要修复上述错误

---

## 🚀 待完成任务

### 优先级 P0 (必须完成)

1. **修复编译错误**
   - [ ] 修复 BallisticVisualizer.cpp 语法错误
   - [ ] 修复 AICoach.cpp 字符串问题
   - [ ] 修复 DatabaseManager.cpp SQL语法
   - [ ] 修复 dllmain.cpp 存储类冲突

2. **验证三目标构建**
   ```batch
   cd EZCS2\build
   cmake --build . --config Release
   ```
   - 应生成: EZCS2_External.exe, EZCS2_Internal.dll, EZCS2_DebugProbe.dll, EZCS2_Analyzer.dll

### 优先级 P1 (重要)

3. **MinHook集成测试**
   - 验证 HookFactory.cpp 能正确创建Hook
   - 测试 DX11 Present Hook

4. **共享内存通信**
   - 测试 DLL <-> EXE 通信
   - 验证数据同步

5. **Debug探针功能**
   - 测试模块枚举
   - 测试心跳监控

### 优先级 P2 (功能完善)

6. **分析DLL (EZCS2_Analyzer.dll)**
   - 完善特征码扫描
   - 添加更多行为Hook
   - 优化日志输出

7. **EXE CLI界面**
   - 完善命令行交互
   - 添加更多调试命令

8. **AI集成**
   - 连接AI模型
   - 实现智能建议

---

## 🛠️ 关键技术点

### 1. MinHook使用
```cpp
// 已配置在 CMakeLists.txt
set(MINHOOK_SOURCES
    dependencies/MinHook/src/buffer.c
    dependencies/MinHook/src/hook.c
    dependencies/MinHook/src/trampoline.c
    dependencies/MinHook/src/hde/hde32.c
    dependencies/MinHook/src/hde/hde64.c
)
```

### 2. DX11 Hook流程
```cpp
// 1. 获取SwapChain (通过IDXGISwapChain)
// 2. Hook Present函数
// 3. 在Present中渲染ImGui
// 4. 调用原Present
```

### 3. 共享内存协议
```cpp
// src/common/shared_memory.hpp
struct SharedMemory {
    std::atomic<uint32_t> dllSequence;
    std::atomic<uint32_t> exeSequence;
    GameData gameData;
    ConfigData configData;
    AIAdvice aiAdvice;
};
```

---

## 📝 给下一个Agent的建议

### 1. 先修复编译
- 逐个修复编译错误
- 从第一个错误开始
- 每次修复后重新编译验证

### 2. 测试策略
- 先编译 External (最简单)
- 再编译 Analyzer (无Hook)
- 最后编译 Internal (含Hook)

### 3. 调试方法
- 使用 Visual Studio 2022/2026
- 设置断点调试
- 查看输出窗口错误信息

### 4. 关键文件
- `CMakeLists.txt` - 构建配置
- `src/core/dllmain.cpp` - DLL主逻辑
- `src/hook/RenderHook_Generic.cpp` - Hook实现
- `src/common/shared_memory.cpp` - IPC通信

---

## ⚠️ 注意事项

1. **VAC风险**: 任何DLL注入都有风险，仅用于学习研究
2. **游戏更新**: CS2更新可能破坏Hook，需要更新特征码
3. **仅本地使用**: 不要分享、不上传、不联机使用
4. **备份代码**: 修改前建议备份

---

## 📞 联系与资源

- **MinHook文档**: https://github.com/TsudaKageyu/minhook
- **ImGui文档**: https://github.com/ocornut/imgui
- **CS2偏移**: 需自行更新 (cs2-dumper)

---

**文档创建时间**: 2026-06-17  
**最后编译时间**: 2026-06-17 23:55  
**下一步**: 修复编译错误 → 测试构建 → 功能验证
