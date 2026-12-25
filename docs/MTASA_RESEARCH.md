# MTA player/Ped synchronization research

This note records architectural observations from the public Multi Theft Auto source. IRAutoX is a separate implementation and does not load MTA, use its packet protocol, or link against MTA binaries.

## What MTA actually represents

A remote player is not merely a generic ambient pedestrian. MTA creates a dedicated CPlayerPed game object for each remote player, gives it separate player-data storage, and gives that storage its own clothes descriptor. It registers the resulting entity with its client-side ped bookkeeping and adds the entity to the GTA world. This separation matters: sharing the local player's player-data/clothes pointers between remote players can cause state to leak between peds.

Relevant public source:
- Client/game_sa/CPlayerPedSA.cpp: remote player-ped allocation, constructor, player-data copy, per-ped clothes descriptor, world insertion and destruction.
- Client/game_sa/CPlayerPedSA.h: GTA 1.0 US function addresses and SIZEOF_CPLAYERPED.
- Client/game_sa/CPlayerInfoSA.h: CPlayerPedDataSAInterface layout and size.
- Client/game_sa/CWorldSA.h: world add/remove entry points.
- Client/game_sa/CPoolsSA.cpp: mapping game ped-pool entries to MTA client entities.
- Client/mods/deathmatch/logic/CClientPed.cpp: local/remote ped setup and teardown.
- Server/mods/deathmatch/logic/net/CSimPlayerPuresyncPacket.cpp: server-side player-state serialization.
- Server/mods/deathmatch/logic/packets/CPlayerPuresyncPacket.cpp: incoming player sync validation and state application.
- Shared/sdk/net/SyncStructures.h: compact position, rotation, velocity, health and armor encodings.
- Client/multiplayer_sa/multiplayer_keysync.cpp: remote-player context switching and control synchronization.

Source repository: https://github.com/multitheftauto/mtasa-blue
License: GPL-3.0. IRAutoX is also GPL-3.0. This document describes the design and references the public source; it does not vendor MTA source files.

## GTA SA 1.0 US Ped internals used by IRAutoX

The implementation centralizes the following addresses/layout values in src/client/gta_sa_10us.hpp:

| Item | Value |
|---|---:|
| CPed operator new | 0x005E4720 |
| CPlayerPed constructor | 0x0060D5B0 |
| CPlayerPed destructor | 0x006093B0 |
| CPlayerPed operator delete | 0x005E4760 |
| CPed::SetModelIndex | 0x005E4880 |
| CPlayerPed::SetInitialState | 0x0060CD20 |
| CPedClothesDesc::Initialise | 0x005A78F0 |
| CWorld::Add | 0x00563220 |
| CWorld::Remove | 0x00563280 |
| CEntity matrix pointer | +0x14 |
| CEntity flags | +0x1C |
| CPed flags | +0x46C |
| CPed player-data pointer | +0x480 |
| CPed current/target heading | +0x558 / +0x55C |
| CPed rotation speed | +0x560 |
| CPlayerPed allocation size | 1956 bytes |
| CPlayerPedData size | 172 bytes |
| CPedClothesDesc size | 0x78 bytes |

The remote-ped constructor follows the same high-level lifecycle observed in MTA: allocate a player-ped instance, call the GTA constructor, set its model, copy the local player's default player-data block into separately allocated storage, create and initialize a separate clothes descriptor, set the remote-player flags, then add it to the GTA world. The player-data pointer offset is 0x480; the CPed flags occupy 0x10 bytes starting at 0x46C. The entity streaming flags are kept set so GTA does not stream the remote player out.

## Synchronization model learned from MTA

MTA separates high-frequency input/key synchronization from lower-frequency positional correction. Its public sync-interval documentation describes key changes being sent on demand and a default 100 ms position/rotation correction interval. It also uses lower-frequency updates for distant players. The full pure-sync packet contains substantially more than coordinates: controller state, ped flags, position, rotation, optional velocity, health, armor, camera orientation, and weapon/aim state.

Reference: https://wiki.multitheftauto.com/wiki/Sync_interval_settings

## What IRAutoX implements in this milestone

- A separate, versioned 44-byte UDP packet format; no MTA/RakNet compatibility.
- Server-assigned player IDs, initial player snapshots for late joiners, join/leave notifications, timeout cleanup, and basic packet sanity checks.
- A game-thread message hook so GTA memory reads/writes and remote-ped lifecycle operations are not performed by the socket receive loop.
- A dedicated remote CPlayerPed allocation path for the GTA SA 1.0 US executable, separate player-data storage, a separate clothes descriptor, world insertion/removal, and position/heading interpolation.
- A fixed shared spawn location: (2488.562, -1662.40, 23.335).

## Deliberate limitations

This is an early on-foot prototype. It does not yet synchronize controller keys, animation tasks, weapons, health, armor, damage, vehicles, interiors, dimensions, collision ownership, or lag compensation. Remote peds currently use model 0 so the default player model is already available without implementing the streaming manager. Position is interpolated over 100 ms. The current ped destructor/allocator path and in-game behavior still require runtime testing on the exact supported executable before being considered stable.

The UDP protocol is unauthenticated and is intended for local/LAN experiments only. Do not expose it to untrusted public networks.
