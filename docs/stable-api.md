# Stable Pawn API

## Version contract

OpenMP+ 1.0 fixes the Pawn API version at `1`.

| Query | Meaning |
| --- | --- |
| `OMPPLUS_API_VERSION` | Contract compiled into the Pawn include |
| `OMPPlus_GetApiVersion()` | Contract implemented by the loaded component |
| `OMPPlus_GetVersion(&major, &minor, &patch)` | Component platform SemVer |
| `OMPPlus_GetProtocolVersion()` | ASI/component wire contract |
| `OMPPlus_GetPlayerCapabilities(playerid)` | Features actually accepted during that player's handshake |

If the compile-time and runtime API versions differ, the gamemode must avoid new
natives and use a safe fallback.

```pawn
#if OMPPLUS_API_VERSION != 1
    #error Unsupported OpenMP+ Pawn API
#endif

public OnGameModeInit()
{
    if (OMPPlus_GetApiVersion() != OMPPLUS_API_VERSION)
    {
        print("OpenMP+ Pawn API mismatch.");
        return 0;
    }
    return 1;
}
```

During the 1.x line, existing native/callback names, parameter order, defaults,
and success meaning remain compatible. New functionality is added through new
natives, callbacks, flags, or capability bits.

## Capability gate

`OMPPlus_IsReady(playerid)` means only that the transport session is ready.
Check the relevant capability before calling a feature:

```pawn
if (OMPPlus_IsReady(playerid) &&
    (OMPPlus_GetPlayerCapabilities(playerid) & OMPPLUS_CAPABILITY_VEHICLE))
{
    OMPPlus_VehicleSetState(
        playerid,
        vehicleid,
        100,
        75,
        0,
        OMPPLUS_VEHICLE_FLAG_ENGINE
    );
}
```

| Constant | Value | Feature |
| --- | ---: | --- |
| `OMPPLUS_CAPABILITY_TARGET` | `1 << 0` | Target prompt/menu |
| `OMPPLUS_CAPABILITY_UI` | `1 << 1` | Server-authoritative documents |
| `OMPPLUS_CAPABILITY_VEHICLE` | `1 << 2` | Passive vehicle HUD |
| `OMPPLUS_CAPABILITY_BUILD` | `1 << 3` | Build metadata |
| `OMPPLUS_CAPABILITY_DIAGNOSTICS` | `1 << 4` | Diagnostics feature |

The component accepts only bits that it supports and the client offered.
The 1.0 component keeps protocol-1 compatibility but masks Target for clients
older than 0.3, UI for clients older than 0.5, and Vehicle for clients older than
1.0.

## Stable native and callback surface

### Foundation

```pawn
native OMPPlus_GetProtocolVersion();
native OMPPlus_GetApiVersion();
native bool:OMPPlus_GetVersion(&major, &minor, &patch);
native OMPPlus_GetPlayerCapabilities(playerid);
native bool:OMPPlus_IsReady(playerid);

forward OnPlayerOpenMPPlusReady(playerid);
```

### Target

```pawn
native bool:OMPPlus_TargetBegin(playerid, targetid, const title[],
    ttl_ms = 1000, flags = 0);
native bool:OMPPlus_TargetAddOption(playerid, targetid, optionid,
    const label[], bool:enabled = true);
native bool:OMPPlus_TargetCommit(playerid, targetid);
native bool:OMPPlus_TargetClear(playerid);

forward OnPlayerOpenMPPlusTargetMode(playerid, targetid, bool:opened);
forward OnPlayerOpenMPPlusTargetSelect(playerid, targetid, optionid);
```

Flags:

- `OMPPLUS_TARGET_FLAG_HIDE_PROMPT`
- `OMPPLUS_TARGET_FLAG_DIRECT_SELECT`

### Server-authoritative UI

```pawn
native bool:OMPPlus_DocumentBegin(playerid, documentid, const title[],
    ttl_ms = 30000);
native bool:OMPPlus_DocumentAddSlot(playerid, documentid, slotid,
    const label[], const value[], bool:enabled = true);
native bool:OMPPlus_DocumentAddAction(playerid, documentid, actionid,
    slotid, const label[], bool:enabled = true, flags = 0);
native bool:OMPPlus_DocumentCommit(playerid, documentid);
native bool:OMPPlus_DocumentClose(playerid);

forward OnPlayerOpenMPPlusDocumentAction(playerid, documentid, actionid,
    slotid, const payload[]);
```

Flags:

- `OMPPLUS_UI_ACTION_CLOSE_ON_SUCCESS`
- `OMPPLUS_UI_ACTION_ALLOW_PAYLOAD`

### Vehicle

```pawn
native bool:OMPPlus_VehicleSetState(playerid, vehicleid, health_percent,
    fuel_percent, speed_kph, flags = 0, ttl_ms = 1500);
native bool:OMPPlus_VehicleClear(playerid);
```

Flags:

- `OMPPLUS_VEHICLE_FLAG_ENGINE`
- `OMPPLUS_VEHICLE_FLAG_LOCKED`
- `OMPPLUS_VEHICLE_FLAG_LIGHTS`

## Return values and validation

Mutating natives return `false` when the player/session is unavailable, the
feature is not negotiated, construction order is invalid, a value exceeds its
protocol limit, or the component cannot publish the result. Callers should not
assume a callback or client update after `false`.

Successful publication still does not authorize gameplay. Target selections and
document actions must be revalidated against current gamemode state inside their
callbacks.

## Backward-compatibility policy

- Patch releases contain bug and security fixes without breaking API 1.
- Minor releases may add backward-compatible API 1 functionality.
- Removing a native, changing parameter meaning, or breaking the wire contract
  requires a major release.
- An old name cannot be removed until it has been deprecated for at least one
  minor cycle.
- Unknown flags and payloads fail closed.
- Client and component can operate at different feature levels; capability bits,
  not SemVer guessing, decide feature availability.
- A protocol change requires new codec tests, replay/rate-limit review, and a
  compatibility-matrix entry.
