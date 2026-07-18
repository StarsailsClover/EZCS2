#pragma once

// EZCS2 Replay Recorder (Phase 3 - 非 Prime Demo 生成)
//
// 目的：非 Prime 玩家无法使用 CS2 官方 .dem 录制功能，因此通过 GSI 高频采样
//      重建"伪事件级"数据，喂给 RatingEngine 计算 D-S++ 评分。
//
// 合规性：
//   - 数据源仅来自 CS2 官方 GSI 协议（聚合统计 + 回合级数据）
//   - 不进行任何内存注入或进程操作
//   - 不伪造 .dem 二进制格式；产物为 EZCS2 自有 replay JSON
//
// 局限性（诚实标注）：
//   - GSI 只推送本地玩家视角，无法获取全队击杀序列
//   - 无法获取武器名、攻击者/受害者精确配对、tick 精确时间戳
//   - 因此 clutch / trade 评分会落入中性区（RatingEngine 已对缺数据返回 50.0）
//   - rating_status 标记为 "replay_based_low_fidelity"，置信度自动降一档
//
// 数据流：
//   main loop -> feedSnapshot(snapshot) -> state-diff -> 伪事件累积
//                                              ↓
//   stopRecording() -> exportToMatchData(out) -> RatingEngine.calculate

#include <string>
#include <vector>
#include <mutex>
#include <atomic>
#include <cstdint>
#include "../gsi/GSIServer.hpp"
#include "../rating/RatingEngine.hpp"

namespace ezcs2 {

struct ReplayMetadata {
    std::string recorderName;       // 录制开始时的玩家名
    std::string steamId;            // 本地玩家 steamid
    std::string mapName;
    std::string startedAt;          // ISO8601
    std::string endedAt;
    int snapshotCount = 0;
    int roundsCaptured = 0;
};

class ReplayRecorder {
public:
    ReplayRecorder();
    ~ReplayRecorder();

    // 开始录制；label 仅用于元数据展示
    void startRecording(const std::string& label = "");
    // 停止录制并锁定数据；之后可导出
    void stopRecording();
    bool isRecording() const { return recording_.load(); }

    // 喂入最新 GSI snapshot；非录制态直接返回
    // 线程安全：可由 GSI 回调或主循环调用
    void feedSnapshot(const CompetitiveSnapshot& snap);

    // 导出为 MatchData，供 RatingEngine 消费
    // 返回空字符串表示成功；非空表示错误描述
    std::string exportToMatchData(MatchData& out) const;

    // 导出为 EZCS2 Replay JSON（含 metadata + MatchData + rating_status 标记）
    std::string exportToJson() const;

    // 状态 JSON（用于 /api/replay/status）
    std::string statusJson() const;

    // 清空录制数据（不改变录制状态）
    void clear();

private:
    struct RoundAccumulator {
        int roundNumber = 0;
        int roundKills = 0;          // 来自 GSI round_kills
        int roundHeadshots = 0;      // 来自 GSI round_killhs
        int roundDamage = 0;         // 来自 GSI round_totaldmg
        int ctScoreEnd = 0;
        int tScoreEnd = 0;
        std::string winTeam;         // "CT" / "T" / ""
        std::string startPhase;
        bool closed = false;         // 是否已结算到 MatchData
    };

    mutable std::mutex mutex_;
    std::atomic<bool> recording_{false};
    std::string label_;

    ReplayMetadata metadata_;
    std::vector<CompetitiveSnapshot> snapshots_;
    std::vector<RoundEvent> rounds_;
    std::vector<KillEvent> kills_;
    std::vector<DamageEvent> damages_;
    PlayerInfo localPlayer_;

    // 当前回合的累计器（用于检测回合切换并结算）
    RoundAccumulator currentRound_;
    bool hasCurrentRound_ = false;

    // 上一个 snapshot 的关键字段，用于 state-diff
    int prevRoundNumber_ = 0;
    std::string prevRoundPhase_;
    bool prevValid_ = false;

    // 把当前 currentRound_ 结算为 MatchData 事件
    void closeCurrentRound(const CompetitiveSnapshot& snap);
    // 根据 GSI win_team 字符串映射到 team int（与 RatingEngine TEAM_T=2 / TEAM_CT=3 对齐）
    static int teamFromString(const std::string& s);
    static std::string isoNowLocal();
};

} // namespace ezcs2
