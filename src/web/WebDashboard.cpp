// EZCS2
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
#include <fstream>
#include <sstream>

namespace ezcs2 {

using json = nlohmann::json;

struct WebDashboardData {
    std::unique_ptr<httplib::Server> server;
    std::thread serverThread;
    std::atomic<bool> running{false};
    int port = 8081;
    std::function<std::vector<TrainingSession>()> sessionProvider;
    std::function<std::vector<ShotRecord>(int)> shotProvider;
    std::function<std::string()> statsProvider;
    std::string dashboardHtml;
};

class WebDashboard::Impl {
public:
    WebDashboardData data;
};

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
    
    // 加载HTML
    std::ifstream file("assets/dashboard.html");
    if (file.is_open()) {
        std::stringstream buffer;
        buffer << file.rdbuf();
        pImpl->data.dashboardHtml = buffer.str();
    } else {
        pImpl->data.dashboardHtml = "<html><body><h1>EZCS2 Dashboard</h1></body></html>";
    }
    
    // 设置路由
    auto& server = *pImpl->data.server;
    auto& html = pImpl->data.dashboardHtml;
    auto& sp = pImpl->data.statsProvider;
    auto& sessp = pImpl->data.sessionProvider;
    
    server.Get("/", [&html](const httplib::Request&, httplib::Response& res) {
        res.set_content(html, "text/html");
    });
    
    server.Get("/api/stats", [&sp](const httplib::Request&, httplib::Response& res) {
        std::string stats = "{}";
        if (sp) stats = sp();
        res.set_content(stats, "application/json");
    });
    
    server.Get("/api/sessions", [&sessp](const httplib::Request&, httplib::Response& res) {
        json sessions = json::array();
        if (sessp) {
            for (const auto& s : sessp()) {
                json session;
                session["id"] = s.id;
                session["csScore"] = s.csScore;
                sessions.push_back(session);
            }
        }
        res.set_content(sessions.dump(), "application/json");
    });
    
    server.Get("/health", [](const httplib::Request&, httplib::Response& res) {
        json health;
        health["status"] = "ok";
        res.set_content(health.dump(), "application/json");
    });
    
    pImpl->data.serverThread = std::thread([this, port]() {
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

void WebDashboard::refreshData() {}

} // namespace ezcs2