// EZCS2 Replay Recorder Implementation
// 基于 GSI state-diff 重建伪事件级 MatchData。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "ReplayRecorder.hpp"
#include <Windows.h>
#include <nlohmann/json.hpp>
#include <chrono>
#include <ctime>
#include <sstream>
#include <algorithm>

namespace ezcs2 {

using json = nlohmann::json;

// 与 RatingEngine.cpp 对齐
static constexpr int TEAM_T = 2;
static constexpr int TEAM_CT = 3;

ReplayRecorder::ReplayRecorder() = default;
ReplayRecorder::~ReplayRecorder() = default;

// 简易 ISO8601 时间戳（本地时区）
std::string ReplayRecorder::isoNowLocal() {
    using namespace std::chrono;
    auto now = system_clock::now();
    std::time_t t = system_clock::to_time_t(now);
    std::tm tm{};
    localtime_s(&tm, &t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tm);
    return std::string(buf);
}

int ReplayRecorder::teamFromString(const std::string& s) {
    if (s == "CT" || s == "ct") return TEAM_CT;
    if (s == "T" || s == "t") return TEAM_T;
    return 0;
}

void ReplayRecorder::startRecording(const std::string& label) {
    std::lock_guard<std::mutex> lock(mutex_);
    // 清空上一次数据
    snapshots_.clear();
    rounds_.clear();
    kills_.clear();
    damages_.clear();
    localPlayer_ = PlayerInfo{};
    currentRound_ = RoundAccumulator{};
    hasCurrentRound_ = false;
    prevRoundNumber_ = 0;
    prevRoundPhase_.clear();
    prevValid_ = false;
    metadata_ = ReplayMetadata{};
    metadata_.startedAt = isoNowLocal();
    label_ = label;
    recording_.store(true);
}

void ReplayRecorder::stopRecording() {
    // 在锁外清空 atomic flag，再加锁结算最后的回合
    recording_.store(false);
    std::lock_guard<std::mutex> lock(mutex_);
    metadata_.endedAt = isoNowLocal();
    // 如果还有未结算的回合，用最后一份 snapshot 关闭它
    if (hasCurrentRound_ && !currentRound_.closed) {
        CompetitiveSnapshot last;
        if (!snapshots_.empty()) last = snapshots_.back();
        closeCurrentRound(last);
    }
}

void ReplayRecorder::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    snapshots_.clear();
    rounds_.clear();
    kills_.clear();
    damages_.clear();
    localPlayer_ = PlayerInfo{};
    currentRound_ = RoundAccumulator{};
    hasCurrentRound_ = false;
    prevRoundNumber_ = 0;
    prevRoundPhase_.clear();
    prevValid_ = false;
    metadata_ = ReplayMetadata{};
}

void ReplayRecorder::closeCurrentRound(const CompetitiveSnapshot& snap) {
    if (!hasCurrentRound_) return;
    if (currentRound_.closed) return;
    currentRound_.closed = true;

    // 写入 RoundEvent
    RoundEvent re;
    re.roundNumber = currentRound_.roundNumber;
    re.startTick = 0;
    re.endTick = static_cast<std::uint64_t>(currentRound_.roundNumber) * 100000ULL;
    re.winnerTeam = teamFromString(currentRound_.winTeam);
    re.ctScoreEnd = currentRound_.ctScoreEnd;
    re.tScoreEnd = currentRound_.tScoreEnd;
    re.endReason = "replay_based";
    rounds_.push_back(re);

    // 生成本地玩家的伪 KillEvent
    // GSI 无法获取受害者身份或精确 tick，仅按 roundKills 数量生成事件
    // weapon / victim 留空，RatingEngine 会基于本地玩家 steamId 过滤
    const std::string& attacker = localPlayer_.steamId;
    int attackerTeam = localPlayer_.team;
    int victimTeam = (attackerTeam == TEAM_T) ? TEAM_CT :
                     (attackerTeam == TEAM_CT) ? TEAM_T : 0;
    int hsToMark = currentRound_.roundHeadshots;
    for (int i = 0; i < currentRound_.roundKills; ++i) {
        KillEvent ke;
        ke.tick = re.endTick + static_cast<std::uint64_t>(i) + 1;
        ke.roundNumber = currentRound_.roundNumber;
        ke.attackerName = localPlayer_.name;
        ke.attackerSteamId = attacker;
        ke.victimName = "";                       // 不可知
        ke.victimSteamId = "";                    // 不可知
        ke.weapon = "unknown";                    // GSI 不推送武器
        ke.headshot = (i < hsToMark);
        ke.attackerTeam = attackerTeam;
        ke.victimTeam = victimTeam;
        ke.openingKill = (i == 0);                // 本地玩家本回合首杀
        kills_.push_back(ke);
    }

    // 生成本回合聚合 DamageEvent（单条）
    if (currentRound_.roundDamage > 0) {
        DamageEvent de;
        de.tick = re.endTick;
        de.roundNumber = currentRound_.roundNumber;
        de.attackerName = localPlayer_.name;
        de.attackerSteamId = attacker;
        de.victimName = "";
        de.victimSteamId = "";
        de.weapon = "unknown";
        de.damage = currentRound_.roundDamage;
        de.hitgroup = 0;                          // 不可知
        damages_.push_back(de);
    }

    metadata_.roundsCaptured = static_cast<int>(rounds_.size());
}

void ReplayRecorder::feedSnapshot(const CompetitiveSnapshot& snap) {
    if (!recording_.load()) return;
    if (!snap.valid) return;

    std::lock_guard<std::mutex> lock(mutex_);
    snapshots_.push_back(snap);
    metadata_.snapshotCount = static_cast<int>(snapshots_.size());

    // 第一次有效 snapshot：初始化本地玩家身份
    if (!prevValid_) {
        metadata_.recorderName = snap.playerName;
        metadata_.steamId = snap.steamId;
        metadata_.mapName = snap.mapName;
        localPlayer_.name = snap.playerName;
        localPlayer_.steamId = snap.steamId;
        localPlayer_.team = teamFromString(snap.playerTeam);
        prevRoundNumber_ = snap.roundNumber;
        prevRoundPhase_ = snap.roundPhase;
        prevValid_ = true;
        // 初始化第一个回合累计器
        currentRound_ = RoundAccumulator{};
        currentRound_.roundNumber = snap.roundNumber;
        currentRound_.roundKills = snap.roundKills;
        currentRound_.roundHeadshots = snap.roundHeadshots;
        currentRound_.roundDamage = snap.roundDamage;
        currentRound_.ctScoreEnd = snap.ctScore;
        currentRound_.tScoreEnd = snap.tScore;
        currentRound_.winTeam = snap.roundWinner;
        currentRound_.startPhase = snap.roundPhase;
        hasCurrentRound_ = true;
        return;
    }

    // 累计本地玩家聚合统计（取最新值）
    localPlayer_.kills = snap.kills;
    localPlayer_.deaths = snap.deaths;
    localPlayer_.assists = snap.assists;
    metadata_.mapName = snap.mapName;

    // 检测回合切换：roundNumber 变化 或 roundPhase 出现 "over" 后切到新回合
    bool roundChanged = (snap.roundNumber != prevRoundNumber_);
    bool phaseRolled = (prevRoundPhase_ == "over" && snap.roundPhase != "over"
                        && snap.roundPhase != prevRoundPhase_);

    if (roundChanged || phaseRolled) {
        // 先结算旧回合（currentRound_ 已在之前的 feed 中持续更新到上一回合最终值）
        if (hasCurrentRound_ && !currentRound_.closed) {
            closeCurrentRound(snap);
        }
        // 开启新回合累计器
        currentRound_ = RoundAccumulator{};
        currentRound_.roundNumber = snap.roundNumber;
        currentRound_.roundKills = snap.roundKills;
        currentRound_.roundHeadshots = snap.roundHeadshots;
        currentRound_.roundDamage = snap.roundDamage;
        currentRound_.ctScoreEnd = snap.ctScore;
        currentRound_.tScoreEnd = snap.tScore;
        currentRound_.winTeam = snap.roundWinner;
        currentRound_.startPhase = snap.roundPhase;
        hasCurrentRound_ = true;
    } else {
        // 同一回合内：累计取最大值（GSI 可能多次推送）
        if (snap.roundKills > currentRound_.roundKills) currentRound_.roundKills = snap.roundKills;
        if (snap.roundHeadshots > currentRound_.roundHeadshots) currentRound_.roundHeadshots = snap.roundHeadshots;
        if (snap.roundDamage > currentRound_.roundDamage) currentRound_.roundDamage = snap.roundDamage;
        currentRound_.ctScoreEnd = snap.ctScore;
        currentRound_.tScoreEnd = snap.tScore;
        if (!snap.roundWinner.empty()) currentRound_.winTeam = snap.roundWinner;
    }

    prevRoundNumber_ = snap.roundNumber;
    prevRoundPhase_ = snap.roundPhase;
}

std::string ReplayRecorder::exportToMatchData(MatchData& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    out = MatchData{};
    if (snapshots_.empty()) {
        return "no_snapshots_recorded";
    }
    out.mapName = metadata_.mapName;
    out.rounds = rounds_;
    out.kills = kills_;
    out.damages = damages_;
    out.totalRounds = static_cast<int>(rounds_.size());

    // 玩家表：只有本地玩家（GSI 限制）
    // totalDamage 用 damages_ 聚合
    int totalDmg = 0;
    for (const auto& d : damages_) totalDmg += d.damage;
    PlayerInfo pi = localPlayer_;
    pi.totalDamage = totalDmg;
    out.players.push_back(pi);

    return "";
}

std::string ReplayRecorder::exportToJson() const {
    std::lock_guard<std::mutex> lock(mutex_);
    json j;
    j["format"] = "ezcs2-replay";
    j["version"] = 1;
    j["rating_status_hint"] = "replay_based_low_fidelity";
    j["explanation"] = "本 replay 由 GSI state-diff 重建，仅含本地玩家视角的事件级数据。"
                       "clutch/trade 评分受限于数据不全，会落入中性区。";

    json meta;
    meta["recorderName"] = metadata_.recorderName;
    meta["steamId"] = metadata_.steamId;
    meta["mapName"] = metadata_.mapName;
    meta["startedAt"] = metadata_.startedAt;
    meta["endedAt"] = metadata_.endedAt;
    meta["snapshotCount"] = metadata_.snapshotCount;
    meta["roundsCaptured"] = metadata_.roundsCaptured;
    meta["label"] = label_;
    j["metadata"] = meta;

    // MatchData 部分（与 parse_demo.py 输出格式一致）
    json md;
    md["mapName"] = metadata_.mapName;
    md["totalRounds"] = static_cast<int>(rounds_.size());

    json players = json::array();
    {
        int totalDmg = 0;
        for (const auto& d : damages_) totalDmg += d.damage;
        json p;
        p["name"] = localPlayer_.name;
        p["steamId"] = localPlayer_.steamId;
        p["team"] = localPlayer_.team;
        p["kills"] = localPlayer_.kills;
        p["deaths"] = localPlayer_.deaths;
        p["assists"] = localPlayer_.assists;
        p["totalDamage"] = totalDmg;
        players.push_back(p);
    }
    md["players"] = players;

    json roundsArr = json::array();
    for (const auto& r : rounds_) {
        json rj;
        rj["roundNumber"] = r.roundNumber;
        rj["startTick"] = r.startTick;
        rj["endTick"] = r.endTick;
        rj["winnerTeam"] = r.winnerTeam;
        rj["ctScoreEnd"] = r.ctScoreEnd;
        rj["tScoreEnd"] = r.tScoreEnd;
        rj["endReason"] = r.endReason;
        roundsArr.push_back(rj);
    }
    md["rounds"] = roundsArr;

    json killsArr = json::array();
    for (const auto& k : kills_) {
        json kj;
        kj["tick"] = k.tick;
        kj["roundNumber"] = k.roundNumber;
        kj["attackerName"] = k.attackerName;
        kj["attackerSteamId"] = k.attackerSteamId;
        kj["victimName"] = k.victimName;
        kj["victimSteamId"] = k.victimSteamId;
        kj["weapon"] = k.weapon;
        kj["headshot"] = k.headshot;
        kj["attackerTeam"] = k.attackerTeam;
        kj["victimTeam"] = k.victimTeam;
        kj["openingKill"] = k.openingKill;
        killsArr.push_back(kj);
    }
    md["kills"] = killsArr;

    json dmgArr = json::array();
    for (const auto& d : damages_) {
        json dj;
        dj["tick"] = d.tick;
        dj["roundNumber"] = d.roundNumber;
        dj["attackerName"] = d.attackerName;
        dj["attackerSteamId"] = d.attackerSteamId;
        dj["victimName"] = d.victimName;
        dj["victimSteamId"] = d.victimSteamId;
        dj["weapon"] = d.weapon;
        dj["damage"] = d.damage;
        dj["hitgroup"] = d.hitgroup;
        dmgArr.push_back(dj);
    }
    md["damages"] = dmgArr;

    j["matchData"] = md;
    return j.dump();
}

std::string ReplayRecorder::statusJson() const {
    std::lock_guard<std::mutex> lock(mutex_);
    json j;
    j["recording"] = recording_.load();
    j["label"] = label_;
    j["snapshotCount"] = metadata_.snapshotCount;
    j["roundsCaptured"] = metadata_.roundsCaptured;
    j["startedAt"] = metadata_.startedAt;
    j["endedAt"] = metadata_.endedAt;
    j["mapName"] = metadata_.mapName;
    j["playerName"] = metadata_.recorderName;
    j["steamId"] = metadata_.steamId;
    j["rating_status_hint"] = "replay_based_low_fidelity";
    return j.dump();
}

} // namespace ezcs2
