#pragma once

// EZCS2 D-S++ 评分引擎（自有评分，非 Valve/HLTV/FACEIT/Leetify）
// 输入：Demo 解析产出的事件级数据（kills/damages/rounds）
// 输出：0-100 评分 + D-S++ 等级 + 置信度 + 各 component 明细
// 合规硬约束：
//   - 缺少事件级数据（无 Demo / kills 为空）-> rating=null, status=insufficient_event_data
//   - 有事件级数据但样本少 -> rating 有值, status=low_confidence
//   - D-S++ 等级为自有等级，非 Valve 官方

#include <string>
#include <vector>
#include <cstdint>

namespace ezcs2 {

struct KillEvent {
    std::uint64_t tick = 0;
    int roundNumber = 0;
    std::string attackerName;
    std::string attackerSteamId;
    std::string victimName;
    std::string victimSteamId;
    std::string weapon;
    bool headshot = false;
    float attackerX = 0, attackerY = 0, attackerZ = 0;
    float victimX = 0, victimY = 0, victimZ = 0;
    int attackerTeam = 0;
    int victimTeam = 0;
    std::string assisterName;
    std::string assisterSteamId;
    bool openingKill = false;
};

struct DamageEvent {
    std::uint64_t tick = 0;
    int roundNumber = 0;
    std::string attackerName;
    std::string attackerSteamId;
    std::string victimName;
    std::string victimSteamId;
    std::string weapon;
    int damage = 0;
    int hitgroup = 0;
};

struct RoundEvent {
    int roundNumber = 0;
    std::uint64_t startTick = 0;
    std::uint64_t endTick = 0;
    int winnerTeam = 0;
    int ctScoreEnd = 0;
    int tScoreEnd = 0;
    std::string endReason;
};

struct PlayerInfo {
    std::string name;
    std::string steamId;
    int team = 0;
    int kills = 0;
    int deaths = 0;
    int assists = 0;
    int totalDamage = 0;
};

struct MatchData {
    std::string mapName;
    std::vector<PlayerInfo> players;
    std::vector<RoundEvent> rounds;
    std::vector<KillEvent> kills;
    std::vector<DamageEvent> damages;
    int totalRounds = 0;
};

struct RatingComponent {
    std::string name;
    double score = 0;
    double weight = 0;
    double rawValue = 0;
    std::string description;
};

struct RatingResult {
    bool valid = false;
    double rating = 0;
    std::string grade;
    double confidence = 0;
    std::string ratingStatus;
    std::vector<RatingComponent> components;
    std::string explanation;
    // 数据来源标记："" / "demo" / "replay"
    // replay 来源时置信度受 GSI 视角限制，前端需诚实展示
    std::string source;
    std::string toJson() const;
};

class RatingEngine {
public:
    RatingResult calculate(const MatchData& data, const std::string& playerSteamId) const;
    static std::string gradeFromRating(double rating);
    static std::string gradeColor(const std::string& grade);
    static void markOpeningKills(MatchData& data);

private:
    double calcOpeningKill(const MatchData& data, const std::string& steamId) const;
    double calcClutch(const MatchData& data, const std::string& steamId) const;
    double calcTrade(const MatchData& data, const std::string& steamId) const;
    double calcHeadshot(const MatchData& data, const std::string& steamId) const;
    double calcDamageEfficiency(const MatchData& data, const std::string& steamId) const;
    double calcRoundImpact(const MatchData& data, const std::string& steamId) const;
    double calcConfidence(const MatchData& data, const std::string& steamId) const;
    static double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
    static double lerp(double a, double b, double t) { return a + (b - a) * clamp01(t); }
};

} // namespace ezcs2