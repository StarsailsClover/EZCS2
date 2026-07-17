#include "BallisticVisualizer.hpp"
#include <cmath>
#include <chrono>
#include <mutex>

namespace ezcs2 {

// 武器后坐力模式
static std::vector<RecoilPattern> weaponPatterns = {
    {17, "AK-47", {{0,0},{-1,-2},{-2,-3},{-2,-5},{-3,-6},{-3,-8},{-4,-9},{-4,-10},{-5,-11},{-5,-12},{-6,-13}}, 12, 1.0f},
    {23, "M4A4", {{0,0},{-1,-1},{-1,-2},{-2,-3},{-2,-4},{-3,-5},{-3,-6},{-4,-7},{-4,-8}}, 10, 0.9f},
    {26, "M4A1-S", {{0,0},{-1,-1},{-2,-3},{-2,-4},{-3,-5}}, 7, 0.85f},
};

class BallisticVisualizer::Impl {
public:
    PlayerDataCollector* collector = nullptr;
    bool enabled = false;
    bool isRecording = false;
    std::vector<BulletPoint> currentBurst;
    RecoilPattern currentPattern;
    std::thread workerThread;
    std::atomic<bool> running{false};

    void StartRecording(int weaponId) {
        currentBurst.clear();
        isRecording = true;
        currentPattern = GetPattern(weaponId);
    }

    void StopRecording() {
        isRecording = false;
    }

    void AddBullet(float x, float y) {
        if (!isRecording) return;
        BulletPoint bp;
        bp.position[0] = x;
        bp.position[1] = y;
        bp.position[2] = 0;
        bp.time = 0;
        bp.bulletIndex = currentBurst.size();
        currentBurst.push_back(bp);
    }

    RecoilPattern GetPattern(int weaponId) {
        for (const auto& p : weaponPatterns) {
            if (p.weaponId == weaponId) return p;
        }
        return {0, "Unknown", {{0,0}}, 1, 1.0f};
    }

    void Worker() {
        while (running) {
            if (isRecording && !currentBurst.empty()) {
                // 分析数据
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    }
};

BallisticVisualizer::BallisticVisualizer() : pImpl(new Impl()) {}
BallisticVisualizer::~BallisticVisualizer() {
    if (pImpl) {
        pImpl->running = false;
        if (pImpl->workerThread.joinable()) {
            pImpl->workerThread.join();
        }
        delete pImpl;
    }
}

void BallisticVisualizer::initialize(PlayerDataCollector* collector) {
    pImpl->collector = collector;
    pImpl->running = true;
    pImpl->workerThread = std::thread(&Impl::Worker, pImpl);
}

void BallisticVisualizer::update() {
    // 更新弹道数据
}

void BallisticVisualizer::setEnabled(bool enabled) {
    pImpl->enabled = enabled;
}

bool BallisticVisualizer::isEnabled() const {
    return pImpl->enabled;
}

BallisticData BallisticVisualizer::getData() const {
    BallisticData data;
    data.shotsInBurst = static_cast<int>(pImpl->currentBurst.size());
    data.isControlling = pImpl->isRecording;
    return data;
}

void BallisticVisualizer::reset() {
    pImpl->currentBurst.clear();
    pImpl->isRecording = false;
}

bool BallisticVisualizer::isRecording() const {
    return pImpl->isRecording;
}

void BallisticVisualizer::renderBallisticGraph(float width, float height) {
    // ImGui绘制
}

} // namespace ezcs2