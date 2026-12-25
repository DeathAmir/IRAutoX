# IRAutoX

Independent, minimal GTA San Andreas multiplayer experiment for **GTA SA 1.0 US (32-bit)**.

This repository does not use SA-MP, MTA, open.mp, RakNet, or their code.

## Current milestone

- Win32 launcher: server IPv4/port, GTA executable selection, suspended process start and x86 DLL load.
- Standalone UDP server: player registration, position packet relay, idle timeout.
- x86 client DLL: GTA 1.0 US address table, local player position sampling, UDP updates.
- GitHub Actions builds Windows x86 binaries.

**Important:** this is the networking/bootstrap milestone, not yet a playable multiplayer release. Remote-player ped creation/rendering, movement interpolation, collision policy, spawn enforcement, disconnect cleanup, authentication and internet-server hardening are not implemented yet. The client currently receives remote snapshots but deliberately does not create remote peds.

## Build

Use Visual Studio 2022 Build Tools with the C++ workload and Windows SDK:

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release --parallel
```

Artifacts:
- `build/src/launcher/Release/irautox-launcher.exe`
- `build/src/client/Release/IRAutoXClient.dll`
- `build/src/server/Release/irautox-server.exe`

Run `irautox-server.exe 7777`, then open the launcher, enter the server IPv4 address and port, select `gta_sa.exe`, and connect. Put the client DLL beside the launcher.

## Supported executable

The address table targets the US 1.0 executable with image base `0x00400000`. The client must be built as x86. Do not use these addresses with 1.01, Steam, Hoodlum variants with modified code, or other executables without validating the image and signatures.

## Address references

The initial table is based on public GTA SA reverse-engineering references:
- [DK22Pac/plugin-sdk](https://github.com/DK22Pac/plugin-sdk)
- [GTA SA Offset Database](https://github.com/matheusbranhann/MTA-SA-DUMP)
- [sa-sdk](https://github.com/TsyVM/sa-sdk)

Addresses are virtual addresses for the 1.0 US image, not offsets from an arbitrary DLL. Runtime conversion uses the loaded main-module base.

## Protocol

A small packed UDP packet with magic `0x58524149`, message types HELLO/UPDATE/SNAPSHOT, and float position/heading fields. This is an experimental LAN protocol and is not secure against spoofing or malicious packets. Do not expose it to the public internet yet.

## License

GPL-3.0. See [LICENSE](LICENSE).
