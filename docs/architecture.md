# OpenMP+ Architecture

## Trust boundary

The client reports user intent and renders server-owned state. It is never the
authority for ownership, distance, economy, collision, inventory, vehicle
physics, or any other gameplay rule.

Responsibility is split as follows:

| Layer | Trusted responsibility |
| --- | --- |
| Gamemode | Gameplay policy and final state changes |
| Pawn binding | A narrow, versioned API and callback surface |
| open.mp component | Transport/session integrity and server-owned feature registries |
| Wire protocol | Bounded, versioned, explicitly encoded messages |
| Win32 client core | Connection state, input ownership, rendering, and typed feature snapshots |
| Game adapters | Version-specific addresses, hooks, and game integration |

```text
Pawn / Gamemode
      |
Pawn binding
      |
open.mp component
      |
Versioned RPC envelope (RPC 221)
      |
Win32 client core
      |
Game adapter + input + render + feature modules
```

Every client-originated action is validated at more than one boundary. Passing a
client-side check is never sufficient to trigger a Pawn callback.

## Layer map

### Protocol

`include/openmp_plus/protocol.hpp` and `src/protocol/protocol.cpp` implement a
platform-independent byte codec. The codec:

- never copies native struct memory directly to the network,
- explicitly encodes integer values as little-endian,
- validates the magic value, protocol version, header size, payload size, and
  exact frame size,
- rejects unknown messages, unknown flags, malformed fields, and trailing data,
- carries session, sequence, and request identifiers,
- limits payloads to 4,096 bytes and complete frames to 4,128 bytes.

Protocol version `1` contains handshake, heartbeat, target, typed UI document,
and vehicle messages.

### Core

The core library has no GTA or open.mp header dependency. Its services include:

- connection and heartbeat state,
- session and replay validation,
- rate limiting,
- input lease ownership,
- module startup/rollback,
- target state and target registries,
- server-authoritative document state and registries,
- vehicle state and registries,
- bounded feature event queues.

This separation allows the security-sensitive state machines to run in ordinary
test executables on both Windows and portable CI hosts.

### Win32 client

The ASI entry point does minimal loader-lock work: it records the module
identity, disables thread callbacks, and schedules deferred bootstrap. Profile
resolution, logging, RPC registration, rendering initialization, and file access
happen outside loader lock.

The client does not create a second socket. It resolves the RakClient instance
owned by `samp.dll`, validates the selected profile and vtable, and registers RPC
221 on the game's existing connection.

The connection controller is separate from the platform adapter. Handshake,
heartbeat, timeout, reconnect, and cleanup can therefore be tested without a
running game.

### Rendering and UI

The D3D9 backend waits for GTA's existing device. It uses a per-device vtable
copy rather than modifying the process-wide D3D9 vtable. It emits frame,
device-lost, and device-reset callbacks while keeping hook addresses outside
feature code.

Each UI frame is protected by a complete D3D9 state block. RmlUi consumes the
backend callback surface and installs no separate render hook. RmlUi Core and
FreeType are linked into the client, while RML, RCSS, fonts, and licenses are
loaded from the root-confined `openmp-plus/` distribution beside the ASI.

Absolute paths, traversal, malformed paths, and canonical paths that escape
through junctions or symbolic links are rejected before a resource is opened.

### Server component

The component attaches to open.mp component and network services. It accepts a
`HELLO`, creates a server-owned session, negotiates capability bits, and returns
a `WELCOME`. Every later client message is checked against the current session
and its message-specific monotonic sequence.

Feature registries remain server-owned:

- target contexts are unpredictable, expiring, and single-use on success,
- UI document sessions authorize exact action/slot relationships,
- vehicle state is passive telemetry and can be cleared independently.

### Pawn binding

The stable Pawn API is declared in `bindings/pawn/openmp_plus.inc`. It exposes
foundation/version queries plus Target, Document, and Vehicle functions.

Gamemodes should check all three relevant contracts:

```pawn
#if OMPPLUS_API_VERSION != 1
    #error Unsupported OpenMP+ Pawn API
#endif

if (OMPPlus_GetApiVersion() == OMPPLUS_API_VERSION &&
    OMPPlus_IsReady(playerid) &&
    (OMPPlus_GetPlayerCapabilities(playerid) & OMPPLUS_CAPABILITY_TARGET))
{
    // The negotiated Target feature is available for this player.
}
```

Platform SemVer, Pawn API version, wire protocol version, and negotiated feature
capabilities are deliberately separate values.

## Input ownership model

Input suppression is not a global Boolean. Each request is a lease containing:

- an owner,
- an interaction mode,
- a resource mask,
- a priority,
- an absolute timeout.

Leases are renewed while their modal owner remains active and are automatically
removed after expiration. Passive overlays do not request the game-controls
resource.

Target and document modals share deterministic cursor and game-input cleanup.
Selection, ESC, right click, timeout, disconnect, visibility loss, and runtime
shutdown converge on the same cleanup paths.

## Target data flow

1. Pawn builds a target and its options.
2. The component assigns an unpredictable context ID and expiration time.
3. The client receives a typed snapshot and renders a passive prompt.
4. ALT opens the modal, or direct-select chooses the first enabled option.
5. The render thread queues only context, target, and option IDs.
6. The transport worker revalidates its current snapshot.
7. The component revalidates session, sequence, context, target, option, enabled
   state, and expiration.
8. Only then is the Pawn callback invoked.

A successful selection consumes the context, preventing replay.

## Server-authoritative document flow

1. Pawn begins a document, adds bounded typed slots, and adds allowed actions.
2. `Commit` creates an unpredictable document session and absolute expiration.
3. The client fills the packaged `foundation.rml` data model; it never receives
   arbitrary RML or an asset path from the server.
4. A RmlUi event enters a bounded render-to-worker queue.
5. The worker checks the current document snapshot.
6. The component checks network session/sequence, document session, document,
   action, slot, enabled state, payload permission, payload size, and expiration.
7. A `CloseOnSuccess` action consumes the registry entry before the Pawn callback.

## Vehicle data flow

The server publishes a player-specific snapshot with vehicle ID, health and fuel
percentages, speed, flags, and a strict TTL. The client only renders that state in
the packaged HUD. It does not calculate physics, fuel consumption, locks, or
speed.

Expiration, an explicit clear, disconnect, handshake loss, and runtime shutdown
all clear the client controller through the same centralized state path.

## Versioning boundary

OpenMP+ 1.0 fixes the Pawn API version at `1` while retaining wire protocol `1`.
Capability negotiation allows a 1.0 component to continue a protocol-1 handshake
with older clients and mask features that those clients do not support.

The compatibility matrix in `release/compatibility.json` is the release
authority. An address profile in client code does not, by itself, make that
profile part of a supported release.

## Failure and diagnostics model

- Unsupported client profiles keep the ASI loaded but leave transport inactive.
- Invalid game pointers or signatures disable the relevant fixed-offset path.
- UI visibility fails closed when world/menu state cannot be read safely.
- Module startup rolls back already-started modules after a later failure.
- The crash filter writes a text report and minidump, then chains the previously
  installed unhandled-exception filter when one exists.
- Signed installers verify the entire package before applying files and roll back
  applied records in reverse order if an apply or final-hash check fails.

## Verification strategy

The test suite separates concerns:

- codec and boundary unit tests,
- connection, session, replay, and rate-limit tests,
- target/document/vehicle controller and registry tests,
- a real-byte integration flow across handshake and all stable features,
- Windows ASI load/export/stop/unload smoke tests,
- signed release, tamper, source/storage/live hash, install, and rollback tests.

The release gate additionally requires source artifacts, packaged artifacts, and
installed live artifacts to match the same manifest hashes.
