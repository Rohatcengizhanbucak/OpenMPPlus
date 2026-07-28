# OpenMP+ Roadmap

This document records the completed path from the initial transport foundation
to the 1.0 stable platform. Checked items are implemented in the source tree and
covered by the release gates described for each milestone.

## 0.1 — Foundation

- [x] CMake-based Win32 build
- [x] Versioned binary frame
- [x] `HELLO/WELCOME/PING/PONG`
- [x] Server-owned sessions
- [x] Sequence and replay validation
- [x] Expiring input leases
- [x] Module lifecycle with startup rollback
- [x] Minimal ASI and open.mp component
- [x] Pawn readiness API
- [x] Automated tests

**Release gate:** Debug and Release builds, core tests, and real open.mp component
loading must succeed.

### Outcome

The foundation established a platform-independent codec, deterministic module
startup/shutdown, and a minimal trust boundary. The component owns sessions; the
client can report readiness but cannot authorize gameplay.

## 0.2 — Client transport

- [x] GTA/SA-MP profile matrix
- [x] Game adapter and address resolution
- [x] RPC adapter over the existing game connection
- [x] Reconnect and heartbeat
- [x] Per-message rate limits
- [x] Network diagnostics

**Release gate:** 100 consecutive connect/disconnect cycles must leave no stale
session and must never create a second network connection.

### Outcome

The Win32 adapter attaches only to the game's RakClient instance. The portable
connection state machine passed the 100-cycle cleanup test.

### 0.3.2 transport correction

The raw-data and BitStream RPC overload order was aligned with the real SA-MP
RakClient ABI. Transmission now uses a non-owning ABI-compatible BitStream view.
Treating a raw frame as a BitStream caused a null data read near
`samp.dll + 0x1FAC9` on the first `HELLO`.

## 0.3 — Target vertical slice

- [x] Server-owned target context
- [x] Expiring option list
- [x] Passive prompt vs modal menu
- [x] Modal input, chat, focus, ESC, and right-click behavior
- [x] Pawn callbacks
- [x] Malformed and stale selection tests

**Release gate:** Keyboard, mouse, and game-control leases must be released on
every close path.

### Outcome

Direct-select works end to end without a render dependency. Modal cleanup is
covered across selection, chat, focus, ESC, right click, timeout, disconnect,
visibility loss, and shutdown.

## 0.4 — UI runtime

- [x] D3D9 render backend
- [x] RmlUi context and asset boundary
- [x] Data model binding
- [x] Render-to-worker event bridge
- [x] Modal input ownership and GTA control isolation
- [x] DPI and safe-zone scaling
- [x] Localization
- [x] Opt-in developer debugger

**Release gate:** One runtime must support passive HUD content, transient status,
and modal documents while preserving game render/input state.

### D3D9 and RmlUi foundation

The backend waits for the GTA SA 1.0 US device and installs a per-device vtable
copy for `Reset`, `Present`, and `EndScene`. Each render callback is isolated by
a complete state block. Device-lost/reset events and ownership-aware shutdown
share the same lifecycle.

RmlUi Core and FreeType are linked at fixed commits. One context is created on
the first valid game frame. RML, RCSS, fonts, and licenses are read only through
the root-confined asset interface beside the ASI.

### 0.4.2 — Backbuffer selection

The 2048x1024 intermediate gameplay render target was excluded from UI drawing.
RmlUi renders only while the implicit 1920x1080 swap-chain backbuffer is active,
preventing a duplicated overlay after gameplay composition.

### 0.4.3 — Visibility gate

The document remains hidden until transport is ready, the player world/HUD is
ready, and GTA is not in main, pause, or front-end menus. Invalid state pointers
fail closed.

### 0.4.4 — Data model

`TargetController::Snapshot` crosses from the transport worker to the render
thread through a locked copy. The `openmp_plus` data model binds runtime state,
context/target IDs, title, prompt/modal state, and option arrays.

### 0.4.5 — Event bridge

RmlUi selection callbacks enqueue IDs into a bounded 16-entry queue. The
transport worker revalidates modal state, context, target, and option before
sending `TARGET_SELECT`.

Live GTA validation opened `/omptarget` with ALT, queued a left-click selection,
passed worker and server validation, received `TARGET_CLEAR`, and released cursor
and input state in the same frame chain.

### 0.4.6 — Physical input isolation

When a modal is visible, GTA SA 1.0 US pad, keyboard, and mouse state is
neutralized after the original `CPad::UpdatePads`. Closing waits for physical
ESC/ALT/mouse release and applies four transition frames.

The GTA `SetCursorPos` import is guarded during modal ownership, preventing game
cursor recentering and camera movement. WASD and other gameplay keys no longer
close the context; they remain isolated while the modal is open.

### 0.4.7 — Win32 cursor cleanup

Shutdown/close cleanup now hides the cursor for the foreground GTA window,
recenters it, applies a null cursor, and restores the previous clip rectangle.
This fixed Win32 display-count ownership but revealed SA-MP's separate Direct3D
cursor mode.

### 0.4.8 — SA-MP cursor bridge

For DL-R1, the PE entry point, `CGame` reference, and `SetCursorMode` prologue are
validated before fixed-offset calls. A modal acquires cursor mode 2 only from
mode 0 and returns to mode 0 only while ownership and the same runtime instance
remain valid.

Unsupported profiles use the guarded Win32/D3D fallback.

### 0.4.9 — RmlUi cursor policy

Native RmlUi cursor updates are disabled while SA-MP owns the Direct3D cursor.
Hover styles can no longer replace that cursor. Native cursor updates remain
available only in the fallback modal.

### 0.4.10 — Target hover feedback

Enabled options gained a brighter turquoise hover surface, fixed-width border,
and highlighted index badge. Normal options retain a transparent border of the
same width, preventing layout movement. Disabled options do not receive hover.

### 0.4.11 — DPI and safe zones

Window DPI and backbuffer/client ratios are combined without changing the
process DPI-awareness mode. A shared safe-zone protects overscan, centers a 16:9
design area on ultrawide backbuffers, and reserves GTA's weapon/money HUD area.

The pure layout function is tested at 1080p, high DPI, DPI virtualization, 21:9,
and extreme ultrawide ratios. A live 1920x1080 / 120 DPI run produced
`dpRatio=1.25` and `safe=27,27,27,27`.

### 0.4.12 — Localization

Platform-independent English and Turkish shell catalogs were added. Process
override takes precedence over Windows user locale; invalid or unsupported
values fall back to English. Server-owned target and document text is not
translated by the client.

### 0.4.13 — Developer debugger

RmlUi's debugger is linked but created only with
`OPENMP_PLUS_UI_DEBUGGER=1`. `F10` toggles it on the press edge. The debugger
shares cursor, cursor-warp, and physical input isolation with feature modals and
is forcibly hidden when the visibility gate closes.

## 0.5 — Server-authoritative UI

- [x] Document session registry
- [x] Allowed action/slot contract
- [x] Request expiration
- [x] Inventory/storage example
- [x] Payload fuzz tests

**Release gate:** A client must not trigger a Pawn callback for an unpublished
document or unauthorized action.

### Outcome

Each publication has an unpredictable document session, strict TTL, up to 16
typed slots, and up to 8 allowed actions. Actions match an exact slot. Disabled
state, wrong sessions/IDs, expiration, and unauthorized payloads are rejected
before callback dispatch.

The client never loads server-supplied RML or asset paths. It renders the typed
model through the packaged foundation template. The `/ompstorage` example
demonstrates enabled, locked, and document-wide actions.

### Live validation

A GTA SA 1.0 US session opened `/ompstorage` with two slots and three actions.
`action=1, slot=1` passed render-queue, worker, and component-registry validation.
The server close response removed the document and returned SA-MP cursor mode
from 2 to 0. Timeout and ESC paths also released input.

The live Win32 ASI, component, AMX, and UI assets matched their source hashes.

## 0.6 — Release platform

- [x] Signed manifest
- [x] Stable and canary channels
- [x] Transactional update and rollback
- [x] Component/client compatibility matrix
- [x] Source, storage, and live hash verification

**Release gate:** Missing, invalidly signed, incompatible, or tampered packages
must be rejected before any live file is changed.

### Outcome

The manifest records scope, safe relative path, size, and SHA-256 for every
artifact. Exact manifest bytes are signed by a trusted RSA-3072-or-stronger key.
The public key is supplied independently and its fingerprint must match the
manifest.

The installer stages and backs up files on the same volume, journals every
operation, and automatically reverses applied entries after an apply or
final-hash failure. A committed transaction supports separate manual restore.

The integration suite covers tampering, wrong channels, path traversal,
immutable release roots, source/storage/live equality, successful install,
manual restore, and injected mid-apply failure.

### Live 0.6 validation record

A nine-artifact `canary/0.6.0` package was built from real Win32 ASI, component,
Pawn AMX, and UI outputs and signed with a local RSA-3072 validation key. The
transactional installer backed up 0.5 files and applied the package across two
live roots. Signature, storage, source, and live gates all returned valid; the
server loaded `OpenMP+ (0.6.0.0)` and reached foundation-ready state.

That validation key and package were not published to GitHub.

## 1.0 — Stable platform

- [x] Stable Pawn API
- [x] Backward-compatibility policy
- [x] Target, UI, and Vehicle modules
- [x] Crash diagnostics
- [x] 1.0 upgrade guide
- [x] Complete integration test suite

**Release gate:** Pawn API, feature capability matrix, platform SemVer, and wire
protocol must be independently queryable. Target/UI/Vehicle lifecycles must pass
through real codec frames together, and no modal/input resource may remain owned
after the test.

### Stable API

`OMPPLUS_API_VERSION` is fixed at `1`. Runtime version and per-player capability
queries are available. 1.x compatibility, deprecation, SemVer, and protocol
change rules are documented.

The 1.0 component keeps protocol-1 handshakes with older clients while masking:

- Target below client 0.3,
- UI below client 0.5,
- Vehicle below client 1.0.

### Vehicle module

The server publishes expiring health, fuel, speed, and state flags. The passive
HUD does not own input. The decoder rejects unknown flags, out-of-range values,
truncation, and trailing bytes. TTL, clear, disconnect, handshake loss, and
runtime stop all clear state.

### Crash diagnostics

The Win32 runtime writes exception/register and loaded-module text reports plus
minidumps, then chains the previous unhandled-exception filter. A manual
diagnostic export is validated through real ASI load/export/stop/unload.

### Integration coverage

The core integration executable runs handshake, session/sequence, Target,
Document, and Vehicle flows through real codec bytes. The release integration
suite independently verifies signing, tampering, source/storage/live hashes,
installation, and rollback.

## Current status

The source baseline is `1.0.0` with Pawn API `1` and wire protocol `1`. Future
1.x work must preserve the stable API and backward-compatibility policy.

Published release readiness is still determined by the signed package,
compatibility, automated test, and source/storage/live verification gates—not by
the roadmap checkbox alone.
