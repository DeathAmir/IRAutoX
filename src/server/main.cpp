#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <unordered_map>
#include <chrono>
#include <algorithm>
#include "../shared/protocol.hpp"

#pragma comment(lib, "ws2_32.lib")

struct Peer {
    sockaddr_in address{};
    irx::Packet state{};
    std::chrono::steady_clock::time_point seen;
    std::chrono::steady_clock::time_point lastUpdate;
};

static bool same_address(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

static void send_packet(SOCKET sock, const sockaddr_in& to, const irx::Packet& packet) {
    sendto(sock, reinterpret_cast<const char*>(&packet), sizeof(packet), 0,
           reinterpret_cast<const sockaddr*>(&to), sizeof(to));
}

static irx::Packet make_event(uint8_t type, uint32_t id, const irx::Packet& state) {
    irx::Packet out = state;
    out.magic = irx::PacketMagic;
    out.version = irx::ProtocolVersion;
    out.type = type;
    out.id = id;
    return out;
}

int main(int argc, char** argv) {
    const unsigned long requestedPort = argc > 1 ? std::strtoul(argv[1], nullptr, 10) : 7777;
    if (requestedPort == 0 || requestedPort > 65535) return 1;
    const unsigned short port = static_cast<unsigned short>(requestedPort);
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 2;
    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) { WSACleanup(); return 3; }
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(port);
    if (bind(sock, reinterpret_cast<sockaddr*>(&local), sizeof(local)) == SOCKET_ERROR) {
        closesocket(sock); WSACleanup(); return 4;
    }
    u_long nonblocking = 1;
    ioctlsocket(sock, FIONBIO, &nonblocking);
    std::unordered_map<uint32_t, Peer> peers;
    uint32_t nextId = 1;
    std::printf("IRAutoX standalone server v2 listening on UDP %u\n", port);
    for (;;) {
        sockaddr_in from{};
        int fromLen = sizeof(from);
        irx::Packet packet{};
        int n = recvfrom(sock, reinterpret_cast<char*>(&packet), sizeof(packet), 0,
                         reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n == sizeof(packet) && packet.magic == irx::PacketMagic &&
            packet.version == irx::ProtocolVersion) {
            uint32_t id = 0;
            for (const auto& entry : peers)
                if (same_address(entry.second.address, from)) { id = entry.first; break; }
            const auto now = std::chrono::steady_clock::now();
            if (packet.type == irx::Hello) {
                if (!id) {
                    id = nextId++;
                    Peer peer{};
                    peer.address = from;
                    peer.state = packet;
                    peer.state.id = id;
                    peer.state.type = irx::Snapshot;
                    peer.state.x = 2488.562f;
                    peer.state.y = -1662.40f;
                    peer.state.z = 23.335f;
                    peer.state.heading = 0.0f;
                    peer.state.model = 0;
                    peer.seen = now;
                    peer.lastUpdate = now;
                    peers.emplace(id, peer);
                    std::printf("Player %u connected from %s:%u\n", id,
                                inet_ntoa(from.sin_addr), ntohs(from.sin_port));
                    irx::Packet welcome = make_event(irx::Welcome, id, peer.state);
                    send_packet(sock, from, welcome);
                    for (const auto& other : peers) {
                        if (other.first == id) continue;
                        send_packet(sock, from, make_event(irx::Snapshot, other.first, other.second.state));
                        send_packet(sock, other.second.address, make_event(irx::Join, id, peer.state));
                    }
                } else {
                    send_packet(sock, from, make_event(irx::Welcome, id, peers[id].state));
                    peers[id].seen = now;
                }
            } else if (id && packet.id == id && packet.type == irx::Update && irx::ValidState(packet)) {
                auto& peer = peers[id];
                peer.seen = now;
                if (now - peer.lastUpdate >= std::chrono::milliseconds(20)) {
                    peer.lastUpdate = now;
                    peer.state = packet;
                    peer.state.id = id;
                    peer.state.type = irx::Snapshot;
                    for (const auto& other : peers) {
                        if (other.first == id) continue;
                        send_packet(sock, other.second.address, peer.state);
                    }
                }
            } else if (id && packet.id == id && packet.type == irx::Bye) {
                const auto state = peers[id].state;
                for (const auto& other : peers)
                    if (other.first != id) send_packet(sock, other.second.address, make_event(irx::Leave, id, state));
                std::printf("Player %u disconnected\n", id);
                peers.erase(id);
            }
        }
        const auto now = std::chrono::steady_clock::now();
        for (auto it = peers.begin(); it != peers.end();) {
            if (now - it->second.seen > std::chrono::seconds(10)) {
                const uint32_t expiredId = it->first;
                const auto state = it->second.state;
                for (const auto& other : peers)
                    if (other.first != expiredId) send_packet(sock, other.second.address, make_event(irx::Leave, expiredId, state));
                std::printf("Player %u timed out\n", expiredId);
                it = peers.erase(it);
            } else ++it;
        }
        Sleep(2);
    }
}
