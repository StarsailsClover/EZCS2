#include "RatingEngine.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>

namespace ezcs2 {

static constexpr int TEAM_T = 2;
static constexpr int TEAM_CT = 3;
static constexpr std::uint64_t TRADE_WINDOW_TICKS = 5ULL * 64ULL;

void RatingEngine::markOpeningKills(MatchData& data) {
    std::map<int, std::uint64_t> firstTickPerRound;
    for (const auto& k : data.kills) {
        auto it = firstTickPerRound.find(k.roundNumber);
        if (it == firstTickPerRound.end() || k.tick < it->second) {
            firstTickPerRound[k.roundNumber] = k.tick;
        }
    }
    for (auto& k : data.kills) {
        k.openingKill = (k.tick == firstTickPerRound[k.roundNumber]);
    }
}

std::string RatingEngine::gradeFromRating(double rating) {
    if (rating >= 88) return "S++";
    if (rating >= 78) return "S";
    if (rating >= 68) return "A";
    if (rating >= 58) return "B";
    if (rating >= 48) return "C";
    return "D";
}

std::string RatingEngine::gradeColor(const std::string& grade) {
    if (grade == "S++" || grade == "S") return "var(--success)";
    if (grade == "A" || grade == "B") return "var(--accent)";
    if (grade == "C") return "var(--warning)";
    return "var(--danger)";
}

double RatingEngine::calcOpeningKill(const MatchData& data, const std::string& steamId) const {
    if (data.rounds.empty()) return 50.0;
    int openingKills = 0;
    for (const auto& k : data.kills) {
        if (k.openingKill && k.attackerSteamId == steamId) openingKills++;
    }
    double rate = static_cast<double>(openingKills) / data.rounds.size();
    return lerp(0, 100, rate / 0.30);
}

double RatingEngine::calcClutch(const MatchData& data, const std::string& steamId) const {
    int playerTeam = 0;
    for (const auto& p : data.players) {
        if (p.steamId == steamId) { playerTeam = p.team; break; }
    }
    if (playerTeam == 0) return 50.0;

    int clutchSituations = 0;
    int clutchWins = 0;

    std::map<int, std::vector<const KillEvent*>> killsByRound;
    for (const auto& k : data.kills) killsByRound[k.roundNumber].push_back(&k);

    for (const auto& round : data.rounds) {
        auto it = killsByRound.find(round.roundNumber);
        if (it == killsByRound.end()) continue;
        const auto& roundKills = it->second;

        int aliveT = 5, aliveCT = 5;
        bool playerAlive = true;
        bool clutchSituationReached = false;

        for (const auto* k : roundKills) {
            if (k->victimTeam == TEAM_T) aliveT--; else if (k->victimTeam == TEAM_CT) aliveCT--;
            if (k->victimSteamId == steamId) playerAlive = false;

            int enemyAlive = (playerTeam == TEAM_T) ? aliveCT : aliveT;
            int friendlyAlive = (playerTeam == TEAM_T) ? aliveT : aliveCT;

            if (playerAlive && friendlyAlive == 1 && enemyAlive >= 2) {
                clutchSituationReached = true;
            }
        }

        if (clutchSituationReached) {
            clutchSituations++;
            if (round.winnerTeam == playerTeam) clutchWins++;
        }
    }

    if (clutchSituations == 0) return 50.0;
    double winRate = static_cast<double>(clutchWins) / clutchSituations;
    return lerp(0, 100, winRate);
}

double RatingEngine::calcTrade(const MatchData& data, const std::string& steamId) const {
    int playerDeaths = 0;
    int tradedDeaths = 0;
    int playerKills = 0;
    int tradeKills = 0;

    for (const auto& death : data.kills) {
        if (death.victimSteamId != steamId) continue;
        playerDeaths++;
        for (const auto& follow : data.kills) {
            if (follow.tick < death.tick) continue;
            if (follow.tick > death.tick + TRADE_WINDOW_TICKS) break;
            if (follow.victimSteamId == death.attackerSteamId &&
                follow.attackerSteamId != steamId &&
                follow.attackerSteamId != death.attackerSteamId) {
                tradedDeaths++;
                break;
            }
        }
    }

    for (const auto& kill : data.kills) {
        if (kill.attackerSteamId != steamId) continue;
        playerKills++;
        for (const auto& prior : data.kills) {
            if (prior.tick > kill.tick) continue;
            if (kill.tick > prior.tick + TRADE_WINDOW_TICKS) continue;
            if (prior.attackerSteamId == kill.victimSteamId &&
                prior.victimSteamId != steamId) {
                tradeKills++;
                break;
            }
        }
    }

    double tradedRate = playerDeaths > 0 ? static_cast<double>(tradedDeaths) / playerDeaths : 0.5;
    double tradeRate = playerKills > 0 ? static_cast<double>(tradeKills) / playerKills : 0.5;
    double combined = 0.5 * tradedRate + 0.5 * tradeRate;
    return lerp(0, 100, combined);
}

double RatingEngine::calcHeadshot(const MatchData& data, const std::string& steamId) const {
    int kills = 0, hsKills = 0;
    for (const auto& k : data.kills) {
        if (k.attackerSteamId == steamId) {
            kills++;
            if (k.headshot) hsKills++;
        }
    }
    if (kills == 0) return 0.0;
    double hsRate = static_cast<double>(hsKills) / kills;
    return lerp(0, 100, hsRate / 0.60);
}

double RatingEngine::calcDamageEfficiency(const MatchData& data, const std::string& steamId) const {
    if (data.rounds.empty()) return 0.0;
    int totalDamage = 0;
    for (const auto& d : data.damages) {
        if (d.attackerSteamId == steamId) totalDamage += d.damage;
    }
    if (totalDamage == 0) {
        for (const auto& p : data.players) {
            if (p.steamId == steamId) { totalDamage = p.totalDamage; break; }
        }
    }
    double adr = static_cast<double>(totalDamage) / data.rounds.size();
    return lerp(0, 100, adr / 100.0);
}

double RatingEngine::calcRoundImpact(const MatchData& data, const std::string& steamId) const {
    if (data.rounds.empty()) return 0.0;
    int playerTeam = 0;
    for (const auto& p : data.players) {
        if (p.steamId == steamId) { playerTeam = p.team; break; }
    }

    int playerKills = 0;
    int survivedRounds = 0;
    std::map<int, int> killsPerRound;

    for (const auto& k : data.kills) {
        if (k.attackerSteamId == steamId) {
            playerKills++;
            killsPerRound[k.roundNumber]++;
        }
    }

    std::set<int> diedRounds;
    for (const auto& k : data.kills) {
        if (k.victimSteamId == steamId) diedRounds.insert(k.roundNumber);
    }
    for (const auto& r : data.rounds) {
        if (diedRounds.find(r.roundNumber) == diedRounds.end()) survivedRounds++;
    }

    double kpr = static_cast<double>(playerKills) / data.rounds.size();
    double survivalRate = static_cast<double>(survivedRounds) / data.rounds.size();

    int multiKillScore = 0;
    for (const auto& kv : killsPerRound) {
        int cnt = kv.second;
        if (cnt >= 5) multiKillScore += 4;
        else if (cnt == 4) multiKillScore += 3;
        else if (cnt == 3) multiKillScore += 2;
        else if (cnt == 2) multiKillScore += 1;
    }
    double mkpr = static_cast<double>(multiKillScore) / data.rounds.size();

    double kprScore = lerp(0, 100, kpr / 0.8);
    double mkScore = lerp(0, 100, mkpr / 1.0);
    double survScore = lerp(0, 100, survivalRate / 0.5);
    return 0.45 * kprScore + 0.35 * mkScore + 0.20 * survScore;
}

double RatingEngine::calcConfidence(const MatchData& data, const std::string& steamId) const {
    int rounds = static_cast<int>(data.rounds.size());
    double conf;
    if (rounds < 5) conf = 0.25;
    else if (rounds < 10) conf = 0.55;
    else if (rounds < 15) conf = 0.75;
    else if (rounds < 25) conf = 0.88;
    else conf = 0.95;
    if (!data.damages.empty()) conf = std::min(1.0, conf + 0.05);
    return conf;
}

RatingResult RatingEngine::calculate(const MatchData& data, const std::string& playerSteamId) const {
    RatingResult result;

    if (data.kills.empty() || data.rounds.empty()) {
        result.valid = false;
        result.ratingStatus = "insufficient_event_data";
        result.explanation = "缺少事件级数据（Demo 未解析或无击杀/回合事件）。D-S++ 评分需要 Demo 解析产出的事件级数据。";
        return result;
    }

    // Replay 来源置信度降一档（GSI state-diff 仅有本地玩家视角）
    bool fromReplay = !data.rounds.empty()
                      && data.rounds.front().endReason == "replay_based";

    bool playerExists = false;
    for (const auto& p : data.players) {
        if (p.steamId == playerSteamId) { playerExists = true; break; }
    }
    bool playerInKills = false;
    for (const auto& k : data.kills) {
        if (k.attackerSteamId == playerSteamId || k.victimSteamId == playerSteamId) {
            playerInKills = true; break;
        }
    }
    if (!playerExists && !playerInKills) {
        result.valid = false;
        result.ratingStatus = "insufficient_event_data";
        result.explanation = "指定玩家在 Demo 事件中未出现。";
        return result;
    }

    result.valid = true;
    result.confidence = calcConfidence(data, playerSteamId);
    if (fromReplay) {
        result.source = "replay";
        // Replay 数据置信度封顶 0.7（GSI 视角限制）
        result.confidence = std::min(result.confidence, 0.7);
    } else {
        result.source = "demo";
    }

    RatingComponent cOpening{"opening_kill", calcOpeningKill(data, playerSteamId), 0.20, 0, "回合首杀贡献率"};
    RatingComponent cClutch{"clutch", calcClutch(data, playerSteamId), 0.20, 0, "1vN 情景胜率"};
    RatingComponent cTrade{"trade", calcTrade(data, playerSteamId), 0.15, 0, "补枪率与被补率综合"};
    RatingComponent cHs{"headshot", calcHeadshot(data, playerSteamId), 0.15, 0, "爆头率 HS%"};
    RatingComponent cDmg{"damage", calcDamageEfficiency(data, playerSteamId), 0.15, 0, "每回合伤害 ADR"};
    RatingComponent cImpact{"impact", calcRoundImpact(data, playerSteamId), 0.15, 0, "KPR + 多杀 + 存活综合"};

    result.components = {cOpening, cClutch, cTrade, cHs, cDmg, cImpact};

    double weighted = 0;
    for (const auto& c : result.components) {
        weighted += c.score * c.weight;
    }
    result.rating = weighted;
    result.grade = gradeFromRating(result.rating);

    int rounds = static_cast<int>(data.rounds.size());
    if (fromReplay) {
        result.ratingStatus = "replay_based_low_fidelity";
    } else if (rounds < 5) {
        result.ratingStatus = "low_confidence";
    } else {
        result.ratingStatus = "ok";
    }

    std::ostringstream oss;
    oss << "D-S++ 评分 " << static_cast<int>(result.rating) << " (" << result.grade << ") - "
        << "置信度 " << static_cast<int>(result.confidence * 100) << "% - "
        << rounds << " 回合 - "
        << "来源 " << result.source << " - "
        << "首杀 " << static_cast<int>(cOpening.score) << " / "
        << "Clutch " << static_cast<int>(cClutch.score) << " / "
        << "补枪 " << static_cast<int>(cTrade.score) << " / "
        << "爆头 " << static_cast<int>(cHs.score) << " / "
        << "伤害 " << static_cast<int>(cDmg.score) << " / "
        << "影响力 " << static_cast<int>(cImpact.score);
    result.explanation = oss.str();

    return result;
}

std::string RatingResult::toJson() const {
    std::ostringstream oss;
    if (!valid) {
        oss << "{\"rating\":null,\"rating_status\":\"" << ratingStatus << "\""
            << ",\"explanation\":\"" << explanation << "\"}";
        return oss.str();
    }
    oss << "{\"rating\":" << rating
        << ",\"grade\":\"" << grade << "\""
        << ",\"confidence\":" << confidence
        << ",\"rating_status\":\"" << ratingStatus << "\""
        << ",\"source\":\"" << source << "\""
        << ",\"explanation\":\"" << explanation << "\""
        << ",\"components\":[";
    for (size_t i = 0; i < components.size(); i++) {
        const auto& c = components[i];
        if (i) oss << ",";
        oss << "{\"name\":\"" << c.name << "\""
            << ",\"score\":" << c.score
            << ",\"weight\":" << c.weight
            << ",\"description\":\"" << c.description << "\"}";
    }
    oss << "]}";
    return oss.str();
}

} // namespace ezcs2