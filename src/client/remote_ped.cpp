#include "remote_ped.hpp"
#include "gta_sa_10us.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include <utility>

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
constexpr size_t gta10us::CPlayerPed_Size = 1956;
constexpr size_t gta10us::CPlayerPedData_Size = 172;
constexpr size_t gta10us::CPedClothesDesc_Size = 0x78;
constexpr size_t gta10us::CPed_PlayerData = 0x480;
constexpr size_t gta10us::CPed_Flags = 0x46C;
constexpr size_t gta10us::CEntity_Flags = 0x1C;
constexpr size_t gta10us::CPed_TargetHeading = 0x55C;
constexpr size_t gta10us::CPed_RotationSpeed = 0x560;
constexpr size_t gta10us::CPed_Heading = 0x558;
constexpr float InterpolationMs = 100.0f;

float lerp(float a, float b, float t) { return a + (b - a) * t; }

float lerp_angle(float a, float b, float t) {
    float delta = std::fmod(b - a + 3.1415926535f, 6.283185307f);
    if (delta < 0.0f) delta += 6.283185307f;
    delta -= 3.1415926535f;
    return a + delta * t;
}
}

RemotePed::~RemotePed() = default;

RemotePed::RemotePed(RemotePed&& other) noexcept { *this = std::move(other); }

RemotePed& RemotePed::operator=(RemotePed&& other) noexcept {
    if (this == &other) return *this;
    Destroy();
    ped_ = other.ped_;
    playerData_ = other.playerData_;
    clothes_ = other.clothes_;
    from_ = other.from_;
    target_ = other.target_;
    interpolationStart_ = other.interpolationStart_;
    lastUpdate_ = other.lastUpdate_;
    other.ped_ = nullptr;
    other.playerData_ = nullptr;
    other.clothes_ = nullptr;
    return *this;
}

bool RemotePed::Create(const irx::Packet& state) {
    if (ped_) return true;
    using FindPedFn = void* (__cdecl*)(int);
    using OperatorNewFn = void* (__cdecl*)(size_t);
    using PlayerCtorFn = void (__thiscall*)(void*, int, int);
    using SetModelFn = void (__thiscall*)(void*, int);
    using ClothesInitFn = void (__thiscall*)(void*);
    using InitialStateFn = void (__thiscall*)(void*, int);
    using WorldFn = void (__cdecl*)(void*);
    using DestructorFn = void (__thiscall*)(void*, bool);
    auto findPed = reinterpret_cast<FindPedFn>(gta10us::Runtime(gta10us::FindPlayerPed));
    auto allocatePed = reinterpret_cast<OperatorNewFn>(gta10us::Runtime(gta10us::CPed_OperatorNew));
    auto constructPed = reinterpret_cast<PlayerCtorFn>(gta10us::Runtime(gta10us::CPlayerPed_Ctor));
    auto setModel = reinterpret_cast<SetModelFn>(gta10us::Runtime(gta10us::CPed_SetModelIndex));
    auto initClothes = reinterpret_cast<ClothesInitFn>(gta10us::Runtime(gta10us::CPedClothesDesc_Initialise));
    auto setInitialState = reinterpret_cast<InitialStateFn>(gta10us::Runtime(gta10us::CPlayerPed_SetInitialState));
    auto addToWorld = reinterpret_cast<WorldFn>(gta10us::Runtime(gta10us::CWorld_Add));
    void* localPed = findPed(-1);
    if (!localPed) return false;
    void* localData = *reinterpret_cast<void**>(static_cast<unsigned char*>(localPed) + PedPlayerDataOffset);
    void* rawPed = allocatePed(PlayerPedSize);
    if (!rawPed) return false;
    constructPed(rawPed, 1, 0);
    setModel(rawPed, 0);
    auto* data = new (std::nothrow) unsigned char[PlayerDataSize]{};
    auto* clothes = ::operator new(ClothesSize, std::nothrow);
    if (!data || !clothes) {
        delete[] data;
        ::operator delete(clothes);
        reinterpret_cast<DestructorFn>(gta10us::Runtime(gta10us::CPlayerPed_Dtor))(rawPed, true);
        using DeleteFn = void (__cdecl*)(void*);
        reinterpret_cast<DeleteFn>(gta10us::Runtime(gta10us::CPlayerPed_OperatorDelete))(rawPed);
        return false;
    }
    if (localData) std::memcpy(data, localData, PlayerDataSize);
    initClothes(clothes);
    *reinterpret_cast<void**>(data + 4) = clothes;
    *reinterpret_cast<void**>(static_cast<unsigned char*>(rawPed) + PedPlayerDataOffset) = data;
    auto* entityFlags = reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(rawPed) + EntityFlagsOffset);
    *entityFlags |= (1u << 10) | (1u << 19);
    auto* pedFlags = reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(rawPed) + PedFlagsOffset);
    pedFlags[0] &= ~(1u << 10);
    pedFlags[1] |= (1u << 26) | (1u << 28);
    pedFlags[3] |= (1u << 20);
    *reinterpret_cast<float*>(static_cast<unsigned char*>(rawPed) + PedRotationSpeedOffset) = 7.5f;
    setInitialState(rawPed, 1);
    addToWorld(rawPed);
    ped_ = rawPed;
    playerData_ = data;
    clothes_ = clothes;
    from_ = state;
    target_ = state;
    from_.model = target_.model = 0;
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
    uintptr_t matrix = *reinterpret_cast<uintptr_t*>(static_cast<unsigned char*>(ped_) + gta10us::CEntity_Matrix);
    if (matrix) {
        const auto* pos = reinterpret_cast<const gta10us::Vec3*>(matrix + gta10us::CMatrixLink_Position);
        from_.x = pos->x; from_.y = pos->y; from_.z = pos->z;
    }
    from_.heading = *reinterpret_cast<float*>(static_cast<unsigned char*>(ped_) + PedHeadingOffset);
    target_ = state;
    target_.model = 0;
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
    *reinterpret_cast<float*>(static_cast<unsigned char*>(ped_) + PedTargetHeadingOffset) = heading;
}

bool RemotePed::IsStale(uint64_t now) const {
    return ped_ && now - lastUpdate_ > 10000;
}

void RemotePed::Destroy() {
    if (!ped_) return;
    using WorldFn = void (__cdecl*)(void*);
    using DestructorFn = void (__thiscall*)(void*, bool);
    using DeleteFn = void (__cdecl*)(void*);
    reinterpret_cast<WorldFn>(gta10us::Runtime(gta10us::CWorld_Remove))(ped_);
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
    std::vector<irx::Packet> retry;
    for (const auto& packet : pending) {
        if (packet.type == irx::Leave) {
            auto it = peds_.find(packet.id);
            if (it != peds_.end()) {
                it->second.Destroy();
                peds_.erase(it);
            }
        } else if (packet.type == irx::Snapshot || packet.type == irx::Join) {
            auto it = peds_.find(packet.id);
            if (it == peds_.end()) {
                RemotePed ped;
                if (ped.Create(packet)) peds_.emplace(packet.id, std::move(ped));
                else retry.push_back(packet);
            } else {
                it->second.Apply(packet);
            }
        }
    }
    if (!retry.empty()) {
        std::lock_guard<std::mutex> lock(queueMutex_);
        queue_.insert(queue_.end(), retry.begin(), retry.end());
    }
    const uint64_t now = GetTickCount64();
    for (auto it = peds_.begin(); it != peds_.end();) {
        if (it->second.IsStale(now)) {
            it->second.Destroy();
            it = peds_.erase(it);
        } else {
            it->second.Tick(now);
            ++it;
        }
    }
}

void RemotePedManager::Clear() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    queue_.clear();
    for (auto& entry : peds_) entry.second.Destroy();
    peds_.clear();
}
