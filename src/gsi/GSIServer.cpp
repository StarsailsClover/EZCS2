// EZCS2
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "GSIServer.hpp"
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <thread>
#include <mutex>

namespace ezcs2 {

using json = nlohmann::json;

struct GSIServerData {
    std::unique_ptr<httplib::Server> server;
    std::thread serverThread;
    std::atomic<bool> running{false};
    std::atomic<int> playerKills{0};
    std::atomic<int> playerDeaths{0};
    std::atomic<int> playerAssists{0};
    std::atomic<int> roundNumber{0};
    std::string gamePhase;
    std::string lastData;
    std::function<void(const std::string&)> callback;
    mutable std::mutex mutex;
};

class GSIServer::Impl {
public:
    GSIServerData data;
};

GSIServer::GSIServer() : pImpl(new Impl()), running_(false) {}
GSIServer::~GSIServer() { stop(); delete pImpl; }

bool GSIServer::start(int port) {
    if (pImpl->data.running.load()) return true;
    
    pImpl->data.server = std::make_unique<httplib::Server>();
    
    pImpl->data.server->Post("/", [this](const httplib::Request& req, httplib::Response& res) {
        std::lock_guard<std::mutex> lock(pImpl->data.mutex);
        pImpl->data.lastData = req.body;
        try {
            json data = json::parse(req.body);
            if (data.contains("player") && data["player"].contains("match_stats")) {
                pImpl->data.playerKills = data["player"]["match_stats"]["kills"].get<int>();
                pImpl->data.playerDeaths = data["player"]["match_stats"]["deaths"].get<int>();
                pImpl->data.playerAssists = data["player"]["match_stats"]["assists"].get<int>();
            }
            if (data.contains("map") && data["map"].contains("phase")) {
                pImpl->data.gamePhase = data["map"]["phase"].get<std::string>();
            }
            if (data.contains("map") && data["map"].contains("round")) {
                pImpl->data.roundNumber = data["map"]["round"].get<int>();
            }
            if (pImpl->data.callback) pImpl->data.callback(req.body);
            res.status = 200;
        } catch (...) {
            res.status = 400;
        }
    });
    
    pImpl->data.server->Get("/health", [](const httplib::Request&, httplib::Response& res) {
        res.set_content("{\"status\":\"ok\"}", "application/json");
    });
    
    pImpl->data.serverThread = std::thread([this, port]() {
        pImpl->data.server->listen("127.0.0.1", port);
    });
    
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    pImpl->data.running = true;
    return true;
}

void GSIServer::stop() {
    if (!pImpl->data.running.load()) return;
    if (pImpl->data.server) pImpl->data.server->stop();
    if (pImpl->data.serverThread.joinable()) pImpl->data.serverThread.join();
    pImpl->data.running = false;
}

std::string GSIServer::getLastData() const {
    std::lock_guard<std::mutex> lock(pImpl->data.mutex);
    return pImpl->data.lastData;
}

void GSIServer::setDataCallback(std::function<void(const std::string&)> cb) {
    pImpl->data.callback = cb;
}

int GSIServer::getPlayerKills() const { return pImpl->data.playerKills.load(); }
int GSIServer::getPlayerDeaths() const { return pImpl->data.playerDeaths.load(); }
int GSIServer::getPlayerAssists() const { return pImpl->data.playerAssists.load(); }
int GSIServer::getRoundNumber() const { return pImpl->data.roundNumber.load(); }
std::string GSIServer::getGamePhase() const { return pImpl->data.gamePhase; }

} // namespace ezcs2
