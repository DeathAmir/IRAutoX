#pragma once
#include <cstdint>
#include <windows.h>
#include <wincrypt.h>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "advapi32.lib")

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
inline constexpr char ExecutableMd5[] = "84a781f30fac7eba030af2497da86930";

inline uintptr_t Runtime(uintptr_t va) {
    return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + (va - ImageBase);
}

inline bool IsSupportedExecutable() {
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(nullptr, path, MAX_PATH)) return false;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    bool valid = false;
    if (CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT) &&
        CryptCreateHash(provider, CALG_MD5, 0, 0, &hash)) {
        BYTE buffer[16384];
        DWORD read = 0;
        bool ok = true;
        while (ReadFile(file, buffer, sizeof(buffer), &read, nullptr) && read) {
            if (!CryptHashData(hash, buffer, read, 0)) { ok = false; break; }
        }
        BYTE digest[16]{};
        DWORD digestSize = sizeof(digest);
        if (ok && CryptGetHashParam(hash, HP_HASHVAL, digest, &digestSize, 0) && digestSize == 16) {
            char hex[33]{};
            for (DWORD i = 0; i < 16; ++i) std::sprintf_s(hex + i * 2, 3, "%02x", digest[i]);
            valid = _stricmp(hex, ExecutableMd5) == 0;
        }
    }
    if (hash) CryptDestroyHash(hash);
    if (provider) CryptReleaseContext(provider, 0);
    CloseHandle(file);
    return valid;
}

struct Vec3 { float x, y, z; };
struct MatrixLink {
    unsigned char pad[0x30];
    Vec3 pos;
};
}
