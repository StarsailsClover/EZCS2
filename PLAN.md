# EZCS2 扩展与完善路线图

> 起始：2026-07-17。基于产品定位"降低新手入门门槛的非作弊辅助 + 竞技平台级数据采集与评分系统（D-S++ 等级）"。
> 硬约束（来自 project_memory）：
> - 优先使用 GSI、Demo 和官方 API；Internal 只定位为授权离线训练组件
> - 不把自有评分称为 HLTV、FACEIT 或 Leetify Rating，不把 D–S++ 标为 Valve 官方等级
> - 注入器隐藏模式不能作为产品合规性或架构安全性的依据
> - GSI 只监听 127.0.0.1
> - 缺少事件级数据时明确返回 `rating: null` 及 `rating_status: insufficient_event_data`

## 现状盘点（2026-07-17）

| 维度 | 状态 | 关键文件 |
|---|---|---|
| D-S++ 评分引擎 | 0% 实现，仅 `GSIServer.cpp:202-203` 的 insufficient_data 占位 | `src/gsi/GSIServer.cpp` |
| GSI 接收 | 188 行实现，能解析聚合数据；**缺事件级数据**（per-kill/damage/round） | `src/gsi/GSIServer.{cpp,hpp}` |
| Demo 解析器 | 完全不存在 | — |
| 训练模块 | CounterStrafe 88行 / Preaim 54行 / Ballistic 94行 / AICoach 49行（体量小） | `src/training/*` |
| AimDiagnosis | 60 行头文件，**未编译未使用** | `src/training/AimDiagnosis.hpp` |
| MCPService | 139 行，能跑 | `src/mcp/MCPService.{cpp,hpp}` |
| DatabaseManager | 69 行，schema 完整（TrainingSession/ShotRecord） | `src/core/DatabaseManager.{cpp,hpp}` |
| WebDashboard | 123+60 行**已写但未接入 CMakeLists**，HTML 回退到占位 | `src/web/WebDashboard.{cpp,hpp}` |
| UIManager (External overlay) | 376 行简单 HUD（分数+训练状态+消息） | `src/ui/UIManager.cpp` |
| main.cpp (External EXE) | 只启动 GSI+CounterStrafe+UIManager+MCP；**未启动** WebDashboard/Database/Preaim/Ballistic/AICoach | `src/main.cpp` |
| 孤儿代码 | launcher(557)/exe(614)/dll_hook(335)/dll_analysis(438)/shared_memory(306) 均未编译 | `src/{launcher,exe,dll,common/shared_memory}/*` |

## 路线图（分阶段）

### Phase 1 — GUI 重做 + 数据读取与显示（当前会话优先）

**目标**：让 WebDashboard 在 http://127.0.0.1:8081 跑起来，Apple-style 设计，接真实数据，诚实显示（无 MockData）。

1. **接线 CMakeLists**：把 `src/web/WebDashboard.cpp` 加进 `EZCS2_External` target（DatabaseManager.cpp 已在）
2. **接线 main.cpp**：实例化 `DatabaseManager`（`ezcs2_data.db`）+ `WebDashboard`（port 8081），wire providers：
   - `sessionProvider` ← `dbManager.getSessions()`
   - `shotProvider` ← `dbManager.getShots(sessionId)`
   - `statsProvider` ← 真实 JSON（GSI snapshot + 训练统计 + rating 占位）
3. **扩展 WebDashboard 路由**：新增 `GET /api/shots/:id`、`GET /api/rating`、`GET /api/live`（GSI 实时）
4. **创建 `assets/dashboard.html`**：
   - Apple-style 设计（SF Pro 系统字体栈、柔和阴影、圆角、留白）
   - **不用卡片式布局**（用户偏好）——改用分段列表/表格
   - 诚实显示：rating 为 null 时优雅展示 "Insufficient event data — 需要 Demo 或事件级 GSI"，不隐藏
   - 区块：Welcome / Live Match (GSI) / Training Stats / Session History / Shot Analysis / Rating (D-S++)
   - Material 3 配色点缀
   - 自动刷新（SSE 或轮询）
5. **构建 + 验证编译**

### Phase 2 — D-S++ 评分引擎 + 数据源补全
- 设计 D-S++ 算法（基于事件级数据：opening kills、clutch、trade、headshot%、damage efficiency、round impact）
- 扩展 GSI 解析捕获事件级数据（per-kill weapon/distance/HS/opening/clutch）
- 实现 Demo 解析器（集成 demoparser 或自研 .dem parser）
- 接入评分到 `GSIServer` 的 `rating` 字段，替换 `nullptr` 占位

### Phase 3 — 非 Prime Demo 生成
- 本地录制游戏状态（GSI 高频采样 + 内存读取得玩家视角/武器/位置）→ 重建 .dem 兼容格式
- 或：录制 EZCS2 自有 replay 格式 + 转换工具
- 用途：非 Prime 玩家也能拿事件级数据用于评分

### Phase 4 — 合法化功能扩展（来自 en1gma API 调研）
- **EZCS2 Lua 脚本 API**（沙盒限定合法数据源）：GSI 事件回调 / Demo 数据访问 / 离线训练绘图 / 文件 I/O
- **声音感知训练**（小地图可视化游戏音效）— 来自 en1gma `client.*` 事件 + `render.*`
- **瞄准诊断**（启用 `AimDiagnosis.hpp`，接入 BallisticVisualizer）
- **Crosshair Placement 训练**（测量准星相对接敌角度的位置）
- **移动训练**（仅离线练习模式：bhop 时机、strafe 优化）
- **Demo 回放可视化**（`render.*`+`particles.*`+`trace.*` 等价物：赛后弹道/轨迹标注）

### Phase 5 — 孤儿代码清理 + 架构对齐
- 评估 `src/launcher/*`、`src/exe/*`、`src/dll/*`、`src/common/shared_memory.cpp`：删除还是止血复活
- 统一入口（main.cpp vs Launcher vs exe/main_cli）
- 清理重复 .md 文档（SOUL/USER/ARCHITECTURE/FINAL_SUMMARY/HANDOFF/PROJECT_AUDIT/...）

## 当前会话执行清单（Phase 1）

- [ ] CMakeLists.txt: 把 WebDashboard.cpp 加进 EZCS2_External
- [ ] main.cpp: 实例化 DatabaseManager + WebDashboard，wire providers，启动 8081
- [ ] WebDashboard.cpp: 新增 /api/shots/:id、/api/rating、/api/live 路由
- [ ] assets/dashboard.html: Apple-style 完整前端
- [ ] 构建验证
- [ ] Git 提交（无 Emoji，按用户规范）

## en1gma Lua API 合法化参考（Phase 4 依据）

> 来源：<https://en1gma.gitbook.io/lua-api/getting-started/reference>（2026-07-17 实地抓取，非缓存）
> 原则：只借鉴"设计模式"与"不依赖作弊内存读取的纯本地能力"，不照搬任何线上对局中的内存/命令/材质操作。

### 🔴 不实现（纯作弊功能，永久排除）

| en1gma 命名空间 | 关键函数 | 排除理由 |
|---|---|---|
| `cache.*` | `get_entity` / `snap:box/bar/bones` | ESP 快照，直接绘制屏幕玩家方框/血条/骨骼 |
| `cmd.*` | `set_view_angles` / `set_forwardmove` / `tap_button` / `add_subtick` | CreateMove user command 修改，aimbot/triggerbot 核心 |
| `material.*` | `create` / `create_default/flat/glow/hologram` / `set_color` | chams 透视贴图材质 |
| `skin.*` | `get_paint_kits` / `get_agents` / `precache_model` | 换肤/换模型 |
| `interface.*` / `panorama.*` | `engine_client` / `entity_system` / `run_script` | 裸接口指针，绕过沙盒 |
| `memory.*` | `find_pattern` / `read_*` / `write_*` / `call` / `call_vfunc` | pattern scan + 内存读写 + 原生调用 |
| `schema.*` | `get_offset` / `read_*` / `write_*` | 运行时 netvar/schema 偏移读写 |
| 回调 `on_chams` / `on_override_view` | — | 透视材质注入、视角篡改 |

### 🟡 仅限 Internal 授权离线训练 + Demo 回放分析（不在线上对局启用）

| en1gma 命名空间 | 关键函数 | EZCS2 合法用途 |
|---|---|---|
| `render.*` | `line/rect/circle/triangle/text/w2s/circle_3d/load_image` | 训练 HUD 绘图 + Demo 回放弹道/轨迹标注 |
| `entitylist.*` | `get_local_player` / `get_players` / `Player:get_origin/velocity/view_angles` | **仅 Demo 回放**：从 Demo 数据重建实体，不读线上内存 |
| `trace.*` | `line` / `visible` / `get_point_contents` | Demo 回放视线/穿透分析（赛后复盘） |
| `particle.*` | `create` / `create_tracer` | Demo 回放弹道粒子可视化 |
| `imgui.*` | `begin/button/slider/combo/table` | Internal 离线训练菜单（与 External WebDashboard 并存） |

### 🟢 合法可参考（不依赖作弊内存读取，可直接借鉴）

| en1gma 命名空间 | 关键函数 | EZCS2 对应实现 |
|---|---|---|
| `client.*` | `set_callback` / `add_event_callback` / `log` | 事件回调注册模式 → EZCS2 Lua 沙盒用 GSI state-diff 模拟 player_hurt/round_end 事件 |
| 生命周期回调 | `on_map_load` / `on_map_shutdown` / `on_unload` | 映射到 GSI map.round_phase 变化 + 脚本卸载 |
| `engine.*` | `is_in_game` / `get_level_name` / `chat_print` | 由 GSI snapshot 替代（provider 已经在做） |
| `globals.*` | `curtime` / `tickrate` / `frametime` | 本地时钟 + GSI provider 时间戳 |
| `cvar.*` | `get_int/float/string` / `set_callback` | 由 CFG 文件 + GSI 替代，不直接读游戏 cvar |
| `input.*` | `is_key_down` / `get_cursor_pos` / `MOUSE1..5` / `VK 常量` | 仅监听本地输入（External 已有 WndProc，可暴露给脚本） |
| `filesystem.*` | `read` / `write` / `append` / `exists`（沙盒到 scripts 目录） | EZCS2 Lua 沙盒同样限制到 scripts/ 目录 |
| `sound.*` | `play` / `stop` / `set_volume` | 训练提示音（急停命中/预瞄偏离反馈） |
| `utils.*` | `random` / `clamp` / `lerp` / `calc_angle` / `get_fov` / `dist_to` | 纯数学工具，直接复刻 |
| `database.*` / `json.*` | `save` / `load` | 脚本配置 JSON 持久化 |
| `ui.*` / `menu.*` | `ui.create` / `g:checkbox/slider/combo` / `menu.is_open` | External 端用 WebDashboard 控件等价物；Internal 保留原生菜单 |
| `common.*` | `get_date` / `get_map_data` | 工具函数 |
| 数据类型 | `vec2` / `vec3` / `color` / `GameEvent` / `timer` | 直接复刻为 Lua 绑定类型 |

### Phase 4 关键设计借鉴（来自 en1gma 沙盒模型）

1. **脚本即文件**：`.lua` 丢进 scripts/ 目录即生效，无需重启。EZCS2 Lua 沙盒应同样支持热加载。
2. **事件回调而非轮询**：`client.add_event_callback("player_hurt", fn)` 模式优于脚本自己 diff GSI。EZCS2 在 GSI server 层做 state-diff，向脚本推送 `on_player_hurt` / `on_round_end` / `on_map_load` 等事件。
3. **沙盒文件 I/O**：限定到 scripts/ 子目录，禁止绝对路径，防止脚本读写任意文件。
4. **双 UI 轨**：ImGui（Internal 离线训练）+ 原生菜单（en1gma 模式）+ WebDashboard（External HTML）—— EZCS2 保留 ImGui + Web 两轨即可。
5. **不暴露任何内存/schema/接口指针**：EZCS2 Lua 沙盒白名单只包含 🟢 列函数，🟡 列仅在 Internal+Demo 回放上下文激活。