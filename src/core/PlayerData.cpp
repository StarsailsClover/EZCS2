#include "PlayerData.hpp"
#include "../utils/MemoryReader.hpp"
#include <offsets.hpp>
#include <thread>
#include <atomic>
#include <mutex>
#include <cmath>
#include <deque>
#include <chrono>
#include <Windows.h>

namespace ezcs2 {

namespace EntityOffsets {
    constexpr std::ptrdiff_t m_vOldOrigin = 0x127C;
    constexpr std::ptrdiff_t m_vecVelocity = 0x400;
    constexpr std::ptrdiff_t m_aimPunchAngle = 0x1780;
    constexpr std::ptrdiff_t m_iShotsFired = 0x23FC;
    constexpr std::ptrdiff_t m_iHealth = 0x344;
    constexpr std::ptrdiff_t m_fFlags = 0x3D4;
    constexpr std::ptrdiff_t m_pClippingWeapon = 0x12B8;
    constexpr std::ptrdiff_t m_iTeamNum = 0x3CB;
}

namespace WeaponOffsets {
    constexpr std::ptrdiff_t m_iItemDefinitionIndex = 0x1BA;
    constexpr std::ptrdiff_t m_iClip1 = 0x15B8;
    constexpr std::ptrdiff_t m_pReserveAmmo = 0x15BC;
    constexpr std::ptrdiff_t m_zoomLevel = 0x150;
}

PlayerDataCollector::PlayerDataCollector() : running_(false) {
    reader_ = std::make_unique<MemoryReader>();
}

PlayerDataCollector::~PlayerDataCollector() {
    stop();
}

bool PlayerDataCollector::start() {
    if (running_) return true;
    
    if (!reader_->attach()) {
        return false;
    }
    
    running_ = true;
    collectorThread_ = std::thread([this]() {
        while (running_) {
            if (reader_->isAttached()) {
                updatePlayerData();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    });
    
    return true;
}

void PlayerDataCollector::stop() {
    if (!running_) return;
    running_ = false;
    if (collectorThread_.joinable()) {
        collectorThread_.join();
    }
    reader_->detach();
}

void PlayerDataCollector::updatePlayerData() {
    using namespace EntityOffsets;
    using namespace cs2_dumper::offsets;
    
    uintptr_t pawn = reader_->getLocalPlayerPawn();
    if (!pawn) return;
    
    LocalPlayerData data;
    
    reader_->read(pawn + m_vOldOrigin, data.position[0]);
    reader_->read(pawn + m_vOldOrigin + 4, data.position[1]);
    reader_->read(pawn + m_vOldOrigin + 8, data.position[2]);
    
    reader_->read(pawn + m_vecVelocity, data.velocity[0]);
    reader_->read(pawn + m_vecVelocity + 4, data.velocity[1]);
    reader_->read(pawn + m_vecVelocity + 8, data.velocity[2]);
    
    data.horizontalSpeed = std::sqrt(
        data.velocity[0] * data.velocity[0] + 
        data.velocity[1] * data.velocity[1]
    );
    
    reader_->read(pawn + m_aimPunchAngle, data.aimPunch[0]);
    reader_->read(pawn + m_aimPunchAngle + 4, data.aimPunch[1]);
    
    DWORD shotsFired = 0;
    if (reader_->read(pawn + m_iShotsFired, shotsFired)) {
        data.shotsFired = static_cast<int>(shotsFired);
        data.isFiring = shotsFired > 0;
    }
    
    reader_->read(pawn + m_iHealth, data.health);
    reader_->read(pawn + m_iTeamNum, data.teamNum);
    
    reader_->read(pawn + m_fFlags, data.isInAir);
    data.isInAir = !(data.isInAir & 1);
    
    uintptr_t weaponPtr = 0;
    if (reader_->read(pawn + m_pClippingWeapon, weaponPtr) && weaponPtr) {
        WORD weaponIdx = 0;
        reader_->read(weaponPtr + WeaponOffsets::m_iItemDefinitionIndex, weaponIdx);
        data.weaponIdx = static_cast<int>(weaponIdx);
        data.weaponName = GetWeaponName(data.weaponIdx);
        
        reader_->read(weaponPtr + WeaponOffsets::m_iClip1, data.ammo);
        reader_->read(weaponPtr + WeaponOffsets::m_pReserveAmmo, data.reserveAmmo);
        reader_->read(weaponPtr + WeaponOffsets::m_zoomLevel, data.isScoped);
    }
    
    data.isAlive = data.health > 0;
    
    uintptr_t clientBase = reader_->getClientBase();
    if (clientBase) {
        reader_->read(clientBase + client_dll::dwViewAngles, data.viewAngles[0]);
        reader_->read(clientBase + client_dll::dwViewAngles + 4, data.viewAngles[1]);
    }
    
    {
        std::lock_guard<std::mutex> lock(mutex_);
        currentData_ = data;
        
        DataPoint point;
        point.timestamp = std::chrono::steady_clock::now();
        point.data = data;
        history_.push_back(point);
        
        const size_t MAX_HISTORY_SIZE = 30 * 60;
        while (history_.size() > MAX_HISTORY_SIZE) {
            history_.pop_front();
        }
    }
}

LocalPlayerData PlayerDataCollector::getCurrentData() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return currentData_;
}

std::vector<DataPoint> PlayerDataCollector::getHistory(int durationMs) const {
    std::vector<DataPoint> result;
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto cutoff = std::chrono::steady_clock::now() - 
                  std::chrono::milliseconds(durationMs);
    
    for (const auto& point : history_) {
        if (point.timestamp >= cutoff) {
            result.push_back(point);
        }
    }
    
    return result;
}

} // namespace ezcs2