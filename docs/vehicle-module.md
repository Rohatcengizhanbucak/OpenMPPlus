# Vehicle Module

The Vehicle module lets the server publish a player-specific passive vehicle HUD
snapshot. The client does not calculate physics, speed, fuel consumption, health,
locks, or lights. It only renders server-owned, expiring `VEHICLE_STATE` data in
the packaged RmlUi template.

## Wire contract

| Message | ID | Direction | Purpose |
| --- | ---: | --- | --- |
| `VEHICLE_STATE` | 30 | server -> client | Publish vehicle ID, TTL, speed, health, fuel, and flags |
| `VEHICLE_CLEAR` | 31 | server -> client | Clear one matching vehicle, or all state with ID `0` |

Limits:

- health: `0..100`
- fuel: `0..100`
- speed: `0..1000` km/h
- default TTL: 1,500 ms
- maximum TTL: 30,000 ms
- known flags only: engine, locked, lights

The decoder rejects unknown flags, malformed or missing fields, trailing bytes,
and out-of-range values. Transport session/sequence validation prevents replay
of an older snapshot.

## Client lifecycle

```text
no state
   |
   | VEHICLE_STATE
   v
active passive HUD
   |
   +---- refreshed state ----> active passive HUD
   |
   +---- TTL / clear / disconnect / stop ----> no state
```

The client controller hides the HUD locally at expiration. Explicit clear,
disconnect, handshake loss, and runtime shutdown use the same centralized clear
path.

The HUD is passive. It never acquires keyboard, mouse, or game-control leases.

## Pawn API

```pawn
native bool:OMPPlus_VehicleSetState(playerid, vehicleid, health_percent,
    fuel_percent, speed_kph, flags = 0, ttl_ms = 1500);
native bool:OMPPlus_VehicleClear(playerid);
```

Flags:

- `OMPPLUS_VEHICLE_FLAG_ENGINE`
- `OMPPLUS_VEHICLE_FLAG_LOCKED`
- `OMPPLUS_VEHICLE_FLAG_LIGHTS`

Example:

```pawn
if (OMPPlus_GetPlayerCapabilities(playerid) & OMPPLUS_CAPABILITY_VEHICLE)
{
    OMPPlus_VehicleSetState(
        playerid,
        vehicleid,
        87,
        42,
        134,
        OMPPLUS_VEHICLE_FLAG_ENGINE | OMPPLUS_VEHICLE_FLAG_LIGHTS,
        1500
    );
}
```

For continuous telemetry, refresh the state before the TTL expires. Call
`OMPPlus_VehicleClear(playerid)` when the player exits the vehicle, the vehicle
is destroyed, or the HUD should otherwise close.

`examples/foundation.pwn` contains:

- `/ompvehicle` — a 30-second static demonstration,
- `/ompvehicleoff` — an explicit clear demonstration.

## Server integration guidance

- Gate publication on `OMPPLUS_CAPABILITY_VEHICLE`.
- Derive values from authoritative server state.
- Prefer a short TTL and periodic refresh over a long-lived stale snapshot.
- Clear immediately on vehicle exit, death, disconnect, or vehicle destruction.
- Do not infer gameplay state from what the client rendered.
- Clamp or reject upstream values before calling the native.

## Verification

Automated tests cover:

- protocol round trip,
- each numeric boundary,
- unknown flags,
- truncation and trailing bytes,
- server registry set/get/clear,
- TTL expiration,
- mismatched clear IDs,
- disconnect and runtime cleanup,
- end-to-end integration with real protocol frames.
