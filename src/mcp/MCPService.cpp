// EZCS2
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "MCPService.hpp"
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <thread>
#include <atomic>

namespace ezcs2 {

using json = nlohmann::json;

struct MCPServiceData {
    std::unique_ptr<httplib::Server> server;
    std::thread serverThread;
    std::atomic<bool> running{false};
    int port = 8080;
    std::function<std::string()> gameStateProvider;
    std::function<std::string()> trainingStatsProvider;
    std::function<std::string(const std::string&)> eventSubscriptionHandler;
    std::function<void(const std::string&, int, int)> messageHandler;
};

class MCPService::Impl {
public:
    MCPServiceData data;
};

MCPService::MCPService()
    : pImpl(new Impl())
{
}

MCPService::~MCPService() {
    stop();
    delete pImpl;
}

bool MCPService::start(int port) {
    if (pImpl->data.running.load()) return true;

    pImpl->data.server = std::make_unique<httplib::Server>();
    pImpl->data.port = port;
    
    auto& server = *pImpl->data.server;
    auto& gsp = pImpl->data.gameStateProvider;
    auto& tsp = pImpl->data.trainingStatsProvider;
    auto& esh = pImpl->data.eventSubscriptionHandler;
    auto& mh = pImpl->data.messageHandler;
    
    server.Post("/tools/get_current_game_state", 
        [&gsp](const httplib::Request&, httplib::Response& res) {
            std::string result;
            if (gsp) {
                result = gsp();
            } else {
                json err;
                err["error"] = "Game state provider not set";
                result = err.dump();
            }
            res.set_content(result, "application/json");
        });

    server.Post("/tools/get_training_stats", 
        [&tsp](const httplib::Request&, httplib::Response& res) {
            std::string result;
            if (tsp) {
                result = tsp();
            } else {
                json err;
                err["error"] = "Training stats provider not set";
                result = err.dump();
            }
            res.set_content(result, "application/json");
        });

    server.Post("/tools/subscribe_game_events", 
        [&esh](const httplib::Request& req, httplib::Response& res) {
            std::string result;
            if (esh) {
                result = esh(req.body);
            } else {
                json err;
                err["error"] = "Event subscription handler not set";
                result = err.dump();
            }
            res.set_content(result, "application/json");
        });

    server.Post("/tools/send_in_game_message",
        [&mh](const httplib::Request& req, httplib::Response& res) {
            json body = json::parse(req.body);
            std::string message = body.value("message", "");
            int priority = body.value("priority", 0);
            int duration = body.value("duration", 5);
            if (mh) {
                mh(message, priority, duration);
            }
            json result;
            result["success"] = true;
            result["message_sent"] = message;
            res.set_content(result.dump(), "application/json");
        });

    server.Get("/health", [](const httplib::Request&, httplib::Response& res) {
        json health;
        health["status"] = "ok";
        health["service"] = "EZCS2 MCP";
        res.set_content(health.dump(), "application/json");
    });

    pImpl->data.serverThread = std::thread([this, port]() {
        pImpl->data.server->listen("127.0.0.1", port);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    pImpl->data.running = true;
    return true;
}

void MCPService::stop() {
    if (!pImpl->data.running.load()) return;
    if (pImpl->data.server) {
        pImpl->data.server->stop();
    }
    if (pImpl->data.serverThread.joinable()) {
        pImpl->data.serverThread.join();
    }
    pImpl->data.running = false;
}

bool MCPService::isRunning() const {
    return pImpl->data.running.load();
}

void MCPService::setGameStateProvider(std::function<std::string()> provider) {
    pImpl->data.gameStateProvider = provider;
}

void MCPService::setTrainingStatsProvider(std::function<std::string()> provider) {
    pImpl->data.trainingStatsProvider = provider;
}

void MCPService::setEventSubscriptionHandler(std::function<std::string(const std::string&)> handler) {
    pImpl->data.eventSubscriptionHandler = handler;
}

void MCPService::setMessageHandler(std::function<void(const std::string&, int, int)> handler) {
    pImpl->data.messageHandler = handler;
}

} // namespace ezcs2