# IRAutoX

Independent GTA San Andreas multiplayer experiment for **GTA SA 1.0 US (32-bit)**.

IRAutoX does not load or depend on SA-MP, MTA, open.mp, or RakNet. The MTA source was studied as a public architectural reference; see [MTA research notes](docs/MTASA_RESEARCH.md).

## Current prototype

- Win32 launcher: server IPv4/port, GTA executable selection, suspended process start and x86 DLL load.
- Standalone UDP server: server-assigned IDs, join snapshots, state relay, leave notifications and timeout cleanup.
- x86 client DLL: versioned network protocol, game-thread message hook, fixed spawn, remote CPlayerPed creation, separate player data/clothes storage, and 100 ms position/heading interpolation.
- Remote peds currently use model 0 (default player model) to avoid adding the GTA model-streaming subsystem before the basic lifecycle is validated.
- GitHub Actions builds Windows x86 binaries.

**Runtime status:** the remote-ped path is implemented but has not yet been verified in a live two-client GTA session. This is an early on-foot prototype, not a finished multiplayer release. Animation/key sync, vehicles, weapons, health/damage, collision policy, lag compensation, authentication and public-server hardening remain future work.

## Build

Use Visual Studio 2022 Build Tools with the C++ workload and Windows SDK:

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release --parallel
```

Artifacts:
- build/src/launcher/Release/irautox-launcher.exe
- build/src/client/Release/IRAutoXClient.dll
- build/src/server/Release/irautox-server.exe

Run irautox-server.exe 7777, then open the launcher, enter the server IPv4 address and port, select gta_sa.exe, and connect. Put IRAutoXClient.dll beside the launcher.

## Supported executable

The address table targets the US 1.0 executable with image base 0x00400000. The client must be built as x86. The DLL checks the executable MD5 before starting. Do not use these addresses with 1.01, Steam, or modified executables without validating the image and function signatures.

## Protocol

Protocol v2 uses a packed 44-byte packet with magic 0x58524149, version 2, and HELLO/UPDATE/WELCOME/SNAPSHOT/JOIN/LEAVE/BYE messages. It is an experimental, unauthenticated UDP protocol for local/LAN tests only. Do not expose it to the public internet.

## MTA research

See docs/MTASA_RESEARCH.md for the public MTA source files studied, the remote-player Ped lifecycle, and synchronization design notes.

## License

GPL-3.0. See LICENSE.
