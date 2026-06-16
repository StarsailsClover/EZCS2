// EZCS2
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "BallisticVisualizer.hpp"
#include <cmath>
#include <chrono>
#include <imgui.h>
#include <mutex>

namespace ezcs2 {

// 武器后坐力模式数据库
static std::vector<RecoilPattern> weaponPatterns = {
    // AK-47 后坐力模�?(简化版)
    {17, "AK-47", {
        {0, 0}, {-1, -2}, {-2, -3}, {-2, -5}, {-3, -6}, {-3, -8}, {-4, -9},
        {-4, -10}, {-5, -11}, {-5, -12}, {-6, -13}, {-6, -14}, {-7, -15}
    }, 12, 1.0f},

    // M4A4 后坐力模�?    {23, "M4A4", {
        {0, 0}, {-1, -1}, {-1, -2}, {-2, -3}, {-2, -4}, {-3, -5}, {-3, -6},
        {-4, -7}, {-4, -8}, {-5, -9}, {-5, -10}
    }, 10, 0.9f},

    // M4A1-S 后坐力模�?    {26, "M4A1-S", {
        {0, 0}, {-1, -1}, {-1, -2}, {-2, -3}, {-2, -4}, {-3, -5}, {-3, -6}
    }, 7, 0.85f},

    // Galil AR 后坐力模�?    {22, "Galil AR", {
        {0, 0}, {-1, -2}, {-2, -3}, {-3, -5}, {-4, -6}, {-5, -8}
    }, 6, 1.1f},
};

class BallisticVisualizer::Impl {
public:
    PlayerDataCollector* collector = nullptr;

    bool enabled = false;
    bool isRecording = false;
    std::mutex dataMutex;
    
    // 褰撳墠杩炲皠鏁版嵁
    BallisticData currentData;
    std::deque<BulletPoint> currentBurst;
    std::chrono::steady_clock::time_point burstStartTime;
    int currentShotCount = 0;
    
    // 鍘嗗彶杩炲皠璁板綍
    std::deque<BallisticData> recentSprays;
    
    // 杩炲皠鍒ゅ畾闃堝€?    static constexpr int BURST_COOLDOWN_MS = 500;  // 杩炲皠闂撮殧
    static constexpr int MAX_BURST_SIZE = 30;      // 鏈€澶ц褰曞瓙寮规暟
    
    std::chrono::steady_clock::time_point lastShotTime;
    
    // 璁＄畻鐞嗚寮归亾鐐?    BulletPoint calculateTheoreticalPoint(int bulletIndex, const RecoilPattern& pattern) {
        BulletPoint point;
        point.bulletIndex = bulletIndex;
        point.time = bulletIndex * 0.1f;  // 鍋囪灏勯€?        
        if (bulletIndex < static_cast<int>(pattern.pattern.size())) {
            point.position[0] = pattern.pattern[bulletIndex].first;
            point.position[1] = pattern.pattern[bulletIndex].second;
            point.position[2] = 0;
        } else {
            // 瓒呭嚭妯″紡鑼冨洿锛屼娇鐢ㄦ渶鍚庝竴涓偣
            auto& last = pattern.pattern.back();
            point.position[0] = last.first;
            point.position[1] = last.second;
            point.position[2] = 0;
        }
        
        return point;
    }
    
    // 璁＄畻瀹為檯涓庣悊璁虹殑鍋忓樊
    float calculateDeviation(const std::deque<BulletPoint>& actual, const RecoilPattern& pattern) {
        if (actual.empty() || pattern.pattern.empty()) return 0.0f;
        
        float totalDev = 0.0f;
        int count = 0;
        
        for (size_t i = 0; i < actual.size() && i < pattern.pattern.size(); ++i) {
            float dx = actual[i].position[0] - pattern.pattern[i].first;
            float dy = actual[i].position[1] - pattern.pattern[i].second;
            float dev = std::sqrt(dx * dx + dy * dy);
            totalDev += dev;
            count++;
        }
        
        return count > 0 ? totalDev / count : 0.0f;
    }
    
    // 璁＄畻鎺ф灙璇勫垎
    float calculateControlScore(float deviation, const RecoilPattern& pattern) {
        float maxExpectedDev = pattern.pattern.size() * 5.0f;  // 棰勪及鏈€澶у亸宸?        float score = 100.0f * (1.0f - deviation / maxExpectedDev);
        return std::max(0.0f, std::min(100.0f, score));
    }
};

BallisticVisualizer::BallisticVisualizer()
    : pImpl(new Impl())
{
}

BallisticVisualizer::~BallisticVisualizer() = default;

void BallisticVisualizer::initialize(PlayerDataCollector* collector) {
    pImpl->collector = collector;
}

void BallisticVisualizer::update() {
    if (!pImpl->enabled || !pImpl->collector) return;

    LocalPlayerData data = pImpl->collector->getCurrentData();

    auto now = std::chrono::steady_clock::now();

    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
    // 检测射�?    if (data.isFiring) {
        // 妫€鏌ユ槸鍚︽槸鏂拌繛灏?        auto timeSinceLastShot = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - pImpl->lastShotTime).count();
        
        if (timeSinceLastShot > Impl::BURST_COOLDOWN_MS) {
            // 鏂拌繛灏勫紑濮?            if (pImpl->isRecording && !pImpl->currentBurst.empty()) {
                // 淇濆瓨涓婁竴娆¤繛灏?                BallisticData completedData = pImpl->currentData;
                completedData.actualTrajectory = pImpl->currentBurst;
                completedData.shotsInBurst = pImpl->currentShotCount;
                completedData.sprayTime = timeSinceLastShot / 1000.0f;
                
                // 璁＄畻鎺ф灙璇勫垎
                if (!completedData.theoreticalPattern.pattern.empty()) {
                    completedData.deviation = pImpl->calculateDeviation(
                        pImpl->currentBurst, completedData.theoreticalPattern);
                    completedData.controlScore = pImpl->calculateControlScore(
                        completedData.deviation, completedData.theoreticalPattern);
                }
                
                pImpl->recentSprays.push_back(completedData);
                
                // 闄愬埗鍘嗗彶璁板綍鏁伴噺
                while (pImpl->recentSprays.size() > 10) {
                    pImpl->recentSprays.pop_front();
                }
            }
            
            // 寮€濮嬫柊杩炲皠
            pImpl->isRecording = true;
            pImpl->burstStartTime = now;
            pImpl->currentBurst.clear();
            pImpl->currentShotCount = 0;
            
            // 鑾峰彇褰撳墠姝﹀櫒鐨勫悗鍧愬姏妯″紡
            pImpl->currentData.theoreticalPattern = getPattern(data.weaponIdx);
        }
        
        // 璁板綍寮圭潃鐐?        if (pImpl->isRecording && pImpl->currentShotCount < Impl::MAX_BURST_SIZE) {
            BulletPoint point;
            point.bulletIndex = pImpl->currentShotCount;
            
            // 浣跨敤aimPunch浣滀负鍚庡潗鍔涘亸绉荤殑杩戜技
            point.position[0] = data.aimPunch[1] * 50;  // yaw -> x
            point.position[1] = -data.aimPunch[0] * 50; // pitch -> y (鍙嶅悜)
            point.position[2] = 0;
            
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                now - pImpl->burstStartTime).count();
            point.time = elapsed / 1000.0f;
            
            pImpl->currentBurst.push_back(point);
            pImpl->currentShotCount++;
        }
        
        pImpl->lastShotTime = now;
        pImpl->currentData.isControlling = true;
    } else {
        pImpl->currentData.isControlling = false;
        
        // 杩炲皠缁撴潫鍒ゅ畾
        auto timeSinceLastShot = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - pImpl->lastShotTime).count();
        
        if (pImpl->isRecording && timeSinceLastShot > Impl::BURST_COOLDOWN_MS) {
            pImpl->isRecording = false;
            
            // 淇濆瓨杩炲皠鏁版嵁
            if (!pImpl->currentBurst.empty()) {
                BallisticData completedData = pImpl->currentData;
                completedData.actualTrajectory = pImpl->currentBurst;
                completedData.shotsInBurst = pImpl->currentShotCount;
                completedData.sprayTime = timeSinceLastShot / 1000.0f;
                
                if (!completedData.theoreticalPattern.pattern.empty()) {
                    completedData.deviation = pImpl->calculateDeviation(
                        pImpl->currentBurst, completedData.theoreticalPattern);
                    completedData.controlScore = pImpl->calculateControlScore(
                        completedData.deviation, completedData.theoreticalPattern);
                }
                
                pImpl->recentSprays.push_back(completedData);
                
                while (pImpl->recentSprays.size() > 10) {
                    pImpl->recentSprays.pop_front();
                }
            }
        }
    }
    
    // 鏇存柊褰撳墠鏁版嵁
    pImpl->currentData.actualTrajectory = pImpl->currentBurst;
    pImpl->currentData.shotsInBurst = pImpl->currentShotCount;
}

BallisticData BallisticVisualizer::getData() const {
    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
    return pImpl->currentData;
}

std::vector<BallisticData> BallisticVisualizer::getRecentSprays(int count) const {
    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
    std::vector<BallisticData> result;
    int start = static_cast<int>(pImpl->recentSprays.size()) - count;
    if (start < 0) start = 0;

    for (size_t i = start; i < pImpl->recentSprays.size(); ++i) {
        result.push_back(pImpl->recentSprays[i]);
    }

    return result;
}

void BallisticVisualizer::reset() {
    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
    pImpl->currentBurst.clear();
    pImpl->currentShotCount = 0;
    pImpl->isRecording = false;
    pImpl->currentData = BallisticData();
}

bool BallisticVisualizer::isRecording() const {
    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
    return pImpl->isRecording;
}

RecoilPattern BallisticVisualizer::getPattern(int weaponId) const {
    for (const auto& pattern : weaponPatterns) {
        if (pattern.weaponId == weaponId) {
            return pattern;
        }
    }
    // 杩斿洖榛樿妯″紡
    return {weaponId, "Unknown", {{0, 0}}, 1, 1.0f};
}

void BallisticVisualizer::setEnabled(bool enabled) {
    pImpl->enabled = enabled;
}

bool BallisticVisualizer::isEnabled() const {
    return pImpl->enabled;
}

void BallisticVisualizer::renderBallisticGraph(float width, float height) {
    if (!pImpl->enabled) return;

    std::lock_guard<std::mutex> lock(pImpl->dataMutex);
    ImGui::BeginChild("BallisticGraph", ImVec2(width, height), true);
    
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    
    float centerX = canvasPos.x + canvasSize.x / 2.0f;
    float centerY = canvasPos.y + canvasSize.y / 2.0f;
    
    // 缁樺埗鍧愭爣杞?    drawList->AddLine(
        ImVec2(canvasPos.x, centerY),
        ImVec2(canvasPos.x + canvasSize.x, centerY),
        IM_COL32(100, 100, 100, 255)
    );
    drawList->AddLine(
        ImVec2(centerX, canvasPos.y),
        ImVec2(centerX, canvasPos.y + canvasSize.y),
        IM_COL32(100, 100, 100, 255)
    );
    
    // 缁樺埗鐞嗚寮归亾 (缁胯壊)
    auto& pattern = pImpl->currentData.theoreticalPattern;
    if (!pattern.pattern.empty()) {
        float scale = 3.0f;
        for (size_t i = 1; i < pattern.pattern.size(); ++i) {
            ImVec2 p1(
                centerX + pattern.pattern[i-1].first * scale,
                centerY - pattern.pattern[i-1].second * scale
            );
            ImVec2 p2(
                centerX + pattern.pattern[i].first * scale,
                centerY - pattern.pattern[i].second * scale
            );
            drawList->AddLine(p1, p2, IM_COL32(100, 255, 100, 200), 2.0f);
        }
    }
    
    // 缁樺埗瀹為檯寮归亾 (绾㈣壊)
    if (pImpl->currentBurst.size() > 1) {
        float scale = 3.0f;
        for (size_t i = 1; i < pImpl->currentBurst.size(); ++i) {
            ImVec2 p1(
                centerX + pImpl->currentBurst[i-1].position[0] * scale,
                centerY - pImpl->currentBurst[i-1].position[1] * scale
            );
            ImVec2 p2(
                centerX + pImpl->currentBurst[i].position[0] * scale,
                centerY - pImpl->currentBurst[i].position[1] * scale
            );
            drawList->AddLine(p1, p2, IM_COL32(255, 100, 100, 255), 2.0f);
            
            // 缁樺埗鐐?            drawList->AddCircleFilled(p2, 3.0f, IM_COL32(255, 100, 100, 255));
        }
    }
    
    // 鏄剧ず缁熻淇℃伅
    ImGui::Text("Weapon: %s", pattern.weaponName.c_str());
    ImGui::Text("Shots: %d", pImpl->currentShotCount);
    if (pImpl->currentData.controlScore > 0) {
        ImVec4 scoreColor = pImpl->currentData.controlScore > 70 ? 
            ImVec4(0, 1, 0, 1) : pImpl->currentData.controlScore > 40 ? 
            ImVec4(1, 1, 0, 1) : ImVec4(1, 0, 0, 1);
        ImGui::TextColored(scoreColor, "Control Score: %.1f", pImpl->currentData.controlScore);
    }
    
    ImGui::EndChild();
}

} // namespace ezcs2
