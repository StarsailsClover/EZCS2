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
    CompetitiveSnapshot snapshot;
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
            auto& snapshot = pImpl->data.snapshot;
            snapshot.sequence++;
            snapshot.valid = true;

            if (data.contains("player") && data["player"].is_object()) {
                const auto& player = data["player"];
                snapshot.playerName = player.value("name", snapshot.playerName);
                snapshot.steamId = player.value("steamid", snapshot.steamId);
                snapshot.playerTeam = player.value("team", snapshot.playerTeam);
                snapshot.activity = player.value("activity", snapshot.activity);

                if (player.contains("match_stats") && player["match_stats"].is_object()) {
                    const auto& stats = player["match_stats"];
                    snapshot.kills = stats.value("kills", snapshot.kills);
                    snapshot.deaths = stats.value("deaths", snapshot.deaths);
                    snapshot.assists = stats.value("assists", snapshot.assists);
                    snapshot.mvps = stats.value("mvps", snapshot.mvps);
                    snapshot.score = stats.value("score", snapshot.score);
                    pImpl->data.playerKills = snapshot.kills;
                    pImpl->data.playerDeaths = snapshot.deaths;
                    pImpl->data.playerAssists = snapshot.assists;
                }

                if (player.contains("state") && player["state"].is_object()) {
                    const auto& state = player["state"];
                    snapshot.health = state.value("health", snapshot.health);
                    snapshot.armor = state.value("armor", snapshot.armor);
                    snapshot.roundKills = state.value("round_kills", snapshot.roundKills);
                    snapshot.roundHeadshots = state.value("round_killhs", snapshot.roundHeadshots);
                    snapshot.roundDamage = state.value("round_totaldmg", snapshot.roundDamage);
                }
            }

            if (data.contains("map") && data["map"].is_object()) {
                const auto& map = data["map"];
                snapshot.mapName = map.value("name", snapshot.mapName);
                snapshot.mapPhase = map.value("phase", snapshot.mapPhase);
                snapshot.roundNumber = map.value("round", snapshot.roundNumber);
                if (map.contains("team_ct") && map["team_ct"].is_object()) {
                    snapshot.ctScore = map["team_ct"].value("score", snapshot.ctScore);
                }
                if (map.contains("team_t") && map["team_t"].is_object()) {
                    snapshot.tScore = map["team_t"].value("score", snapshot.tScore);
                }
                pImpl->data.gamePhase = snapshot.mapPhase;
                pImpl->data.roundNumber = snapshot.roundNumber;
            }

            if (data.contains("round") && data["round"].is_object()) {
                const auto& round = data["round"];
                snapshot.roundPhase = round.value("phase", snapshot.roundPhase);
                snapshot.roundWinner = round.value("win_team", snapshot.roundWinner);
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
std::string GSIServer::getGamePhase() const {
    std::lock_guard<std::mutex> lock(pImpl->data.mutex);
    return pImpl->data.gamePhase;
}

std::string GSIServer::getPlayerName() const {
    std::lock_guard<std::mutex> lock(pImpl->data.mutex);
    return pImpl->data.snapshot.playerName;
}

CompetitiveSnapshot GSIServer::getCompetitiveSnapshot() const {
    std::lock_guard<std::mutex> lock(pImpl->data.mutex);
    return pImpl->data.snapshot;
}

std::string GSIServer::getCompetitiveSnapshotJson() const {
    CompetitiveSnapshot snapshot = getCompetitiveSnapshot();
    json result;
    result["schema_version"] = 1;
    result["sequence"] = snapshot.sequence;
    result["valid"] = snapshot.valid;
    result["player"] = {
        {"name", snapshot.playerName},
        {"steam_id", snapshot.steamId},
        {"team", snapshot.playerTeam},
        {"activity", snapshot.activity},
        {"health", snapshot.health},
        {"armor", snapshot.armor}
    };
    result["match"] = {
        {"map", snapshot.mapName},
        {"phase", snapshot.mapPhase},
        {"round", snapshot.roundNumber},
        {"ct_score", snapshot.ctScore},
        {"t_score", snapshot.tScore}
    };
    result["round"] = {
        {"phase", snapshot.roundPhase},
        {"winner", snapshot.roundWinner},
        {"kills", snapshot.roundKills},
        {"headshots", snapshot.roundHeadshots},
        {"damage", snapshot.roundDamage}
    };
    double kd = snapshot.deaths > 0
        ? static_cast<double>(snapshot.kills) / snapshot.deaths
        : static_cast<double>(snapshot.kills);
    double kda = snapshot.deaths > 0
        ? static_cast<double>(snapshot.kills + snapshot.assists) / snapshot.deaths
        : static_cast<double>(snapshot.kills + snapshot.assists);
    result["performance"] = {
        {"kills", snapshot.kills},
        {"deaths", snapshot.deaths},
        {"assists", snapshot.assists},
        {"mvps", snapshot.mvps},
        {"score", snapshot.score},
        {"kd", kd},
        {"kda", kda},
        {"rating", nullptr},
        {"rating_status", "insufficient_event_data"}
    };
    return result.dump();
}

} // namespace ezcs2
