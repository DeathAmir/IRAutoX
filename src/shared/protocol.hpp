#pragma once
#include <cstdint>
#include <cmath>

namespace irx {
inline constexpr uint32_t PacketMagic = 0x58524149;
inline constexpr uint8_t ProtocolVersion = 2;

enum PacketType : uint8_t {
    Hello = 1,
    Update = 2,
    Welcome = 3,
    Snapshot = 4,
    Join = 5,
    Leave = 6,
    Bye = 7
};

#pragma pack(push, 1)
struct Packet {
    uint32_t magic;
    uint8_t type;
    uint8_t version;
    uint16_t flags;
    uint32_t id;
    uint16_t model;
    uint16_t reserved;
    float x;
    float y;
    float z;
    float heading;
    float vx;
    float vy;
    float vz;
};
#pragma pack(pop)

static_assert(sizeof(Packet) == 44, "Unexpected IRAutoX packet size");

inline bool ValidState(const Packet& p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::isfinite(p.heading) && std::isfinite(p.vx) &&
           std::isfinite(p.vy) && std::isfinite(p.vz) &&
           std::fabs(p.x) < 100000.0f && std::fabs(p.y) < 100000.0f &&
           std::fabs(p.z) < 100000.0f && std::fabs(p.vx) < 1000.0f &&
           std::fabs(p.vy) < 1000.0f && std::fabs(p.vz) < 1000.0f;
}
}
