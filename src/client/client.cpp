#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <atomic>
#include <mutex>
#include <cmath>
#include <cstdlib>
#include "gta_sa_10us.hpp"
#include "remote_ped.hpp"
#include "../shared/protocol.hpp"

#pragma comment(lib, "ws2_32.lib")

static std::atomic<bool> running{true};
static std::atomic<uint32_t> playerId{0};
static SOCKET net = INVALID_SOCKET;
static sockaddr_in server{};
static HMODULE selfModule = nullptr;
static HHOOK gameHook = nullptr;
static RemotePedManager remotePlayers;
static std::mutex localStateMutex;
static irx::Packet localState{};
static bool localSpawned = false;
static uint64_t lastGameTick = 0;
static std::atomic<bool> gameCleanupDone{false};

static void set_ped_position(void* ped, float x, float y, float z, float heading) {
    if (!ped) return;
    uintptr_t matrix = *reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(ped) + gta10us::CEntity_Matrix);
    if (!matrix) return;
    auto* pos = reinterpret_cast<gta10us::Vec3*>(matrix + gta10us::CMatrixLink_Position);
    pos->x = x; pos->y = y; pos->z = z;
    *reinterpret_cast<float*>(static_cast<unsigned char*>(ped) + 0x558) = heading;
    *reinterpret_cast<float*>(static_cast<unsigned char*>(ped) + 0x55C) = heading;
}

static bool sample_local_state(irx::Packet& state) {
    using FindPedFn = void* (__cdecl*)(int);
    auto findPed = reinterpret_cast<FindPedFn>(gta10us::Runtime(gta10us::FindPlayerPed));
    void* ped = findPed(-1);
    if (!ped) return false;
    uintptr_t matrix = *reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(ped) + gta10us::CEntity_Matrix);
    if (!matrix) return false;
    auto* pos = reinterpret_cast<gta10us::Vec3*>(matrix + gta10us::CMatrixLink_Position);
    state.magic = irx::PacketMagic;
    state.version = irx::ProtocolVersion;
    state.type = irx::Update;
    state.model = 0;
    state.x = pos->x; state.y = pos->y; state.z = pos->z;
    state.heading = *reinterpret_cast<float*>(static_cast<unsigned char*>(ped) + 0x558);
    state.vx = state.vy = state.vz = 0.0f;
    return irx::ValidState(state);
}

static LRESULT CALLBACK game_message_hook(int code, WPARAM wParam, LPARAM lParam) {
    if (code >= 0 && !running.load() && !gameCleanupDone.exchange(true)) {
        remotePlayers.Clear();
        if (gameHook) UnhookWindowsHookEx(gameHook);
        gameHook = nullptr;
    }
    if (code >= 0 && running.load() && wParam == PM_REMOVE) {
        const uint64_t now = GetTickCount64();
        if (now - lastGameTick >= 16) {
            lastGameTick = now;
            if (playerId.load() && !localSpawned) {
                using FindPedFn = void* (__cdecl*)(int);
                auto findPed = reinterpret_cast<FindPedFn>(gta10us::Runtime(gta10us::FindPlayerPed));
                void* localPed = findPed(-1);
                if (localPed) {
                    set_ped_position(localPed, 2488.562f, -1662.40f, 23.335f, 0.0f);
                    localSpawned = true;
                }
            }
            irx::Packet sample{};
            if (sample_local_state(sample)) {
                std::lock_guard<std::mutex> lock(localStateMutex);
                localState = sample;
            }
            remotePlayers.Tick();
        }
    }
    return CallNextHookEx(gameHook, code, wParam, lParam);
}

static BOOL CALLBACK find_game_window(HWND wnd, LPARAM param) {
    DWORD process = 0;
    GetWindowThreadProcessId(wnd, &process);
    if (process == GetCurrentProcessId() && GetWindow(wnd, GW_OWNER) == nullptr && IsWindowVisible(wnd)) {
        *reinterpret_cast<HWND*>(param) = wnd;
        return FALSE;
    }
    return TRUE;
}

static void install_game_hook() {
    HWND wnd = nullptr;
    for (int i = 0; i < 300 && running.load() && !wnd; ++i) {
        EnumWindows(find_game_window, reinterpret_cast<LPARAM>(&wnd));
        if (!wnd) Sleep(100);
    }
    if (!wnd) return;
    DWORD threadId = GetWindowThreadProcessId(wnd, nullptr);
    if (threadId) gameHook = SetWindowsHookExW(WH_GETMESSAGE, game_message_hook, selfModule, threadId);
}

static DWORD WINAPI hook_thread(void*) {
    install_game_hook();
    return 0;
}

static void send_packet(const irx::Packet& packet) {
    if (net != INVALID_SOCKET)
        sendto(net, reinterpret_cast<const char*>(&packet), sizeof(packet), 0,
               reinterpret_cast<sockaddr*>(&server), sizeof(server));
}

static DWORD WINAPI network_thread(void*) {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;
    net = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (net == INVALID_SOCKET) { WSACleanup(); return 2; }
    u_long nonblocking = 1;
    ioctlsocket(net, FIONBIO, &nonblocking);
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
    HANDLE hookThread = CreateThread(nullptr, 0, hook_thread, nullptr, 0, nullptr);
    if (hookThread) CloseHandle(hookThread);
    uint64_t lastHello = 0;
    uint64_t lastUpdate = 0;
    while (running.load()) {
        const uint64_t now = GetTickCount64();
        if (!playerId.load() && now - lastHello >= 1000) {
            irx::Packet hello{};
            hello.magic = irx::PacketMagic;
            hello.version = irx::ProtocolVersion;
            hello.type = irx::Hello;
            hello.model = 0;
            hello.x = 2488.562f; hello.y = -1662.40f; hello.z = 23.335f;
            send_packet(hello);
            lastHello = now;
        }
        irx::Packet incoming{};
        sockaddr_in from{};
        int fromLen = sizeof(from);
        int received = recvfrom(net, reinterpret_cast<char*>(&incoming), sizeof(incoming), 0,
                                reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (received == sizeof(incoming) && from.sin_addr.s_addr == server.sin_addr.s_addr &&
            from.sin_port == server.sin_port && incoming.magic == irx::PacketMagic &&
            incoming.version == irx::ProtocolVersion && incoming.id != 0) {
            if (incoming.type == irx::Welcome) {
                playerId.store(incoming.id);
            } else if ((incoming.type == irx::Snapshot || incoming.type == irx::Join) &&
                       incoming.id != playerId.load() && irx::ValidState(incoming)) {
                remotePlayers.Push(incoming);
            } else if (incoming.type == irx::Leave) {
                remotePlayers.Push(incoming);
            }
        }
        if (playerId.load() && now - lastUpdate >= 50) {
            irx::Packet update{};
            {
                std::lock_guard<std::mutex> lock(localStateMutex);
                update = localState;
            }
            if (update.magic == irx::PacketMagic) {
                update.id = playerId.load();
                update.type = irx::Update;
                send_packet(update);
            }
            lastUpdate = now;
        }
        Sleep(2);
    }
    irx::Packet bye{};
    bye.magic = irx::PacketMagic;
    bye.version = irx::ProtocolVersion;
    bye.type = irx::Bye;
    bye.id = playerId.load();
    send_packet(bye);
    closesocket(net);
    net = INVALID_SOCKET;
    WSACleanup();
    return 0;
}

static DWORD WINAPI bootstrap_thread(void*) {
    if (!gta10us::IsSupportedExecutable()) return 10;
    return network_thread(nullptr);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        selfModule = module;
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, bootstrap_thread, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
    if (reason == DLL_PROCESS_DETACH) running.store(false);
    return TRUE;
}
