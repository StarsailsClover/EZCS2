// EZCS2 WebDashboard — 本地 HTTP 仪表盘 (127.0.0.1:8081)
// 合规性：仅监听 127.0.0.1，不暴露局域网
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "WebDashboard.hpp"
#include "../core/DatabaseManager.hpp"
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <Windows.h>
#include <fstream>
#include <sstream>
#include <string>
#include <atomic>
#include <thread>
#include <memory>
#include <functional>
#include <vector>

namespace ezcs2 {

using json = nlohmann::json;

// 默认内嵌 HTML（当 assets/dashboard.html 不存在时使用）
// 设计：Apple-style，诚实显示，无 MockData，无卡片式布局
static const char* kDefaultDashboardHtml = R"HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>EZCS2 Dashboard</title>
<style>
  :root {
    --bg: #f5f5f7;
    --surface: #ffffff;
    --text: #1d1d1f;
    --text-2: #6e6e73;
    --text-3: #86868b;
    --accent: #0071e3;
    --accent-2: #2997ff;
    --success: #34c759;
    --warning: #ff9f0a;
    --danger: #ff3b30;
    --divider: #d2d2d7;
    --divider-soft: #e8e8ed;
    --radius: 12px;
    --shadow: 0 1px 3px rgba(0,0,0,0.04), 0 4px 12px rgba(0,0,0,0.04);
  }
  @media (prefers-color-scheme: dark) {
    :root {
      --bg: #000000;
      --surface: #1c1c1e;
      --text: #f5f5f7;
      --text-2: #a1a1a6;
      --text-3: #6e6e73;
      --divider: #38383a;
      --divider-soft: #2c2c2e;
      --shadow: 0 1px 3px rgba(0,0,0,0.3), 0 4px 12px rgba(0,0,0,0.3);
    }
  }
  * { box-sizing: border-box; margin: 0; padding: 0; }
  html, body {
    font-family: -apple-system, BlinkMacSystemFont, "SF Pro Display", "SF Pro Text", "Helvetica Neue", "Segoe UI", system-ui, sans-serif;
    background: var(--bg);
    color: var(--text);
    -webkit-font-smoothing: antialiased;
    -moz-osx-font-smoothing: grayscale;
    line-height: 1.47;
    font-size: 15px;
  }
  .container { max-width: 1080px; margin: 0 auto; padding: 48px 24px 80px; }
  header { margin-bottom: 40px; }
  h1 { font-size: 40px; font-weight: 600; letter-spacing: -0.02em; margin-bottom: 8px; }
  h2 { font-size: 22px; font-weight: 600; letter-spacing: -0.01em; margin: 40px 0 16px; }
  .subtitle { color: var(--text-2); font-size: 17px; }
  .live-dot { display: inline-block; width: 8px; height: 8px; border-radius: 50%; background: var(--success); margin-right: 6px; animation: pulse 2s ease-in-out infinite; }
  @keyframes pulse { 0%,100%{opacity:1;} 50%{opacity:0.4;} }
  .live-dot.offline { background: var(--text-3); animation: none; }

  /* 分段式布局（非卡片堆叠） */
  .section {
    background: var(--surface);
    border-radius: var(--radius);
    box-shadow: var(--shadow);
    overflow: hidden;
    margin-bottom: 24px;
  }
  .section-header {
    padding: 18px 24px;
    border-bottom: 1px solid var(--divider-soft);
    font-size: 13px;
    font-weight: 600;
    color: var(--text-2);
    text-transform: uppercase;
    letter-spacing: 0.04em;
    display: flex;
    justify-content: space-between;
    align-items: center;
  }
  .section-body { padding: 8px 0; }
  .row {
    display: flex;
    justify-content: space-between;
    align-items: center;
    padding: 12px 24px;
    border-bottom: 1px solid var(--divider-soft);
  }
  .row:last-child { border-bottom: none; }
  .row-label { color: var(--text-2); font-size: 15px; }
  .row-value { color: var(--text); font-weight: 500; font-variant-numeric: tabular-nums; }
  .row-value.muted { color: var(--text-3); }
  .row-value.success { color: var(--success); }
  .row-value.warning { color: var(--warning); }
  .row-value.danger { color: var(--danger); }

  /* 网格统计 */
  .stat-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(140px, 1fr)); gap: 1px; background: var(--divider-soft); }
  .stat-cell { background: var(--surface); padding: 20px 24px; }
  .stat-num { font-size: 32px; font-weight: 600; letter-spacing: -0.02em; font-variant-numeric: tabular-nums; }
  .stat-label { font-size: 13px; color: var(--text-2); margin-top: 4px; }

  /* 评分大字 */
  .rating-hero { padding: 32px 24px; text-align: center; }
  .rating-grade { font-size: 72px; font-weight: 700; letter-spacing: -0.03em; line-height: 1; }
  .rating-grade.unavailable { color: var(--text-3); font-size: 32px; font-weight: 500; }
  .rating-status { font-size: 14px; color: var(--text-2); margin-top: 12px; }
  .rating-explain { font-size: 13px; color: var(--text-3); margin-top: 8px; max-width: 480px; margin-left: auto; margin-right: auto; }

  /* 表格 */
  table { width: 100%; border-collapse: collapse; }
  th, td { padding: 12px 24px; text-align: left; font-size: 14px; }
  th { color: var(--text-2); font-weight: 500; font-size: 12px; text-transform: uppercase; letter-spacing: 0.04em; border-bottom: 1px solid var(--divider-soft); }
  td { border-bottom: 1px solid var(--divider-soft); font-variant-numeric: tabular-nums; }
  tr:last-child td { border-bottom: none; }

  .empty-state { padding: 48px 24px; text-align: center; color: var(--text-3); font-size: 14px; }
  .badge { display: inline-block; padding: 2px 8px; border-radius: 6px; font-size: 12px; font-weight: 500; background: var(--divider-soft); color: var(--text-2); }
  .badge.success { background: rgba(52,199,89,0.12); color: var(--success); }
  .badge.warning { background: rgba(255,159,10,0.12); color: var(--warning); }
  .badge.danger { background: rgba(255,59,48,0.12); color: var(--danger); }

  footer { margin-top: 48px; color: var(--text-3); font-size: 12px; text-align: center; }
  .error-banner { background: rgba(255,59,48,0.1); color: var(--danger); padding: 12px 24px; border-radius: var(--radius); margin-bottom: 24px; font-size: 14px; }
</style>
</head>
<body>
<div class="container">
  <header>
    <h1>EZCS2</h1>
    <div class="subtitle"><span id="live-dot" class="live-dot offline"></span><span id="live-status">未连接</span> · 竞技数据采集与训练系统</div>
  </header>

  <div id="error-banner" class="error-banner" style="display:none;"></div>

  <!-- 实时比赛数据 -->
  <h2>实时比赛</h2>
  <div class="section">
    <div class="section-header"><span>GSI Live Snapshot</span><span id="live-ts" class="badge">—</span></div>
    <div class="section-body" id="live-body">
      <div class="empty-state">等待 CS2 GSI 数据推送…（确保 gamestate_integration_ezcs2.cfg 已安装）</div>
    </div>
  </div>

  <!-- 评分 -->
  <h2>表现评分</h2>
  <div class="section">
    <div class="section-header"><span>D-S++ 等级</span><span class="badge">自有评分 · 非 Valve 官方</span></div>
    <div class="rating-hero" id="rating-hero">
      <div class="rating-grade unavailable">—</div>
      <div class="rating-status" id="rating-status">等待数据</div>
      <div class="rating-explain" id="rating-explain"></div>
    </div>
  </div>

  <!-- 训练统计 -->
  <h2>训练统计</h2>
  <div class="section">
    <div class="section-header">Counter-Strafe · Preaim · 综合</div>
    <div class="section-body" id="stats-body">
      <div class="empty-state">加载中…</div>
    </div>
  </div>

  <!-- 历史会话 -->
  <h2>历史会话</h2>
  <div class="section">
    <div class="section-header">最近训练记录</div>
    <div id="sessions-body">
      <div class="empty-state">加载中…</div>
    </div>
  </div>

  <footer>
    EZCS2 · 仅本地 127.0.0.1 · 数据来自官方 GSI 协议 · 评分需事件级数据（Demo 或增强 GSI）
  </footer>
</div>

<script>
const API = '';
function el(id) { return document.getElementById(id); }
function fmt(n, d=2) { return Number(n).toFixed(d); }
function safe(v, fallback='—') { return (v === null || v === undefined) ? fallback : v; }

async function fetchJson(url) {
  const r = await fetch(url, {cache: 'no-store'});
  if (!r.ok) throw new Error(url + ' → ' + r.status);
  return r.json();
}

function showError(msg) {
  el('error-banner').textContent = msg;
  el('error-banner').style.display = 'block';
}
function clearError() { el('error-banner').style.display = 'none'; }

function renderLive(data) {
  const body = el('live-body');
  if (!data || data.valid === false) {
    body.innerHTML = '<div class="empty-state">无活跃 GSI 数据</div>';
    el('live-dot').className = 'live-dot offline';
    el('live-status').textContent = '未连接';
    el('live-ts').textContent = '—';
    return;
  }
  el('live-dot').className = 'live-dot';
  el('live-status').textContent = '实时';
  el('live-ts').textContent = data.mapName || '未知地图';
  const perf = data.performance || {};
  const round = data.round || {};
  const rows = [
    ['玩家', safe(data.playerName)],
    ['Steam ID', safe(data.steamId)],
    ['地图', safe(data.mapName)],
    ['队伍', safe(data.playerTeam)],
    ['回合', safe(round.phase)],
    ['比分', (data.ctScore || 0) + ' : ' + (data.tScore || 0)],
    ['生命值', safe(data.health)],
    ['护甲', safe(data.armor)],
    ['击杀', safe(perf.kills)],
    ['死亡', safe(perf.deaths)],
    ['助攻', safe(perf.assists)],
    ['MVP', safe(perf.mvps)],
    ['K/D', perf.kd != null ? fmt(perf.kd) : '—'],
    ['KDA', perf.kda != null ? fmt(perf.kda) : '—'],
    ['回合击杀', safe(round.kills)],
    ['回合爆头', safe(round.headshots)],
    ['回合伤害', safe(round.damage)],
  ];
  body.innerHTML = rows.map(([k,v]) => `<div class="row"><span class="row-label">${k}</span><span class="row-value">${v}</span></div>`).join('');
}

function renderRating(data) {
  const hero = el('rating-hero');
  const grade = el('rating-grade') || {};
  const status = el('rating-status');
  const explain = el('rating-explain');
  if (!data || data.rating === null || data.rating === undefined) {
    hero.innerHTML = '<div class="rating-grade unavailable">—</div>';
    status.textContent = 'Insufficient Event Data';
    explain.textContent = '当前 GSI 仅提供聚合统计。D-S++ 评分需要事件级数据（每发击杀的武器/距离/爆头/opening kill/clutch 等）。请接入 Demo 解析或增强 GSI 事件流。';
    return;
  }
  // 评分就绪
  const g = data.grade || '—';
  const color = ({'S++':'var(--success)','S':'var(--success)','A':'var(--accent)','B':'var(--accent)','C':'var(--warning)','D':'var(--danger)'})[g] || 'var(--text)';
  hero.innerHTML = `<div class="rating-grade" style="color:${color}">${g}</div>`;
  status.textContent = 'rating: ' + fmt(data.rating) + ' · ' + (data.confidence != null ? ('置信度 ' + fmt(data.confidence*100,0) + '%') : '');
  explain.textContent = data.explanation || '';
}

function renderStats(data) {
  const body = el('stats-body');
  if (!data) { body.innerHTML = '<div class="empty-state">无统计数据</div>'; return; }
  const cs = data.counterStrafe || {};
  const preaim = data.preaim || {};
  const overall = data.overall || {};
  const cells = [
    ['完美急停', cs.perfectStops],
    ['良好急停', cs.goodStops],
    ['移动射击', cs.movingShots],
    ['急停得分', cs.score != null ? fmt(cs.score,1) : '—'],
    ['预瞄精度', preaim.accuracy != null ? fmt(preaim.accuracy,1)+'%' : '—'],
    ['预瞄检查', preaim.checks],
    ['总会话数', overall.totalSessions],
    ['总训练时长', overall.totalDurationSec != null ? Math.round(overall.totalDurationSec/60)+' 分钟' : '—'],
  ];
  body.innerHTML = '<div class="stat-grid">' + cells.map(([n,l]) => `<div class="stat-cell"><div class="stat-num">${safe(n)}</div><div class="stat-label">${l}</div></div>`).join('') + '</div>';
}

function renderSessions(sessions) {
  const body = el('sessions-body');
  if (!sessions || !sessions.length) { body.innerHTML = '<div class="empty-state">暂无历史会话</div>'; return; }
  body.innerHTML = `<table><thead><tr>
    <th>ID</th><th>开始时间</th><th>时长</th><th>急停得分</th><th>K/D</th><th>预瞄精度</th>
    </tr></thead><tbody>` + sessions.map(s => `<tr>
    <td>${s.id}</td>
    <td>${safe(s.startTime)}</td>
    <td>${s.durationSeconds != null ? Math.round(s.durationSeconds/60)+' 分' : '—'}</td>
    <td>${s.csScore != null ? fmt(s.csScore,1) : '—'}</td>
    <td>${s.kdr != null ? fmt(s.kdr) : '—'}</td>
    <td>${s.preaimAccuracy != null ? fmt(s.preaimAccuracy,1)+'%' : '—'}</td>
    </tr>`).join('') + `</tbody></table>`;
}

async function refresh() {
  try {
    const [live, rating, stats, sessions] = await Promise.all([
      fetchJson(API + '/api/live').catch(() => null),
      fetchJson(API + '/api/rating').catch(() => null),
      fetchJson(API + '/api/stats').catch(() => null),
      fetchJson(API + '/api/sessions').catch(() => null),
    ]);
    clearError();
    if (live) renderLive(live);
    if (rating) renderRating(rating);
    if (stats) renderStats(stats);
    if (sessions) renderSessions(sessions.sessions || []);
  } catch (e) {
    showError('数据获取失败: ' + e.message);
  }
}
refresh();
setInterval(refresh, 2000);
</script>
</body>
</html>)HTML";

struct WebDashboardData {
    std::unique_ptr<httplib::Server> server;
    std::thread serverThread;
    std::atomic<bool> running{false};
    int port = 8081;
    std::function<std::vector<TrainingSession>()> sessionProvider;
    std::function<std::vector<ShotRecord>(int)> shotProvider;
    std::function<std::string()> statsProvider;
    std::function<std::string()> liveProvider;     // GSI 实时 snapshot JSON
    std::function<std::string()> ratingProvider;   // rating + rating_status JSON
    std::function<std::string(const std::string&)> demoParseProvider; // 触发 Demo 解析
    std::string dashboardHtml;
};

class WebDashboard::Impl {
public:
    WebDashboardData data;
};

// 获取 EXE 所在目录，用于解析 assets/dashboard.html
static std::string getModuleDir() {
    char path[MAX_PATH] = {};
    HMODULE hm = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&getModuleDir), &hm) && hm) {
        GetModuleFileNameA(hm, path, MAX_PATH);
        std::string s(path);
        size_t pos = s.find_last_of("\\/");
        return (pos != std::string::npos) ? s.substr(0, pos) : s;
    }
    return ".";
}

WebDashboard::WebDashboard()
    : pImpl(new Impl())
{
}

WebDashboard::~WebDashboard() {
    stop();
    delete pImpl;
}

bool WebDashboard::start(int port) {
    if (pImpl->data.running.load()) return true;

    pImpl->data.server = std::make_unique<httplib::Server>();
    pImpl->data.port = port;

    // 优先加载 EXE 目录下的 assets/dashboard.html，否则用内嵌默认 HTML
    std::string htmlPath = getModuleDir() + "\\assets\\dashboard.html";
    std::ifstream file(htmlPath);
    if (file.is_open()) {
        std::stringstream buffer;
        buffer << file.rdbuf();
        pImpl->data.dashboardHtml = buffer.str();
    } else {
        pImpl->data.dashboardHtml = kDefaultDashboardHtml;
    }

    auto& server = *pImpl->data.server;
    auto& html = pImpl->data.dashboardHtml;
    auto& sp = pImpl->data.statsProvider;
    auto& sessp = pImpl->data.sessionProvider;
    auto& shotp = pImpl->data.shotProvider;
    auto& livep = pImpl->data.liveProvider;
    auto& demop = pImpl->data.demoParseProvider;
    auto& ratingp = pImpl->data.ratingProvider;

    server.Get("/", [&html](const httplib::Request&, httplib::Response& res) {
        res.set_content(html, "text/html; charset=utf-8");
    });

    // 实时 GSI 快照
    server.Get("/api/live", [&livep](const httplib::Request&, httplib::Response& res) {
        std::string body = livep ? livep() : std::string("{}");
        res.set_content(body, "application/json");
    });

    // 评分（含 insufficient_event_data 诚实状态）
    server.Get("/api/rating", [&ratingp](const httplib::Request&, httplib::Response& res) {
        std::string body = ratingp ? ratingp() : std::string("{\"rating\":null,\"rating_status\":\"insufficient_event_data\"}");
        res.set_content(body, "application/json");
    });

    // 触发 Demo 解析：POST /api/rating/parse  body: {"demo_path":"..."}
    // 解析完成后立即重新计算 D-S++ 评分并返回最新 rating JSON
    server.Post("/api/rating/parse", [&demop, &ratingp](const httplib::Request& req, httplib::Response& res) {
        if (!demop) {
            res.status = 503;
            res.set_content("{\"rating\":null,\"rating_status\":\"insufficient_event_data\","
                           "\"parse_status\":\"demo_provider_not_configured\"}", "application/json");
            return;
        }
        std::string demoPath;
        try {
            json body = json::parse(req.body);
            demoPath = body.value("demo_path", "");
        } catch (...) {
            res.status = 400;
            res.set_content("{\"error\":\"invalid json body\"}", "application/json");
            return;
        }
        if (demoPath.empty()) {
            res.status = 400;
            res.set_content("{\"error\":\"demo_path required\"}", "application/json");
            return;
        }
        std::string result = demop(demoPath);
        if (result.empty() && ratingp) {
            // 解析成功，返回最新评分
            result = ratingp();
        }
        res.set_content(result, "application/json");
    });

    // 综合统计
    server.Get("/api/stats", [&sp](const httplib::Request&, httplib::Response& res) {
        std::string stats = sp ? sp() : std::string("{}");
        res.set_content(stats, "application/json");
    });

    // 历史会话
    server.Get("/api/sessions", [&sessp](const httplib::Request&, httplib::Response& res) {
        json sessions = json::array();
        if (sessp) {
            for (const auto& s : sessp()) {
                json session;
                session["id"] = s.id;
                session["startTime"] = s.startTime;
                session["endTime"] = s.endTime;
                session["durationSeconds"] = s.durationSeconds;
                session["totalShots"] = s.totalShots;
                session["perfectStops"] = s.perfectStops;
                session["goodStops"] = s.goodStops;
                session["movingShots"] = s.movingShots;
                session["averageSpeed"] = s.averageSpeed;
                session["csScore"] = s.csScore;
                session["preaimAccuracy"] = s.preaimAccuracy;
                session["averageDeviation"] = s.averageDeviation;
                session["preaimChecks"] = s.preaimChecks;
                session["roundsPlayed"] = s.roundsPlayed;
                session["kills"] = s.kills;
                session["deaths"] = s.deaths;
                session["kdr"] = s.kdr;
                sessions.push_back(session);
            }
        }
        json wrapper;
        wrapper["sessions"] = sessions;
        res.set_content(wrapper.dump(), "application/json");
    });

    // 单会话射击记录 /api/shots/<id>
    server.Get(R"(/api/shots/(\d+))", [&shotp](const httplib::Request& req, httplib::Response& res) {
        int sessionId = std::stoi(req.matches[1]);
        json shots = json::array();
        if (shotp) {
            for (const auto& s : shotp(sessionId)) {
                json shot;
                shot["id"] = s.id;
                shot["sessionId"] = s.sessionId;
                shot["timestamp"] = s.timestamp;
                shot["horizontalSpeed"] = s.horizontalSpeed;
                shot["wasMoving"] = s.wasMoving;
                shot["deviation"] = s.deviation;
                shot["weaponId"] = s.weaponId;
                json pos = json::array({s.position[0], s.position[1], s.position[2]});
                json ang = json::array({s.viewAngles[0], s.viewAngles[1]});
                shot["position"] = pos;
                shot["viewAngles"] = ang;
                shots.push_back(shot);
            }
        }
        json wrapper;
        wrapper["sessionId"] = sessionId;
        wrapper["shots"] = shots;
        res.set_content(wrapper.dump(), "application/json");
    });

    server.Get("/health", [](const httplib::Request&, httplib::Response& res) {
        json health;
        health["status"] = "ok";
        res.set_content(health.dump(), "application/json");
    });

    pImpl->data.serverThread = std::thread([this, port]() {
        // 仅监听 127.0.0.1，合规性硬约束
        pImpl->data.server->listen("127.0.0.1", port);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    pImpl->data.running = true;
    return true;
}

void WebDashboard::stop() {
    if (!pImpl->data.running.load()) return;
    if (pImpl->data.server) {
        pImpl->data.server->stop();
    }
    if (pImpl->data.serverThread.joinable()) {
        pImpl->data.serverThread.join();
    }
    pImpl->data.running = false;
}

bool WebDashboard::isRunning() const {
    return pImpl->data.running.load();
}

std::string WebDashboard::getURL() const {
    return "http://127.0.0.1:" + std::to_string(pImpl->data.port);
}

void WebDashboard::setSessionProvider(std::function<std::vector<TrainingSession>()> provider) {
    pImpl->data.sessionProvider = provider;
}

void WebDashboard::setShotProvider(std::function<std::vector<ShotRecord>(int)> provider) {
    pImpl->data.shotProvider = provider;
}

void WebDashboard::setStatsProvider(std::function<std::string()> provider) {
    pImpl->data.statsProvider = provider;
}

void WebDashboard::setLiveProvider(std::function<std::string()> provider) {
    pImpl->data.liveProvider = provider;
}

void WebDashboard::setRatingProvider(std::function<std::string()> provider) {
    pImpl->data.ratingProvider = provider;
}

void WebDashboard::setDemoParseProvider(std::function<std::string(const std::string&)> provider) {
    pImpl->data.demoParseProvider = provider;
}

void WebDashboard::refreshData() {}

} // namespace ezcs2