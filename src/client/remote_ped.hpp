#pragma once
#include <windows.h>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <vector>
#include "../shared/protocol.hpp"

class RemotePed {
public:
    RemotePed() = default;
    ~RemotePed();
    RemotePed(const RemotePed&) = delete;
    RemotePed& operator=(const RemotePed&) = delete;
    RemotePed(RemotePed&& other) noexcept;
    RemotePed& operator=(RemotePed&& other) noexcept;
    bool Create(const irx::Packet& state);
    void Apply(const irx::Packet& state);
    void Tick(uint64_t now);
    bool IsStale(uint64_t now) const;
    void Destroy();
private:
    void* ped_ = nullptr;
    void* playerData_ = nullptr;
    void* clothes_ = nullptr;
    irx::Packet from_{};
    irx::Packet target_{};
    uint64_t interpolationStart_ = 0;
    uint64_t lastUpdate_ = 0;
};

class RemotePedManager {
public:
    void Push(const irx::Packet& packet);
    void Tick();
    void Clear();
private:
    std::mutex queueMutex_;
    std::vector<irx::Packet> queue_;
    std::unordered_map<uint32_t, RemotePed> peds_;
};
