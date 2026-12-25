#include "remote_ped.hpp"
#include "gta_sa_10us.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace {
constexpr uintptr_t PedOperatorNew = 0x005E4720;
constexpr uintptr_t PlayerPedConstructor = 0x0060D5B0;
constexpr uintptr_t PlayerPedDestructor = 0x006093B0;
constexpr uintptr_t PlayerPedOperatorDelete = 0x005E4760;
constexpr uintptr_t PedSetModelIndex = 0x005E4880;
constexpr uintptr_t PedSetInitialState = 0x0060CD20;
constexpr uintptr_t PedClothesInitialise = 0x005A78F0;
constexpr uintptr_t WorldAdd = 0x00563220;
constexpr uintptr_t WorldRemove = 0x00563280;
constexpr size_t PlayerPedSize = 1956;
constexpr size_t PlayerDataSize = 172;
constexpr size_t ClothesSize = 0x78;
constexpr size_t PedPlayerDataOffset = 0x474;
constexpr size_t PedHeadingOffset = 0x558;
constexpr float InterpolationMs = 100.0f;

float lerp(float a, float b, float t) { return a + (b - a) * t; }

float lerp_angle(float a, float b, float t) {
    float delta = std::fmod(b - a + 3.1415926535f, 6.283185307f);
    if (delta < 0.0f) delta += 6.283185307f;
    delta -= 3.1415926535f;
    return a + delta * t;
}

bool read_position(void* ped, gta10us::Vec3& out) {
    if (!ped) return false;
    uintptr_t matrix = *reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(ped) + gta10us::CEntity_Matrix);
    if (!matrix) return false;
    auto* p = reinterpret_cast<gta10us::Vec3*>(matrix + gta10us::CMatrixLink_Position);
    out = *p;
    return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
}
}

RemotePed::~RemotePed() { Destroy(); }

bool RemotePed::Create(const irx::Packet& state) {
    if (ped_) return true;
    using FindPedFn = void* (__cdecl*)(int);
    using OperatorNewFn = void* (__cdecl*)(size_t);
    using PlayerCtorFn = void (__thiscall*)(void*, int, int);
    using SetModelFn = void (__thiscall*)(void*, int);
    using ClothesInitFn = void (__thiscall*)(void*);
    using InitialStateFn = void (__thiscall*)(void*, int);
    using WorldFn = void (__cdecl*)(void*);
    auto findPed = reinterpret_cast<FindPedFn>(gta10us::Runtime(gta10us::FindPlayerPed));
    auto allocatePed = reinterpret_cast<OperatorNewFn>(gta10us::Runtime(PedOperatorNew));
    auto constructPed = reinterpret_cast<PlayerCtorFn>(gta10us::Runtime(PlayerPedConstructor));
    auto setModel = reinterpret_cast<SetModelFn>(gta10us::Runtime(PedSetModelIndex));
    auto initClothes = reinterpret_cast<ClothesInitFn>(gta10us::Runtime(PedClothesInitialise));
    auto setInitialState = reinterpret_cast<InitialStateFn>(gta10us::Runtime(PedSetInitialState));
    auto addToWorld = reinterpret_cast<WorldFn>(gta10us::Runtime(WorldAdd));
    void* localPed = findPed(-1);
    if (!localPed) return false;
    void* localData = *reinterpret_cast<void**>(static_cast<unsigned char*>(localPed) + PedPlayerDataOffset);
    void* rawPed = allocatePed(PlayerPedSize);
    if (!rawPed) return false;
    constructPed(rawPed, 1, 0);
    setModel(rawPed, static_cast<int>(state.model));
    auto* data = new (std::nothrow) unsigned char[PlayerDataSize]{};
    auto* clothes = ::operator new(ClothesSize, std::nothrow);
    if (!data || !clothes) {
        delete[] data;
        ::operator delete(clothes);
        using DeleteFn = void (__cdecl*)(void*);
        reinterpret_cast<DeleteFn>(gta10us::Runtime(PlayerPedOperatorDelete))(rawPed);
        return false;
    }
    if (localData) std::memcpy(data, localData, PlayerDataSize);
    initClothes(clothes);
    *reinterpret_cast<void**>(data + 4) = clothes;
    *reinterpret_cast<void**>(static_cast<unsigned char*>(rawPed) + PedPlayerDataOffset) = data;
    setInitialState(rawPed, 1);
    addToWorld(rawPed);
    ped_ = rawPed;
    playerData_ = data;
    clothes_ = clothes;
    from_ = state;
    target_ = state;
    interpolationStart_ = GetTickCount64();
    lastUpdate_ = interpolationStart_;
    Tick(interpolationStart_);
    return true;
}

void RemotePed::Apply(const irx::Packet& state) {
    if (!ped_) {
        Create(state);
        return;
    }
    const uint64_t now = GetTickCount64();
    Tick(now);
    from_ = target_;
    target_ = state;
    interpolationStart_ = now;
    lastUpdate_ = now;
}

void RemotePed::Tick(uint64_t now) {
    if (!ped_) return;
    float alpha = static_cast<float>(now - interpolationStart_) / InterpolationMs;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    gta10us::Vec3 pos{
        lerp(from_.x, target_.x, alpha),
        lerp(from_.y, target_.y, alpha),
        lerp(from_.z, target_.z, alpha)
    };
    uintptr_t matrix = *reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(ped_) + gta10us::CEntity_Matrix);
    if (matrix) {
        auto* current = reinterpret_cast<gta10us::Vec3*>(matrix + gta10us::CMatrixLink_Position);
        *current = pos;
    }
    const float heading = lerp_angle(from_.heading, target_.heading, alpha);
    *reinterpret_cast<float*>(static_cast<unsigned char*>(ped_) + PedHeadingOffset) = heading;
}

void RemotePed::Destroy() {
    if (!ped_) return;
    using WorldFn = void (__cdecl*)(void*);
    using DestructorFn = void (__thiscall*)(void*, bool);
    using DeleteFn = void (__cdecl*)(void*);
    reinterpret_cast<WorldFn>(gta10us::Runtime(WorldRemove))(ped_);
    reinterpret_cast<DestructorFn>(gta10us::Runtime(PlayerPedDestructor))(ped_, true);
    reinterpret_cast<DeleteFn>(gta10us::Runtime(PlayerPedOperatorDelete))(ped_);
    ::operator delete(clothes_);
    delete[] static_cast<unsigned char*>(playerData_);
    ped_ = nullptr;
    playerData_ = nullptr;
    clothes_ = nullptr;
}

void RemotePedManager::Push(const irx::Packet& packet) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    queue_.push_back(packet);
}

void RemotePedManager::Tick() {
    std::vector<irx::Packet> pending;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        pending.swap(queue_);
    }
    for (const auto& packet : pending) {
        if (packet.type == irx::Leave) {
            auto it = peds_.find(packet.id);
            if (it != peds_.end()) peds_.erase(it);
        } else if (packet.type == irx::Snapshot || packet.type == irx::Join) {
            auto it = peds_.find(packet.id);
            if (it == peds_.end()) {
                RemotePed ped;
                if (ped.Create(packet)) peds_.emplace(packet.id, std::move(ped));
            } else {
                it->second.Apply(packet);
            }
        }
    }
    const uint64_t now = GetTickCount64();
    for (auto& entry : peds_) entry.second.Tick(now);
}

void RemotePedManager::Clear() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    queue_.clear();
    peds_.clear();
}
