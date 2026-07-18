#include "PreaimTrainer.hpp"
#include <cmath>
#include <algorithm>
#include <chrono>

namespace ezcs2 {

// 爆头线高度检测的 pitch 阈值（度）
// CS2 中 pitch=0 是水平，负值仰视、正值俯视
// 站在平地对敌头时 pitch 通常接近 0；偏离过大即为看地/看天
static constexpr float PITCH_PERFECT_DEG = 3.0f;   // 爆头线高度
static constexpr float PITCH_GOOD_DEG    = 8.0f;
static constexpr float PITCH_BAD_DEG     = 15.0f;
// 超过 PITCH_BAD_DEG 即 TERRIBLE

// 检查节流间隔（毫秒），避免每帧累加导致 totalChecks 飙升
static constexpr int CHECK_INTERVAL_MS = 200;

class PreaimTrainer::Impl {
public:
    PlayerDataCollector* collector = nullptr;
    bool enabled = false;
    std::vector<PreaimSpot> spots;

    // 统计
    int totalChecks = 0;
    int onTargetCount = 0;
    int perfectCount = 0;
    int goodCount = 0;
    int badCount = 0;
    int terribleCount = 0;
    float deviationSum = 0.0f;
    float bestAccuracy = 0.0f;

    // 节流
    std::chrono::steady_clock::time_point lastCheckTime;
    bool hasLastCheck = false;

    // 上一帧结果（供 getStats 不重置地读取）
    PreaimResult lastResult;
};

PreaimTrainer::PreaimTrainer() : pImpl(new Impl()) {}
PreaimTrainer::~PreaimTrainer() { delete pImpl; }

void PreaimTrainer::initialize(PlayerDataCollector* collector) {
    pImpl->collector = collector;
}

bool PreaimTrainer::loadSpots(const std::string& map) {
    // TODO: 后续按 map 加载点位库（dust2/mirage/inferno 常见预瞄点）
    // 当前仅基于爆头线 pitch 检测，不依赖点位库
    (void)map;
    return true;
}

// 根据 pitch 偏离判定质量
static PreaimResult::Quality evaluatePitch(float pitchDeg) {
    float absPitch = std::fabs(pitchDeg);
    if (absPitch < PITCH_PERFECT_DEG) return PreaimResult::Quality::PERFECT;
    if (absPitch < PITCH_GOOD_DEG)    return PreaimResult::Quality::GOOD;
    if (absPitch < PITCH_BAD_DEG)     return PreaimResult::Quality::BAD;
    return PreaimResult::Quality::TERRIBLE;
}

static float qualityToAccuracy(PreaimResult::Quality q) {
    switch (q) {
        case PreaimResult::Quality::PERFECT:  return 100.0f;
        case PreaimResult::Quality::GOOD:     return 75.0f;
        case PreaimResult::Quality::BAD:      return 40.0f;
        case PreaimResult::Quality::TERRIBLE:
        default:                              return 10.0f;
    }
}

static const char* qualityToFeedback(PreaimResult::Quality q) {
    switch (q) {
        case PreaimResult::Quality::PERFECT:  return "爆头线高度 OK";
        case PreaimResult::Quality::GOOD:     return "预瞄高度可接受";
        case PreaimResult::Quality::BAD:      return "准星偏离爆头线（看地/看天）";
        case PreaimResult::Quality::TERRIBLE:
        default:                              return "预瞄严重偏离，请调整准星高度";
    }
}

PreaimResult PreaimTrainer::update() {
    PreaimResult result;
    if (!pImpl->enabled || !pImpl->collector) {
        return result;
    }

    // 节流：避免每帧累加 totalChecks
    auto now = std::chrono::steady_clock::now();
    if (pImpl->hasLastCheck) {
        auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - pImpl->lastCheckTime).count();
        if (elapsedMs < CHECK_INTERVAL_MS) {
            return pImpl->lastResult;
        }
    }
    pImpl->lastCheckTime = now;
    pImpl->hasLastCheck = true;

    LocalPlayerData data = pImpl->collector->getCurrentData();
    if (!data.isAlive) {
        // 死亡时不计入统计，但返回上一帧结果
        return pImpl->lastResult;
    }

    // pitch 单位是度（CS2 viewAngles[0] 即 pitch）
    float pitch = data.viewAngles[0];
    PreaimResult::Quality q = evaluatePitch(pitch);
    float absPitch = std::fabs(pitch);

    result.quality = q;
    result.deviation = absPitch;
    result.accuracy = qualityToAccuracy(q);
    result.isOnTarget = (q == PreaimResult::Quality::PERFECT || q == PreaimResult::Quality::GOOD);
    result.feedback = qualityToFeedback(q);

    // 累计统计
    pImpl->totalChecks++;
    if (result.isOnTarget) pImpl->onTargetCount++;
    switch (q) {
        case PreaimResult::Quality::PERFECT:  pImpl->perfectCount++; break;
        case PreaimResult::Quality::GOOD:     pImpl->goodCount++; break;
        case PreaimResult::Quality::BAD:      pImpl->badCount++; break;
        case PreaimResult::Quality::TERRIBLE: pImpl->terribleCount++; break;
    }
    pImpl->deviationSum += absPitch;
    if (result.accuracy > pImpl->bestAccuracy) {
        pImpl->bestAccuracy = result.accuracy;
    }

    // 填充统计字段
    result.totalChecks = pImpl->totalChecks;
    result.onTargetCount = pImpl->onTargetCount;
    result.perfectCount = pImpl->perfectCount;
    result.goodCount = pImpl->goodCount;
    result.badCount = pImpl->badCount;
    result.terribleCount = pImpl->terribleCount;
    result.averageDeviation = pImpl->totalChecks > 0
        ? pImpl->deviationSum / pImpl->totalChecks : 0.0f;
    result.bestAccuracy = pImpl->bestAccuracy;

    pImpl->lastResult = result;
    return result;
}

void PreaimTrainer::setEnabled(bool enabled) { pImpl->enabled = enabled; }
bool PreaimTrainer::isEnabled() const { return pImpl->enabled; }

void PreaimTrainer::resetStats() {
    pImpl->totalChecks = 0;
    pImpl->onTargetCount = 0;
    pImpl->perfectCount = 0;
    pImpl->goodCount = 0;
    pImpl->badCount = 0;
    pImpl->terribleCount = 0;
    pImpl->deviationSum = 0.0f;
    pImpl->bestAccuracy = 0.0f;
    pImpl->hasLastCheck = false;
    pImpl->lastResult = PreaimResult{};
}

void PreaimTrainer::setResultCallback(std::function<void(const PreaimResult&)> cb) {
    // 当前不触发回调（避免每 200ms 调一次），保留接口供未来扩展
    (void)cb;
}

PreaimResult PreaimTrainer::getStats() const {
    PreaimResult r = pImpl->lastResult;
    r.totalChecks = pImpl->totalChecks;
    r.onTargetCount = pImpl->onTargetCount;
    r.perfectCount = pImpl->perfectCount;
    r.goodCount = pImpl->goodCount;
    r.badCount = pImpl->badCount;
    r.terribleCount = pImpl->terribleCount;
    r.averageDeviation = pImpl->totalChecks > 0
        ? pImpl->deviationSum / pImpl->totalChecks : 0.0f;
    r.bestAccuracy = pImpl->bestAccuracy;
    return r;
}

} // namespace