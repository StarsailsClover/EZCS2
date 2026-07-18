// EZCS2 External Module - Main Entry Point
// Features: GSI Server, Data Collection, MCP Service, File Logging

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <iostream>
#include <fstream>
#include <string>
#include <thread>
#include <chrono>
#include <atomic>

#include <nlohmann/json.hpp>

#include <sstream>

#include "core/PlayerData.hpp"
#include "utils/MemoryReader.hpp"
#include "gsi/GSIServer.hpp"
#include "training/CounterStrafeTrainer.hpp"
#include "ui/UIManager.hpp"
#include "mcp/MCPService.hpp"
#include "core/DatabaseManager.hpp"
#include "web/WebDashboard.hpp"
#include "rating/RatingEngine.hpp"
#include "parser/DemoParser.hpp"
#include "recorder/ReplayRecorder.hpp"
#include "script/LuaSandbox.hpp"
#include "common/Logger.hpp"
#include "common/CommandLineArgs.hpp"
#include <mutex>

using namespace ezcs2;

// Global exit flag
std::atomic<bool> g_running{false};

// 获取 EXE 所在目录（用于定位 scripts/lua/ 和 scripts/parse_demo.py）
static std::string getExeDir() {
    char path[MAX_PATH] = {};
    HMODULE hm = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&getExeDir), &hm) && hm) {
        GetModuleFileNameA(hm, path, MAX_PATH);
        std::string s(path);
        size_t pos = s.find_last_of("\\/");
        return (pos != std::string::npos) ? s.substr(0, pos) : s;
    }
    return ".";
}

// Hotkey listener thread
void HotkeyThread(UIManager* ui) {
    LOG_INFO("Hotkey thread started");
    while (g_running) {
        // Insert - Toggle UI visibility
        if (GetAsyncKeyState(VK_INSERT) & 1) {
            bool visible = ui->isVisible();
            ui->setVisible(!visible);
            LOG_INFO("UI visibility toggled: " + std::string(visible ? "off" : "on"));
        }
        // End - Exit program
        if (GetAsyncKeyState(VK_END) & 0x8000) {
            LOG_INFO("Exit hotkey pressed");
            g_running = false;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    LOG_INFO("Hotkey thread stopped");
}

int main(int argc, char* argv[]) {
    // Parse command line arguments
    CommandLineArgs args;
    args.Parse(argc, argv);
    
    if (args.HasArg("--help")) {
        std::cout << args.GetHelp() << std::endl;
        return 0;
    }
    
    // Initialize logger
    std::string moduleName = args.GetModuleName();
    if (moduleName.empty()) moduleName = "External";
    std::string logDir = args.GetLogDirectory();
    
    if (!LOG_INIT(moduleName, logDir)) {
        std::cerr << "Failed to initialize logger" << std::endl;
        return 1;
    }
    
    LOG_INFO("========================================");
    LOG_INFO("EZCS2 External Module Starting");
    LOG_INFO("Version: 2.0.0");
    LOG_INFO("Log Level: " + args.GetLogLevel());
    LOG_INFO("========================================");

    // Component initialization
    GSIServer gsiServer;
    PlayerDataCollector dataCollector;
    CounterStrafeTrainer csTrainer;
    UIManager uiManager;
    MCPService mcpService;
    DatabaseManager dbManager;
    WebDashboard dashboard;

    // 1. Start GSI Server
    LOG_INFO("Initializing GSI Server on port 3000...");
    if (!gsiServer.start(3000)) {
        LOG_ERROR("Failed to start GSI Server on port 3000");
        LOG_SHUTDOWN();
        return 1;
    }
    LOG_INFO("GSI Server started successfully on port 3000");

    // 2. Data collection
    LOG_INFO("Starting data collector...");
    dataCollector.start();
    csTrainer.initialize(&dataCollector);
    csTrainer.setEnabled(true);
    LOG_INFO("Data collector and CounterStrafe trainer initialized");

    // 3. UI Setup (must start after CS2 for proper overlay)
    LOG_INFO("Waiting for CS2 window...");
    HWND cs2Hwnd = nullptr;
    for (int i = 0; i < 30 && !cs2Hwnd; i++) {
        cs2Hwnd = FindWindowA("SDL_app", "Counter-Strike 2");
        if (!cs2Hwnd) {
            cs2Hwnd = FindWindowA(NULL, "Counter-Strike 2");
        }
        if (!cs2Hwnd) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
    
    if (!cs2Hwnd) {
        LOG_WARNING("CS2 window not found, UI overlay may not work correctly");
    } else {
        LOG_INFO("CS2 window found");
    }

    // 4. Initialize UI Manager
    LOG_INFO("Initializing UI Manager...");
    if (!uiManager.initialize(cs2Hwnd)) {
        LOG_ERROR("Failed to initialize UI Manager");
        // Continue without UI - core functions still work
    } else {
        LOG_INFO("UI Manager initialized");
    }

    // 5. MCP Service for AI integration
    LOG_INFO("Initializing MCP Service on port 8080...");
    mcpService.setGameStateProvider([&gsiServer]() -> std::string {
        return gsiServer.getCompetitiveSnapshotJson();
    });
    mcpService.setTrainingStatsProvider([]() -> std::string {
        // Return training stats as JSON
        return "{\"status\":\"active\"}";
    });
    
    if (!mcpService.start(8080)) {
        LOG_WARNING("Failed to start MCP Service on port 8080");
    } else {
        LOG_INFO("MCP Service started on port 8080");
    }

    // 6. Database (持久化训练会话与射击记录)
    LOG_INFO("Initializing database (ezcs2_data.db)...");
    if (!dbManager.initialize("ezcs2_data.db")) {
        LOG_WARNING("Failed to initialize database; training history will not persist");
    } else {
        LOG_INFO("Database initialized");
    }

    // 7. Web Dashboard on 127.0.0.1:8081 (合规：仅本地)
    LOG_INFO("Initializing Web Dashboard on port 8081...");

    // D-S++ 评分状态：缓存最近一次 Demo 解析的 MatchData + 计算结果
    // GSI 只能提供聚合统计，无法满足 D-S++ 所需的事件级数据（每发击杀的武器/HS/opening/clutch）。
    // 因此评分管线设计为：用户主动 POST /api/rating/parse 提交 .dem → DemoParser 解析为 MatchData
    // → RatingEngine.calculate → 缓存 → /api/rating 返回最新结果
    struct RatingProviderState {
        RatingEngine engine;
        DemoParser parser;
        MatchData cachedMatch;
        std::string playerSteamId;
        std::mutex mutex;
        bool hasValidMatch = false;
    };
    RatingProviderState ratingState;

    // Phase 3: Replay Recorder — 非 Prime 玩家通过 GSI state-diff 重建事件级数据
    ReplayRecorder replayRecorder;

    // Phase 4: Lua Sandbox — 加载 scripts/lua/*.lua 脚本，提供白名单 API + 事件回调
    LuaSandbox luaSandbox;
    std::string luaScriptsDir = getExeDir() + "\\scripts\\lua";
    if (luaSandbox.initialize(luaScriptsDir)) {
        luaSandbox.loadAllScripts();
    } else {
        LOG_WARNING("LuaSandbox initialize failed; scripts disabled");
    }

    // GSI state-diff 状态（用于触发 Lua 事件回调）
    struct GsiEventState {
        bool hasPrev = false;
        std::string prevMapName;
        int prevRoundNumber = 0;
        std::string prevRoundPhase;
        int prevRoundKills = 0;
        int prevRoundDamage = 0;
    };
    GsiEventState gsiEventState;

    // 实时 GSI 快照
    dashboard.setLiveProvider([&gsiServer]() -> std::string {
        return gsiServer.getCompetitiveSnapshotJson();
    });
    // 评分：返回缓存状态；无 Demo 时诚实返回 insufficient_event_data
    dashboard.setRatingProvider([&ratingState]() -> std::string {
        std::lock_guard<std::mutex> lock(ratingState.mutex);
        if (!ratingState.hasValidMatch) {
            return "{\"rating\":null,\"rating_status\":\"insufficient_event_data\","
                   "\"explanation\":\"当前 GSI 仅提供聚合统计。D-S++ 评分需要事件级数据"
                   "（每发击杀的武器/距离/爆头/opening kill/clutch 等）。"
                   "请通过 POST /api/rating/parse 提交 .dem 文件触发解析。\"}";
        }
        RatingResult result = ratingState.engine.calculate(ratingState.cachedMatch, ratingState.playerSteamId);
        return result.toJson();
    });
    // Demo 解析触发器：解析 + 标记 opening kills + 评分 + 缓存
    dashboard.setDemoParseProvider([&ratingState, &gsiServer](const std::string& demoPath) -> std::string {
        MatchData newMatch;
        std::string err = ratingState.parser.parseToJsonError(demoPath, newMatch);
        if (!err.empty()) {
            return err;
        }
        RatingEngine::markOpeningKills(newMatch);

        // 目标玩家：优先 GSI 当前 steamId，否则取 demo 中 kills 最多者
        std::string targetSteam = gsiServer.getCompetitiveSnapshot().steamId;
        if (targetSteam.empty() && !newMatch.players.empty()) {
            const PlayerInfo* best = &newMatch.players[0];
            for (const auto& p : newMatch.players) {
                if (p.kills > best->kills) best = &p;
            }
            targetSteam = best->steamId;
        }

        RatingResult result = ratingState.engine.calculate(newMatch, targetSteam);
        std::string json = result.toJson();
        {
            std::lock_guard<std::mutex> lock(ratingState.mutex);
            ratingState.cachedMatch = std::move(newMatch);
            ratingState.playerSteamId = targetSteam;
            ratingState.hasValidMatch = result.valid;
        }
        return json;
    });
    // Phase 3: Replay 控制 — start / stop / status / parse / export
    // 数据流：start -> feedSnapshot(主循环) -> stop/parse -> 评分 -> 缓存
    dashboard.setReplayControlProvider(
        [&replayRecorder, &ratingState, &gsiServer]
        (const std::string& action, const std::string& body) -> std::string {
        if (action == "start") {
            std::string label;
            try {
                auto j = nlohmann::json::parse(body.empty() ? "{}" : body);
                label = j.value("label", "");
            } catch (...) {}
            replayRecorder.startRecording(label);
            return replayRecorder.statusJson();
        }
        if (action == "stop") {
            replayRecorder.stopRecording();
            return replayRecorder.statusJson();
        }
        if (action == "status") {
            return replayRecorder.statusJson();
        }
        if (action == "export") {
            return replayRecorder.exportToJson();
        }
        if (action == "parse") {
            // 停止录制 -> 导出 MatchData -> 评分 -> 缓存
            replayRecorder.stopRecording();
            MatchData replayMatch;
            std::string err = replayRecorder.exportToMatchData(replayMatch);
            if (!err.empty()) {
                std::ostringstream oss;
                oss << "{\"rating\":null,\"rating_status\":\"insufficient_event_data\","
                    << "\"source\":\"replay\",\"parse_status\":\"" << err << "\","
                    << "\"explanation\":\"Replay 导出失败：" << err << "\"}";
                return oss.str();
            }
            RatingEngine::markOpeningKills(replayMatch);
            // 目标玩家：优先 GSI 当前 steamId，否则取 replay 中本地玩家
            std::string targetSteam = gsiServer.getCompetitiveSnapshot().steamId;
            if (targetSteam.empty() && !replayMatch.players.empty()) {
                targetSteam = replayMatch.players[0].steamId;
            }
            RatingResult result = ratingState.engine.calculate(replayMatch, targetSteam);
            std::string json = result.toJson();
            {
                std::lock_guard<std::mutex> lock(ratingState.mutex);
                ratingState.cachedMatch = std::move(replayMatch);
                ratingState.playerSteamId = targetSteam;
                ratingState.hasValidMatch = result.valid;
            }
            return json;
        }
        return std::string("{\"error\":\"unknown_action\",\"action\":\"") + action + "\"}";
    });
    // Phase 4: Lua 脚本控制 — status / reload
    dashboard.setScriptControlProvider(
        [&luaSandbox](const std::string& action) -> std::string {
        if (action == "status") {
            return luaSandbox.statusJson();
        }
        if (action == "reload") {
            int n = luaSandbox.reload();
            nlohmann::json j;
            j["reloaded"] = n;
            j["status"] = luaSandbox.statusJson();
            return j.dump();
        }
        return std::string("{\"error\":\"unknown_action\",\"action\":\"") + action + "\"}";
    });
    // 综合统计：DB 摘要 + CounterStrafe 实时
    dashboard.setStatsProvider([&dbManager, &csTrainer]() -> std::string {
        nlohmann::json j;
        TrainingSession summary = dbManager.getStatsSummary();
        nlohmann::json cs;
        cs["perfectStops"] = summary.perfectStops;
        cs["goodStops"] = summary.goodStops;
        cs["movingShots"] = summary.movingShots;
        cs["score"] = summary.csScore;
        nlohmann::json preaim;
        preaim["accuracy"] = summary.preaimAccuracy;
        preaim["checks"] = summary.preaimChecks;
        nlohmann::json overall;
        overall["totalSessions"] = summary.id; // 摘要行 id 字段复用为计数
        overall["totalDurationSec"] = summary.durationSeconds;
        j["counterStrafe"] = cs;
        j["preaim"] = preaim;
        j["overall"] = overall;
        return j.dump();
    });
    // 历史会话
    dashboard.setSessionProvider([&dbManager]() -> std::vector<TrainingSession> {
        return dbManager.getSessions(50);
    });
    // 单会话射击记录
    dashboard.setShotProvider([&dbManager](int sessionId) -> std::vector<ShotRecord> {
        return dbManager.getShots(sessionId);
    });
    if (!dashboard.start(8081)) {
        LOG_WARNING("Failed to start Web Dashboard on port 8081");
    } else {
        LOG_INFO("Web Dashboard started at " + dashboard.getURL());
    }

    // Start hotkey thread
    g_running = true;
    LOG_INFO("Starting hotkey listener thread...");
    std::thread hotkeyThread(HotkeyThread, &uiManager);

    // Main loop
    LOG_INFO("Entering main loop");
    while (g_running) {
        // Update training modules
        csTrainer.update();

        // 取最新 GSI 快照（一次取，多处用）
        CompetitiveSnapshot liveSnap = gsiServer.getCompetitiveSnapshot();

        // Phase 3: 喂给 ReplayRecorder（仅录制态有开销）
        replayRecorder.feedSnapshot(liveSnap);

        // Phase 4: GSI state-diff 触发 Lua 事件回调
        if (liveSnap.valid && luaSandbox.isInitialized()) {
            if (!gsiEventState.hasPrev) {
                gsiEventState.hasPrev = true;
                gsiEventState.prevMapName = liveSnap.mapName;
                gsiEventState.prevRoundNumber = liveSnap.roundNumber;
                gsiEventState.prevRoundPhase = liveSnap.roundPhase;
                gsiEventState.prevRoundKills = liveSnap.roundKills;
                gsiEventState.prevRoundDamage = liveSnap.roundDamage;
                if (!liveSnap.mapName.empty()) {
                    luaSandbox.triggerEvent("map_load", gsiServer.getCompetitiveSnapshotJson());
                }
            } else {
                // map_load: 地图名变化
                if (liveSnap.mapName != gsiEventState.prevMapName && !liveSnap.mapName.empty()) {
                    luaSandbox.triggerEvent("map_load", gsiServer.getCompetitiveSnapshotJson());
                }
                // round_start: roundNumber 增加
                if (liveSnap.roundNumber != gsiEventState.prevRoundNumber) {
                    luaSandbox.triggerEvent("round_start", gsiServer.getCompetitiveSnapshotJson());
                }
                // round_end: roundPhase 变为 "over"
                if (liveSnap.roundPhase == "over" && gsiEventState.prevRoundPhase != "over") {
                    luaSandbox.triggerEvent("round_end", gsiServer.getCompetitiveSnapshotJson());
                }
                // player_death: roundKills 增加（本地玩家击杀）
                if (liveSnap.roundKills > gsiEventState.prevRoundKills) {
                    luaSandbox.triggerEvent("player_death", gsiServer.getCompetitiveSnapshotJson());
                }
                // player_hurt: roundDamage 增加（本地玩家造成伤害）
                if (liveSnap.roundDamage > gsiEventState.prevRoundDamage) {
                    luaSandbox.triggerEvent("player_hurt", gsiServer.getCompetitiveSnapshotJson());
                }
                gsiEventState.prevMapName = liveSnap.mapName;
                gsiEventState.prevRoundNumber = liveSnap.roundNumber;
                gsiEventState.prevRoundPhase = liveSnap.roundPhase;
                gsiEventState.prevRoundKills = liveSnap.roundKills;
                gsiEventState.prevRoundDamage = liveSnap.roundDamage;
            }
        }

        // Render UI
        if (uiManager.isVisible()) {
            uiManager.render();
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(16)); // ~60 FPS
    }

    // Cleanup
    LOG_INFO("========================================");
    LOG_INFO("Shutting down EZCS2 External Module...");
    
    if (hotkeyThread.joinable()) {
        hotkeyThread.join();
        LOG_INFO("Hotkey thread joined");
    }
    
    uiManager.shutdown();
    LOG_INFO("UI Manager shutdown");

    dashboard.stop();
    LOG_INFO("Web Dashboard stopped");

    dbManager.shutdown();
    LOG_INFO("Database shutdown");

    luaSandbox.shutdown();
    LOG_INFO("Lua Sandbox shutdown");

    mcpService.stop();
    LOG_INFO("MCP Service stopped");

    dataCollector.stop();
    LOG_INFO("Data collector stopped");

    gsiServer.stop();
    LOG_INFO("GSI Server stopped");
    
    LOG_INFO("Shutdown complete");
    LOG_INFO("========================================");
    
    LOG_SHUTDOWN();
    return 0;
}
