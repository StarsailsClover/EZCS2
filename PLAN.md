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

### Phase 2 — D-S++ 评分引擎 + 数据源补全（已完成）
- [x] 设计 D-S++ 算法（基于事件级数据：opening kill 0.20 / clutch 0.20 / trade 0.15 / HS 0.15 / damage efficiency 0.15 / round impact 0.15 + 置信度）
- [x] 评级映射：S++(88+)/S(78+)/A(68+)/B(58+)/C(48+)/D(<48)，非 Valve 官方等级
- [x] GSI 协议限制确认：CS2 GSI 仅推送聚合统计（kills/deaths/round-level），不提供 per-kill 事件级数据；保留 `GSIServer.cpp` 中 `rating: null` + `rating_status: insufficient_event_data` 作为合规占位
- [x] 实现 Demo 解析器：`scripts/parse_demo.py` (demoparser2, MIT) + `src/parser/DemoParser.cpp` (CreateProcess subprocess 调用，分离 stdout/stderr，容错字段名)
- [x] 评分管线接入：`main.cpp` 持有 `RatingProviderState`（RatingEngine + DemoParser + MatchData 缓存 + mutex），`POST /api/rating/parse` 触发解析→评分→缓存，`GET /api/rating` 返回最新结果
- [x] 目标玩家自动识别：优先 GSI 当前 steamId，否则取 demo 中 kills 最多者
- [x] 修复 CMakeLists /O2 与 /RTC1 冲突（D8016）：Debug 配置用 /Od /RTC1，Release 用 /O2 /GS

### Phase 3 — 非 Prime Demo 生成（已完成）
- [x] 设计 EZCS2 自有 Replay 格式（.ezcs2.json），不伪造 .dem 二进制
- [x] ReplayRecorder 基于 GSI state-diff 重建伪事件级 MatchData
  - 数据源：CS2 官方 GSI 推送的 round_kills / round_killhs / round_totaldmg / round_win_team
  - 限制：仅本地玩家视角，无武器名 / 无受害者身份 / 无精确 tick
  - 产物：rounds + kills（伪）+ damages（聚合）+ players（本地）
- [x] RatingEngine 增加 `source` 字段（"demo" / "replay"）+ `rating_status: replay_based_low_fidelity`
  - Replay 来源置信度封顶 0.7（GSI 视角限制）
  - 文件：`src/recorder/ReplayRecorder.{hpp,cpp}`、`src/rating/RatingEngine.{hpp,cpp}`
- [x] WebDashboard 路由：`POST /api/replay/start` / `stop` / `parse` / `GET /api/replay/status` / `export`
- [x] main.cpp 主循环喂 GSI snapshot 给 ReplayRecorder + 接入评分管线
- [x] dashboard.html 增加 Replay 录制控制面板（开始/停止/停止并评分/导出 JSON）

### Phase 4 — 合法化功能扩展（来自 en1gma API 调研）

#### 4.1 Lua 沙盒脚本引擎（已完成）
- [x] 嵌入 Lua 5.4.7 源码（静态编译进 EZCS2_External，不引入二进制依赖）
- [x] LuaSandbox 实现：`src/script/LuaSandbox.{hpp,cpp}`
- [x] 白名单 API（参考 en1gma 🟢 列）：
  - `log(msg)` / `client.log(msg)`
  - `utils.random/clamp/lerp`
  - `filesystem.read/write/append/exists`（沙盒限定到 `scripts/lua/`，禁止 `..` / 盘符）
  - `client.add_event_callback(event, fn)`
  - `database.save(key, value)` / `database.load(key)`（持久化到 `scripts/lua/_state.json`）
- [x] 沙盒安全：移除 `package` / `io` / `debug` / `loadfile` / `dofile`；`os` 仅保留 `time/clock/date`
- [x] 事件回调系统：C++ 侧 GSI state-diff 触发 `map_load` / `round_start` / `round_end` / `player_hurt` / `player_death`
- [x] 脚本热加载：`.lua` 丢进 `scripts/lua/` 即生效；`POST /api/scripts/reload` 触发重载
- [x] 示例脚本：`scripts/lua/example.lua`（演示所有 API + 事件回调）
- [x] WebDashboard 路由：`GET /api/scripts/status` / `POST /api/scripts/reload`
- [x] dashboard.html 增加 Lua 脚本管理面板（已加载列表 + 重载按钮）

#### 4.2 后续工作（部分完成）

##### 已完成（本会话）
- [x] **CMake 配置对齐 project_memory 约束**：Debug 用 `/Od /RTC1`，Release 用 `/O2 /GS`，通过 generator expression 区分。修复 Internal DLL Debug 配置 D8016 错误（`/O2` 与 `/RTC1` 不兼容）。文件：`CMakeLists.txt`
- [x] **CounterStrafeTrainer 修复**：`speedSum` 从不累加导致 `averageSpeed` 永远是 0；`INSUFFICIENT` 质量分支未计入 `insufficientStops`。文件：`src/training/CounterStrafeTrainer.cpp`
- [x] **PreaimTrainer 真实化**：原 `update()` 是空实现（永远返回 deviation=0、accuracy=100）。改为基于 `viewAngles[0]`（pitch）做爆头线高度检测：
  - `|pitch| < 3°` PERFECT / `< 8°` GOOD / `< 15°` BAD / `≥ 15°` TERRIBLE
  - 200ms 节流避免每帧累加 `totalChecks`
  - 死亡时不计入统计
  - 修复 `resetStats` / `getStats` 漏字段。文件：`src/training/PreaimTrainer.cpp`
- [x] **AimDiagnosis 启用**：Internal DLL 主循环每 5 秒调用 `AimDiagnosis::Analyze(csStats, preaimStats, controlScore)`，ImGui 菜单新增 `Aim Diagnosis` 折叠块显示 summary / weaknesses / strengths / advice。文件：`src/core/dllmain.cpp`、`src/training/AimDiagnosis.hpp`（已有，原本未编译未使用）
- [x] 构建验证：Internal DLL Debug + Release、External EXE Release 三个配置全部通过

##### 未完成（下一阶段）
- [ ] 声音感知训练（小地图可视化游戏音效）—— 需要 CS2 游戏音效数据源（GSI 不推送音频事件，路径待定）
- [ ] Crosshair Placement 训练 —— 需要玩家视角 + 接敌角度（PreaimTrainer 当前仅做爆头线 pitch 检测，未做 yaw 接敌角度对齐判定，后续需配合点位库）
- [ ] 移动训练（bhop 时机、strafe 优化）—— 需要离线练习模式接入 + 落地/起跳事件源
- [ ] Demo 回放可视化（弹道/轨迹标注）—— 需要 `render.*` / `trace.*` 等价物，依赖 Internal DLL 渲染 hook；用户暂无 .dem 文件可验证
- [ ] PreaimTrainer 点位库：dust2/mirage/inferno 常见预瞄点 + yaw 对齐判定（当前仅 pitch 维度）
- [ ] PlayerData.cpp 偏移治理：`EntityOffsets` / `WeaponOffsets` 私自维护旧偏移与 `cs2_dumper::offsets` 混用（project_memory 已记教训），需统一到自动同步的 offsets.hpp

##### 合规边界说明
- AimDiagnosis / CounterStrafe / Preaim 三个训练器均依赖 `PlayerDataCollector` 读取本地玩家内存（速度、viewAngles、isFiring 等），CS2 GSI 不推送这些字段
- 这些训练模块定位为**授权离线训练组件**（对齐 project_memory 约束：Internal 只定位为授权离线训练组件），仅在内置 ImGui 菜单显示诊断结果，不参与 D-S++ 评分管线（评分触发仍为用户主动提交 .dem 文件）

### Phase 5 — 孤儿代码清理 + 架构对齐
- 评估 `src/launcher/*`、`src/exe/*`、`src/dll/*`、`src/common/shared_memory.cpp`：删除还是止血复活
- 统一入口（main.cpp vs Launcher vs exe/main_cli）
- 清理重复 .md 文档（SOUL/USER/ARCHITECTURE/FINAL_SUMMARY/HANDOFF/PROJECT_AUDIT/...）

## 当前会话执行清单（Phase 2）

- [x] RatingEngine.hpp/cpp: 6 组件 D-S++ 算法 + 置信度 + JSON 序列化
- [x] scripts/parse_demo.py: demoparser2 解析 player_death/player_hurt/round_start/round_end → MatchData JSON
- [x] DemoParser.hpp/cpp: CreateProcess subprocess 调用 Python 脚本，分离 stdout/stderr，容错字段名映射
- [x] CMakeLists: 加入 RatingEngine.cpp + DemoParser.cpp，修复 /O2 vs /RTC1 (D8016)
- [x] WebDashboard: 新增 setDemoParseProvider + POST /api/rating/parse 路由
- [x] main.cpp: 接入 RatingProviderState（缓存 + mutex + 评分管线）
- [x] 构建验证：EZCS2_External.exe 编译通过
- [x] Git 提交（无 Emoji）

## Phase 2 已知后续工作（不在本次范围）

- [ ] demoparser2 字段名验证：当前脚本对 attacker_steamid/victim_steamid/headshot 等字段名做了多版本容错，实际跑通后可能需要按 demoparser2 实际版本调整
- [ ] Demo 坐标采集：当前 KillEvent.attackerX/Y/Z 留 0（demoparser 默认不输出坐标），需 `parse_ticks` 配合 player_death tick 取位置
- [ ] Round winner team 枚举值验证：CS2 demoparser 中 winner 字段含义需实测
- [ ] 自动 Demo 路径检测：CS2 默认 Demo 存放目录（`...\game\csgo\replays\`）可加入 UI 选择器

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