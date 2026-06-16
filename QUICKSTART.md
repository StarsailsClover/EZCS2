# EZCS2 快速启动指南

## 🚀 一键启动

只需双击运行 `EZCS2.exe`，程序将自动完成：

```
1. ✅ 检查管理员权限
2. ✅ 部署GSI配置文件到CS2目录
3. ✅ 检查CS2安装
4. ✅ 自动启动CS2（如果未运行）
5. ✅ 等待CS2就绪
6. ✅ 启动EZCS2训练工具
```

---

## 📋 首次运行流程

### 1. 部署界面

首次运行时会显示部署进度：

```
[  5%] Checking administrator privileges...
[ 20%] Deploying GSI configuration...
[ 40%] Checking CS2 installation...
[ 70%] Starting CS2 via Steam...
[ 90%] CS2 is running.
[100%] Deployment complete!
```

### 2. 训练工具启动

部署完成后自动进入训练工具：

```
EZCS2 Training Tool v1.2
Features: Counter-Strafe | Preaim | Ballistic | AI Coach | Dashboard | SQLite
==========================================
GSI: http://localhost:3000
MCP: http://localhost:8080
Dashboard: http://localhost:8081
Ready! Insert=UI | End=Exit | F1=AI Coach
```

---

## ⌨️ 快捷键

| 按键 | 功能 |
|------|------|
| **Insert** | 切换悬浮窗显示/隐藏 |
| **End** | 退出程序 |
| **F1** | 切换AI教练开关 |

---

## 🌐 服务地址

| 服务 | 地址 | 用途 |
|------|------|------|
| GSI | `http://localhost:3000` | CS2数据接收 |
| MCP | `http://localhost:8080` | AI接口 |
| Dashboard | `http://localhost:8081` | 数据可视化 |

---

## 📁 自动部署内容

程序会自动完成以下部署：

### 1. GSI配置文件
自动复制到：
```
C:\Program Files (x86)\Steam\steamapps\common\
Counter-Strike Global Offensive\game\csgo\cfg\
    └── gamestate_integration_ezcs2.cfg
```

### 2. SQLite数据库
在工作目录创建：
```
ezcs2_data.db  # 训练数据持久化
```

### 3. 桌面快捷方式
可选创建桌面快捷方式（首次运行提示）

---

## 🔧 手动部署（备选）

如果自动部署失败，可以手动执行：

### 1. 复制GSI配置
```batch
copy config\gamestate_integration_ezcs2.cfg "C:\Program Files (x86)\Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\cfg\"
```

### 2. 以管理员运行
```batch
runas /user:Administrator EZCS2.exe
```

### 3. 先启动CS2
通过Steam正常启动CS2，然后运行EZCS2.exe

---

## 🐛 故障排除

### 问题：部署卡在"Starting CS2"
**解决：** 手动启动CS2后再运行EZCS2.exe

### 问题：GSI配置部署失败
**解决：**
1. 以管理员运行EZCS2.exe
2. 或手动复制config/gamestate_integration_ezcs2.cfg到CS2 cfg目录

### 问题：无法读取CS2内存
**解决：**
1. 确保以管理员运行
2. 确保CS2完全启动（进入主菜单）

### 问题：Web仪表盘无法访问
**解决：**
1. 检查端口8081是否被占用
2. 访问 http://127.0.0.1:8081 替代 localhost

---

## 🎯 功能模块

| 模块 | 说明 |
|------|------|
| **Counter-Strafe** | 急停质量检测与反馈 |
| **Preaim** | 预瞄点偏差分析 |
| **Ballistic** | 弹道可视化与控枪评分 |
| **AI Coach** | 智能训练建议 |
| **Dashboard** | Web数据可视化 |
| **SQLite** | 训练数据持久化 |

---

## 📊 数据存储

所有训练数据自动保存到SQLite数据库：

```sql
Sessions Table:
- id, start_time, end_time
- total_shots, perfect_stops, good_stops
- preaim_accuracy, cs_score
- kills, deaths, kdr

Shot Records Table:
- id, session_id, timestamp
- position, view_angles
- horizontal_speed, was_moving
- deviation, weapon_id
```

---

## ✅ 合规性确认

- ✅ 只读内存访问 (ReadProcessMemory)
- ✅ 仅本地玩家数据
- ✅ 无敌方信息读取
- ✅ 无自动化操作
- ✅ 仅本地网络服务
- ✅ 官方GSI协议
- ✅ 纯训练用途

---

## 📝 版本历史

### v1.2 - 当前版本
- 智能启动器（一键部署）
- AI教练助手
- 预瞄训练
- 弹道可视化
- Web仪表盘

### v1.0 - 基础版本
- 急停训练
- GSI集成
- ImGui悬浮窗
- MCP服务

---

## 🔗 链接

- **项目位置**: `C:\Users\Sails\Documents\Workspace\AgentWorkspace\EZCS2\`
- **构建脚本**: `build_simple.bat`
- **配置文件**: `config/`
- **数据文件**: `ezcs2_data.db`

---

## 💡 使用建议

1. **首次运行**：建议以管理员运行，确保部署成功
2. **日常使用**：双击EZCS2.exe即可，自动检测CS2状态
3. **数据查看**：浏览器访问 http://localhost:8081 查看历史数据
4. **AI教练**：按F1开启/关闭，获得实时训练建议

---

**EZCS2 - 让CS2训练更智能！**