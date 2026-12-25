#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <chrono>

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

struct Peer {
    sockaddr_in address{};
    Packet state{};
    std::chrono::steady_clock::time_point seen;
};

static bool same_address(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

int main(int argc, char** argv) {
    const unsigned short port = argc > 1 ? static_cast<unsigned short>(std::strtoul(argv[1], nullptr, 10)) : 7777;
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;
    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) { WSACleanup(); return 2; }
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(port);
    if (bind(sock, reinterpret_cast<sockaddr*>(&local), sizeof(local)) == SOCKET_ERROR) {
        closesocket(sock); WSACleanup(); return 3;
    }
    u_long nonblocking = 1;
    ioctlsocket(sock, FIONBIO, &nonblocking);
    std::unordered_map<uint32_t, Peer> peers;
    uint32_t next_id = 1;
    std::printf("IRAutoX standalone server listening on UDP %u\n", port);
    for (;;) {
        sockaddr_in from{};
        int from_len = sizeof(from);
        Packet packet{};
        int n = recvfrom(sock, reinterpret_cast<char*>(&packet), sizeof(packet), 0,
                         reinterpret_cast<sockaddr*>(&from), &from_len);
        if (n == sizeof(Packet) && packet.magic == MAGIC) {
            uint32_t id = 0;
            for (auto& entry : peers) if (same_address(entry.second.address, from)) { id = entry.first; break; }
            if (packet.type == HELLO && id == 0) {
                id = next_id++;
                Peer peer{}; peer.address = from; peer.state = packet;
                peer.state.id = id; peer.seen = std::chrono::steady_clock::now();
                peers.emplace(id, peer);
                Packet welcome{}; welcome.magic = MAGIC; welcome.type = HELLO; welcome.id = id;
                sendto(sock, reinterpret_cast<const char*>(&welcome), sizeof(welcome), 0,
                       reinterpret_cast<sockaddr*>(&from), from_len);
                std::printf("Player %u connected\n", id);
            } else if (id && packet.type == UPDATE) {
                auto& peer = peers[id];
                peer.state = packet; peer.state.id = id;
                peer.seen = std::chrono::steady_clock::now();
                for (auto& other : peers) {
                    if (other.first == id) continue;
                    Packet out = peer.state; out.type = SNAPSHOT;
                    sendto(sock, reinterpret_cast<const char*>(&out), sizeof(out), 0,
                           reinterpret_cast<sockaddr*>(&other.second.address), sizeof(sockaddr_in));
                }
            }
        }
        const auto now = std::chrono::steady_clock::now();
        for (auto it = peers.begin(); it != peers.end();) {
            if (now - it->second.seen > std::chrono::seconds(15)) {
                std::printf("Player %u timed out\n", it->first);
                it = peers.erase(it);
            } else ++it;
        }
        Sleep(2);
    }
}
