# OpenMP+

[![Build](https://github.com/Rohatcengizhanbucak/OpenMPPlus/actions/workflows/build.yml/badge.svg)](https://github.com/Rohatcengizhanbucak/OpenMPPlus/actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

OpenMP+ is a native client extension platform for open.mp and GTA: San Andreas.
It gives server developers a versioned, server-authoritative way to add native
client features without treating the client as a trusted gameplay authority.

The project is a clean implementation. Transport, session management, input
ownership, rendering, feature state, diagnostics, and release delivery are
separate layers with explicit failure and cleanup rules.

> **Current source baseline:** OpenMP+ `1.0.0`, Pawn API `1`, wire protocol `1`.
> The source tree contains the completed stable-platform milestone; published
> packages must still pass the signed release and hash-verification gates.

## What is included

| Area | Current capability |
| --- | --- |
| Transport | RPC 221 over the game's existing RakClient connection; no second network socket |
| Session security | Server-owned session IDs, monotonic sequence validation, replay protection, heartbeat, and reconnect |
| Target interaction | Server-owned target contexts, passive prompts, modal selection, direct-select mode, and validated Pawn callbacks |
| Server-authoritative UI | Typed documents with bounded slots/actions, expiring document sessions, and fail-closed action validation |
| Vehicle UI | Passive, expiring vehicle HUD snapshots for speed, health, fuel, engine, lock, and light state |
| Rendering | D3D9 lifecycle integration, RmlUi + FreeType, safe-zone/DPI scaling, localization, and an opt-in UI debugger |
| Input isolation | Lease-based keyboard, mouse, and game-control ownership with deterministic cleanup |
| Diagnostics | Client logs, manual diagnostic snapshots, exception reports, loaded-module reports, and minidumps |
| Delivery | RSA-signed manifests, immutable stable/canary channels, compatibility checks, transactional install, and rollback |
| Verification | Portable core tests, Windows client-load smoke tests, integration tests, and release-pipeline tests |

## Trust model

1. The client is never accepted as a gameplay authority.
2. The component validates transport and session integrity.
3. The gamemode revalidates ownership, distance, economy, collision, and gameplay
   rules before changing server state.
4. Every input-blocking request has an owner, resource mask, priority, and
   deadline.
5. Passive overlays do not acquire game-control input.
6. Network and render hooks do not contain feature policy.
7. A release is incomplete until its source, stored package, and live
   installation hashes agree.

See [Architecture](docs/architecture.md) for the complete boundary and layer map.

## Requirements

For the full Windows client and server build:

- CMake 3.25 or newer
- Visual Studio 2022 C++ tools
- A Win32/x86 toolchain
- Git, for CMake dependency retrieval

The portable core test build additionally supports Ninja on non-Windows hosts.

## Build and test

### Windows x86

```powershell
cmake --preset windows-x86
cmake --build --preset windows-x86-release --parallel
ctest --preset windows-x86-release
```

### Portable core tests

```powershell
cmake --preset portable-tests
cmake --build --preset portable-tests --parallel
ctest --preset portable-tests
```

Release outputs are written to:

```text
out/build/windows-x86/dist/client/Release/openmp-plus.asi
out/build/windows-x86/dist/client/Release/openmp-plus/
out/build/windows-x86/dist/server/components/Release/openmp-plus.dll
```

The client deployment is not just the ASI. Keep the adjacent `openmp-plus/`
directory with its UI assets, fonts, and license files.

## Minimal Pawn integration

Copy `bindings/pawn/openmp_plus.inc` into the Pawn include path, load the server
component, and gate features on both readiness and negotiated capabilities.

```pawn
#include <open.mp>
#include <openmp_plus>

#if OMPPLUS_API_VERSION != 1
    #error Unsupported OpenMP+ Pawn API
#endif

public OnPlayerOpenMPPlusReady(playerid)
{
    printf("OpenMP+ is ready for player %d.", playerid);

    if (OMPPlus_GetPlayerCapabilities(playerid) & OMPPLUS_CAPABILITY_VEHICLE)
    {
        OMPPlus_VehicleSetState(
            playerid,
            GetPlayerVehicleID(playerid),
            100,
            75,
            0,
            OMPPLUS_VEHICLE_FLAG_ENGINE
        );
    }
    return 1;
}
```

The complete runnable examples are in [examples/foundation.pwn](examples/foundation.pwn).

## Runtime notes

- Client log: `%LOCALAPPDATA%\OpenMPPlus\client.log`
- Crash diagnostics: `%LOCALAPPDATA%\OpenMPPlus\diagnostics`
- UI locale override: `OPENMP_PLUS_LOCALE=en` or `OPENMP_PLUS_LOCALE=tr`
- Opt-in RmlUi debugger: `OPENMP_PLUS_UI_DEBUGGER=1`, then press `F10` in game

English is the safe UI fallback. Target titles, option labels, document values,
and other gameplay text remain server-owned and are not translated by the
client.

## Documentation

| Document | Purpose |
| --- | --- |
| [Architecture](docs/architecture.md) | Trust boundaries, layers, and feature data flow |
| [Client transport](docs/client-transport.md) | Supported client profiles, RakClient integration, limits, and diagnostics |
| [Target interaction](docs/target-interaction.md) | Target state machine, Pawn API, protocol, and validation |
| [UI runtime](docs/ui-runtime.md) | D3D9/RmlUi lifecycle, scaling, input isolation, localization, and assets |
| [Server-authoritative UI](docs/server-authoritative-ui.md) | Typed document model, action authorization, and event bridge |
| [Vehicle module](docs/vehicle-module.md) | Passive vehicle state contract and Pawn usage |
| [Stable Pawn API](docs/stable-api.md) | API versioning, capabilities, stable surface, and compatibility policy |
| [Crash diagnostics](docs/crash-diagnostics.md) | Report contents, locations, export, and privacy handling |
| [Release platform](docs/release-platform.md) | Signing, channels, compatibility, installation, verification, and rollback |
| [Upgrade to 1.0](docs/upgrade-1.0.md) | Server, Pawn, client, and rollback migration steps |
| [Roadmap](ROADMAP.md) | Completed milestones, release gates, and validation record |
| [GitHub Wiki](https://github.com/Rohatcengizhanbucak/OpenMPPlus/wiki) | Operator- and developer-oriented guides |

## Compatibility

The release compatibility matrix currently declares:

- GTA: San Andreas 1.0 US
- SA-MP 0.3.DL-R1 for signed 1.0 release packages
- open.mp `>=1.5.0 <2.0.0`
- protocol `1`
- matching `1.0.x` client and component versions

The transport code also contains address profiles for SA-MP 0.3.7-R1,
0.3.7-R3-1, and 0.3.7-R4. Release support remains governed by
`release/compatibility.json`, not by the presence of an address profile alone.

## Release integrity

Production packages must be generated and verified with the scripts under
`scripts/release/`. Private signing keys must remain outside the repository and
outside every release package. See [Release platform](docs/release-platform.md)
before distributing or installing a build.

## License

OpenMP+ is licensed under the [MIT License](LICENSE). Bundled third-party
components retain their own licenses in the client distribution.
