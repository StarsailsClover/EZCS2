# EZCS2 构建指南

## 系统要求
- Windows 10/11
- C++17 兼容编译器
- CMake 3.20+

## 依赖准备
所有依赖已克隆到 `dependencies/` 目录:
- cs2-dumper (CS2偏移量)
- CS2_External (参考结构 - 仅合规部分)
- cpp-httplib (HTTP服务器)
- imgui (UI框架)

## 构建步骤

### 方法1: Visual Studio 2022 (推荐)
```bash
cd EZCS2
mkdir build
cd build
cmake .. -G "Visual Studio 17 2022" -A x64
cmake --build . --config Release
```

### 方法2: MinGW
```bash
cd EZCS2
mkdir build
cd build
cmake .. -G "MinGW Makefiles"
mingw32-make -j4
```

## 安装后配置
1. 复制 `config/gamestate_integration_ezcs2.cfg` 到:
   ```
   Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\cfg\
   ```

2. 启动CS2，然后运行EZCS2.exe

3. 按 **Insert** 切换悬浮窗

## 故障排除

### 问题: 找不到CS2进程
**解决**: 确保CS2正在运行，且EZCS2以管理员权限运行

### 问题: GSI无法接收数据
**解决**: 检查GSI配置文件是否正确放置，重启CS2

### 问题: 编译错误
**解决**: 
- 确保所有子模块已更新: `git submodule update --init --recursive`
- 检查CMake版本: `cmake --version` (需>=3.20)

## 项目结构
```
EZCS2/
├── src/
│   ├── core/          # 内存读取与数据采集
│   ├── gsi/           # GSI服务器
│   ├── training/      # 训练功能
│   ├── ui/            # ImGui悬浮窗
│   ├── mcp/           # MCP服务
│   └── main.cpp       # 主入口
├── config/            # 配置文件
├── build/             # 构建输出
└── dependencies/      # 第三方库
```

## 合规性验证
编译后运行前，请确认:
- ✅ 无敌方数据读取代码
- ✅ 无内存写入操作
- ✅ 无自动射击/瞄准逻辑
- ✅ 仅本地网络连接