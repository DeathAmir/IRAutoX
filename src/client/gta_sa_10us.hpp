#pragma once
#include <cstdint>
#include <windows.h>

namespace gta10us {
inline constexpr uintptr_t ImageBase = 0x00400000;
inline constexpr uintptr_t FindPlayerPed = 0x0056E210;
inline constexpr uintptr_t CStreaming_RequestModel = 0x004087E0;
inline constexpr uintptr_t CWorld_Add = 0x00563B10;
inline constexpr uintptr_t CWorld_Remove = 0x00563C10;
inline constexpr uintptr_t CPlayerPed_Ctor = 0x0060D5B0;
inline constexpr uintptr_t CPlayerPed_RemovePlayerPed = 0x006094A0;
inline constexpr uintptr_t CPlayerPed_ReactivatePlayerPed = 0x00609540;
inline constexpr uintptr_t CWorld_Players = 0x00B7CD98;
inline constexpr uintptr_t PedPool = 0x00B74490;
inline constexpr uintptr_t VehiclePool = 0x00B74494;
inline constexpr uintptr_t TimeScale = 0x00B7CB84;
inline constexpr uintptr_t GameGravity = 0x00863984;
inline constexpr uintptr_t ModelInfoPointers = 0x00A9B0C8;
inline constexpr uintptr_t CEntity_Matrix = 0x14;
inline constexpr uintptr_t CMatrixLink_Position = 0x30;
inline constexpr uintptr_t CPed_Health = 0x540;
inline constexpr uintptr_t CPed_Armour = 0x548;
inline constexpr uintptr_t CPlayerInfo_Ped = 0x00;

inline bool IsSupportedExecutable() {
    auto* base = reinterpret_cast<const unsigned char*>(ImageBase);
    __try {
        return base[0] == 'M' && base[1] == 'Z' &&
               *reinterpret_cast<const uint32_t*>(ImageBase + 0x3C) < 0x100000;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

inline uintptr_t Runtime(uintptr_t va) {
    return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + (va - ImageBase);
}

struct Vec3 { float x, y, z; };
struct MatrixLink {
    unsigned char pad[0x30];
    Vec3 pos;
};
}
