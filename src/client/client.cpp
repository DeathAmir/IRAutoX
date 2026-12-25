#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <atomic>
#include "gta_sa_10us.hpp"

#pragma comment(lib, "ws2_32.lib")
#pragma pack(push, 1)
struct Packet {
    uint32_t magic;
    uint8_t type;
    uint8_t reserved[3];
    uint32_t id;
    float x, y, z, heading;
};
#pragma pack(pop)

static constexpr uint32_t MAGIC = 0x58524149;
static constexpr uint8_t HELLO = 1;
static constexpr uint8_t UPDATE = 2;
static constexpr uint8_t SNAPSHOT = 3;
static std::atomic<bool> running{true};
static SOCKET net = INVALID_SOCKET;
static sockaddr_in server{};
static uint32_t player_id = 0;

static bool read_local_position(float& x, float& y, float& z) {
    using FindPedFn = void* (__cdecl*)(int);
    auto fn = reinterpret_cast<FindPedFn>(gta10us::Runtime(gta10us::FindPlayerPed));
    void* ped = fn(-1);
    if (!ped) return false;
    auto matrix = *reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(ped) + gta10us::CEntity_Matrix);
    if (!matrix) return false;
    auto* pos = reinterpret_cast<gta10us::Vec3*>(matrix + gta10us::CMatrixLink_Position);
    __try { x = pos->x; y = pos->y; z = pos->z; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return x == x && y == y && z == z;
}

static DWORD WINAPI network_thread(void*) {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;
    net = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (net == INVALID_SOCKET) { WSACleanup(); return 2; }
    u_long nb = 1; ioctlsocket(net, FIONBIO, &nb);
    wchar_t config[MAX_PATH]{};
    GetEnvironmentVariableW(L"IRAUTOX_SERVER", config, MAX_PATH);
    wchar_t host[128] = L"127.0.0.1";
    wchar_t portText[16] = L"7777";
    if (config[0]) {
        wchar_t* colon = wcschr(config, L':');
        if (colon) { *colon = 0; wcscpy_s(host, config); wcscpy_s(portText, colon + 1); }
    }
    server.sin_family = AF_INET;
    server.sin_port = htons(static_cast<u_short>(_wtoi(portText)));
    char narrow[128]{};
    WideCharToMultiByte(CP_UTF8, 0, host, -1, narrow, sizeof(narrow), nullptr, nullptr);
    if (InetPtonA(AF_INET, narrow, &server.sin_addr) != 1) {
        closesocket(net); WSACleanup(); return 3;
    }
    Packet hello{}; hello.magic = MAGIC; hello.type = HELLO;
    sendto(net, reinterpret_cast<const char*>(&hello), sizeof(hello), 0,
           reinterpret_cast<sockaddr*>(&server), sizeof(server));
    auto last = GetTickCount64();
    while (running.load()) {
        Packet incoming{};
        sockaddr_in from{}; int fromLen = sizeof(from);
        int got = recvfrom(net, reinterpret_cast<char*>(&incoming), sizeof(incoming), 0,
                           reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (got == sizeof(Packet) && incoming.magic == MAGIC) {
            if (incoming.type == HELLO) player_id = incoming.id;
            if (incoming.type == SNAPSHOT) {
                // Remote-player rendering is intentionally kept out of this networking milestone.
            }
        }
        if (GetTickCount64() - last >= 50 && player_id) {
            Packet update{}; update.magic = MAGIC; update.type = UPDATE; update.id = player_id;
            if (read_local_position(update.x, update.y, update.z))
                sendto(net, reinterpret_cast<const char*>(&update), sizeof(update), 0,
                       reinterpret_cast<sockaddr*>(&server), sizeof(server));
            last = GetTickCount64();
        }
        Sleep(2);
    }
    closesocket(net); WSACleanup();
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        if (GetModuleHandleW(nullptr) == reinterpret_cast<HMODULE>(gta10us::ImageBase) ||
            !gta10us::IsSupportedExecutable()) return TRUE;
        HANDLE thread = CreateThread(nullptr, 0, network_thread, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
    if (reason == DLL_PROCESS_DETACH) running.store(false);
    return TRUE;
}
