#pragma once

#include <cstddef>
#include <cstdint>

// CS2偏移量 - 从cs2-dumper项目获取
// 这些偏移用于ReadProcessMemory读取本地玩家数据

namespace cs2_dumper {
namespace offsets {

// Client.dll 全局偏移
namespace client_dll {
    constexpr std::ptrdiff_t dwEntityList = 0x1A1F1E8;
    constexpr std::ptrdiff_t dwGlobalVars = 0x1B7D408;
    constexpr std::ptrdiff_t dwLocalPlayerController = 0x1A6F480;
    constexpr std::ptrdiff_t dwLocalPlayerPawn = 0x186FF30;
    constexpr std::ptrdiff_t dwPlatFloatTable = 0x867A48;
    constexpr std::ptrdiff_t dwViewAngles = 0x1BAD9D8;
    constexpr std::ptrdiff_t dwViewMatrix = 0x1A1FCB0;
}

// Engine2.dll 偏移
namespace engine2_dll {
    constexpr std::ptrdiff_t dwBuildNumber = 0x562D4;
    constexpr std::ptrdiff_t dwWindowHeight = 0x601E44;
    constexpr std::ptrdiff_t dwWindowWidth = 0x601E40;
}

// InputSystem.dll 偏移
namespace inputsystem_dll {
    constexpr std::ptrdiff_t dwInputSystem = 0x356E0;
}

} // namespace offsets
} // namespace cs2_dumper

// 实体偏移 - 用于读取玩家实体数据
namespace EntityOffsets {
    // C_BaseEntity
    constexpr std::ptrdiff_t m_iTeamNum = 0x3CB;
    constexpr std::ptrdiff_t m_vecOrigin = 0x1224;
    
    // C_BasePlayerPawn
    constexpr std::ptrdiff_t m_vOldOrigin = 0x127C;
    constexpr std::ptrdiff_t m_vecVelocity = 0x400;
    constexpr std::ptrdiff_t m_aimPunchAngle = 0x1780;
    constexpr std::ptrdiff_t m_iShotsFired = 0x23FC;
    constexpr std::ptrdiff_t m_iHealth = 0x344;
    constexpr std::ptrdiff_t m_fFlags = 0x3D4;
    constexpr std::ptrdiff_t m_pWeaponServices = 0x13C0;
    constexpr std::ptrdiff_t m_pClippingWeapon = 0x12B8;
    constexpr std::ptrdiff_t m_flFOV = 0x210;
    constexpr std::ptrdiff_t m_flFOVSensitivityMultiplier = 0x23C;
    
    // CPlayerWeaponService
    constexpr std::ptrdiff_t m_hActiveWeapon = 0x58;
    constexpr std::ptrdiff_t m_iAmmo = 0x7C8;
}

// 武器偏移
namespace WeaponOffsets {
    constexpr std::ptrdiff_t m_iItemDefinitionIndex = 0x1BA;
    constexpr std::ptrdiff_t m_iClip1 = 0x15B8;
    constexpr std::ptrdiff_t m_pReserveAmmo = 0x15BC;
    constexpr std::ptrdiff_t m_zoomLevel = 0x150;
}

// 武器ID枚举
enum class WeaponID : uint16_t {
    UNKNOWN = 0,
    // 手枪
    WEAPON_GLOCK = 1,
    WEAPON_HKP2000 = 2,
    WEAPON_USP_SILENCER = 3,
    WEAPON_ELITE = 4,
    WEAPON_P250 = 6,
    WEAPON_TEC9 = 8,
    WEAPON_FIVESEVEN = 9,
    WEAPON_DEAGLE = 11,
    WEAPON_REVOLVER = 12,
    // 步枪
    WEAPON_AK47 = 17,
    WEAPON_AUG = 18,
    WEAPON_AWP = 19,
    WEAPON_FAMAS = 20,
    WEAPON_G3SG1 = 21,
    WEAPON_GALILAR = 22,
    WEAPON_M4A1 = 23,
    WEAPON_SCAR20 = 24,
    WEAPON_SG556 = 25,
    WEAPON_M4A1_SILENCER = 26,
    // 冲锋枪
    WEAPON_MAC10 = 14,
    WEAPON_MP5SD = 15,
    WEAPON_MP7 = 16,
    WEAPON_MP9 = 27,
    WEAPON_BIZON = 28,
    WEAPON_P90 = 29,
    // 霰弹枪
    WEAPON_NOVA = 35,
    WEAPON_SAWEDOFF = 36,
    WEAPON_MAG7 = 37,
    WEAPON_XM1014 = 38,
    // 机枪
    WEAPON_NEGEV = 39,
    WEAPON_M249 = 40,
    // 狙击枪
    WEAPON_SSG08 = 30,
    // 刀具
    WEAPON_KNIFE = 41,
    WEAPON_KNIFE_T = 42,
    WEAPON_KNIFE_BAYONET = 43,
    // 投掷物
    WEAPON_HEGRENADE = 44,
    WEAPON_SMOKEGRENADE = 45,
    WEAPON_FLASHBANG = 46,
    WEAPON_MOLOTOV = 64,
    WEAPON_DECOY = 47,
    WEAPON_INCGRENADE = 48,
    WEAPON_C4 = 49
};

// 获取武器名称
inline const char* GetWeaponName(uint16_t weaponId) {
    switch (static_cast<WeaponID>(weaponId)) {
        case WeaponID::WEAPON_GLOCK: return "Glock";
        case WeaponID::WEAPON_HKP2000: return "P2000";
        case WeaponID::WEAPON_USP_SILENCER: return "USP-S";
        case WeaponID::WEAPON_ELITE: return "Dual Berettas";
        case WeaponID::WEAPON_P250: return "P250";
        case WeaponID::WEAPON_TEC9: return "Tec-9";
        case WeaponID::WEAPON_FIVESEVEN: return "Five-SeveN";
        case WeaponID::WEAPON_DEAGLE: return "Desert Eagle";
        case WeaponID::WEAPON_REVOLVER: return "R8 Revolver";
        case WeaponID::WEAPON_AK47: return "AK-47";
        case WeaponID::WEAPON_AUG: return "AUG";
        case WeaponID::WEAPON_AWP: return "AWP";
        case WeaponID::WEAPON_FAMAS: return "FAMAS";
        case WeaponID::WEAPON_G3SG1: return "G3SG1";
        case WeaponID::WEAPON_GALILAR: return "Galil AR";
        case WeaponID::WEAPON_M4A1: return "M4A4";
        case WeaponID::WEAPON_SCAR20: return "SCAR-20";
        case WeaponID::WEAPON_SG556: return "SG 553";
        case WeaponID::WEAPON_M4A1_SILENCER: return "M4A1-S";
        case WeaponID::WEAPON_MAC10: return "MAC-10";
        case WeaponID::WEAPON_MP5SD: return "MP5-SD";
        case WeaponID::WEAPON_MP7: return "MP7";
        case WeaponID::WEAPON_MP9: return "MP9";
        case WeaponID::WEAPON_BIZON: return "PP-Bizon";
        case WeaponID::WEAPON_P90: return "P90";
        case WeaponID::WEAPON_NOVA: return "Nova";
        case WeaponID::WEAPON_SAWEDOFF: return "Sawed-Off";
        case WeaponID::WEAPON_MAG7: return "MAG-7";
        case WeaponID::WEAPON_XM1014: return "XM1014";
        case WeaponID::WEAPON_NEGEV: return "Negev";
        case WeaponID::WEAPON_M249: return "M249";
        case WeaponID::WEAPON_SSG08: return "SSG 08";
        case WeaponID::WEAPON_KNIFE: return "Knife";
        case WeaponID::WEAPON_KNIFE_T: return "Knife";
        case WeaponID::WEAPON_KNIFE_BAYONET: return "Bayonet";
        case WeaponID::WEAPON_HEGRENADE: return "HE Grenade";
        case WeaponID::WEAPON_SMOKEGRENADE: return "Smoke Grenade";
        case WeaponID::WEAPON_FLASHBANG: return "Flashbang";
        case WeaponID::WEAPON_MOLOTOV: return "Molotov";
        case WeaponID::WEAPON_DECOY: return "Decoy";
        case WeaponID::WEAPON_INCGRENADE: return "Incendiary";
        case WeaponID::WEAPON_C4: return "C4";
        default: return "Unknown";
    }
}