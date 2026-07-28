# UI Runtime

## Runtime ownership

The client starts the `d3d9_render` module before the transport/UI feature
modules. The UI runtime does not create a second Direct3D device and does not
install a separate feature-specific render hook. It waits for GTA SA 1.0 US to
publish its existing `IDirect3DDevice9`.

The runtime is responsible for:

- D3D9 frame and reset lifecycle,
- RmlUi/FreeType initialization,
- root-confined assets,
- DPI and safe-zone layout,
- thread-safe feature data models,
- modal cursor and physical game-input isolation,
- fail-closed game/menu visibility,
- opt-in developer debugging.

## D3D9 backend

The process-wide D3D9 vtable is never modified. OpenMP+ creates a 119-entry
vtable copy for the resolved game device and redirects:

| Method | Vtable index |
| --- | ---: |
| `Reset` | 16 |
| `Present` | 17 |
| `EndScene` | 42 |

This limits hook ownership to one device object. During shutdown, the original
vtable is restored atomically only when the device still points at the OpenMP+
copy. A hook installed later by another module is not overwritten.

## Frame contract

The normal path renders immediately before the first `EndScene` call in a
present interval. If the game emits no `EndScene`, `Present` uses a guarded
`BeginScene`/`EndScene` fallback. The UI callback runs at most once per present
interval.

Gameplay uses intermediate render surfaces, including a 2048-pixel-wide target,
that are not the implicit swap-chain backbuffer. OpenMP+ compares COM identity
with the actual backbuffer and refuses to render on intermediate targets. The
`Present` fallback also renders only when the backbuffer is already active and
does not change render-target or depth-stencil bindings.

Each callback receives read-only frame context:

- D3D9 device,
- GTA window handle,
- viewport width and height,
- monotonic frame number.

Before the callback, the backend captures a `D3DSBT_ALL` state block. It reapplies
that block after rendering. An exception in UI code is contained, the state is
still restored, and the error is logged once instead of crossing into the game
render loop.

## Device reset

`deviceLost` is emitted before `Reset`; `deviceReset` is emitted after a
successful reset. RmlUi renderer textures use the D3D9 managed pool and survive
the reset. Both events still reach the RmlUi lifecycle and diagnostics surface.

## RmlUi context

The client links:

- RmlUi Core at commit `d3d5793ca4caba7e14e368186acc2c6a5233af98`,
- FreeType at commit `534ad3456055ee1f65ecde3bcf22a656a31514d1`.

On the first valid game frame:

1. Register system, file, and D3D9 render interfaces.
2. Load the packaged Lato font through FreeType.
3. Create the viewport-sized `openmp-plus` context.
4. Create the `openmp_plus` data model.
5. Load `foundation.rml` as the persistent document.
6. Keep the document hidden until the visibility gate opens.

The context is updated and rendered each frame and resized when the backbuffer
changes. The renderer uses RmlUi's premultiplied-alpha contract with
`ONE / INV_SRC_ALPHA` blending.

Supported rendering features include:

- compiled geometry,
- scissor regions,
- generated font textures,
- uncompressed 24-bit and 32-bit TGA assets.

## DPI and safe zone

OpenMP+ does not change GTA's DPI-awareness mode. It reads window DPI through
`GetDpiForWindow`, falling back to the window device context when necessary.

The RmlUi density-independent pixel ratio is the larger safe value of:

- `window DPI / 96`,
- backbuffer-to-client scaling.

The result is clamped to `1.0..2.5`, allowing correct behavior in both DPI-aware
and Windows-virtualized legacy window configurations.

All passive and modal content lives under one `safe-zone` root:

- base overscan is 2.5% of the shorter dimension,
- DPI-aware minimum/maximum guards prevent extreme margins,
- wider-than-16:9 backbuffers expand the horizontal inset to preserve a centered
  16:9 design area,
- horizontal inset is capped at 22% of screen width,
- vertical inset is capped at 12%,
- insets use physical `px`; visual sizes use DPI-scaled `dp`,
- the top-right diagnostic badge reserves an additional `300dp` for GTA's
  weapon/money HUD.

Layout variables are dirtied only when the calculated values change.
`calculateUiViewportLayout` is platform-independent and tested with 1080p,
4K/200% DPI, DPI virtualization, 21:9, and extreme ultrawide inputs.

## Data model binding

The `openmp_plus` data model is created before the document loads. It exposes:

- runtime state,
- selected locale and client-owned UI strings,
- target active/prompt/modal state,
- context and target IDs,
- target title and primary action,
- target option array,
- document active/session/ID/title,
- document slot and action arrays,
- vehicle HUD active/ID/speed/health/fuel/flags.

Feature controllers are mutated only on the transport worker. After meaningful
state changes, they publish locked, copyable snapshots. The render thread
converts those copies into RmlUi model values and marks only changed variables
dirty.

RmlUi therefore never holds a pointer into worker-owned controller memory.

## Localization

Client-owned shell text is stored in platform-independent English and Turkish
catalogs. Resolution order is:

1. `OPENMP_PLUS_LOCALE` process override,
2. Windows `GetUserDefaultLocaleName`,
3. safe fallback to English.

Accepted forms include `en`, regional English tags, `tr`, `tr-TR`, and
underscore-separated equivalents. An invalid override falls back to system
locale; an unsupported system locale falls back to English.

The selected locale, runtime status, target modifier key, and modal-close hints
are bound to the data model. The document root receives the matching `lang`
attribute.

Target titles, option labels, document values, and other gameplay strings remain
server-owned. The client does not guess or translate them. A multilingual server
must publish the appropriate text for each player.

## Developer debugger

RmlUi's debugger target is linked into the client but is disabled for normal
players. It is initialized only when the launcher or game process has:

```powershell
$env:OPENMP_PLUS_UI_DEBUGGER = "1"
Start-Process "C:\path\to\omp-launcher.exe"
```

The child GTA process inherits the environment variable. While the world and UI
visibility gate are active, the `F10` press edge toggles the debugger. Holding
the key does not repeat the toggle.

When visible, the debugger shares the same:

- RmlUi mouse event bridge,
- SA-MP cursor ownership,
- GTA `SetCursorPos` guard,
- `CPad` neutralization.

Clicking the inspector or data-model panels therefore does not move the camera,
character, or weapon. Closing with `F10` releases cursor/input ownership.
Transport loss, world/HUD loss, or the global UI visibility gate forcibly hides
the debugger and releases ownership.

Without the environment variable, debugger documents are not created and `F10`
remains available to normal game behavior.

## Render-to-worker event bridge

RmlUi callbacks never touch RakClient or feature-controller state directly.
They copy server-owned identifiers into bounded queues:

- target selection queue: at most 16 entries,
- document action queue: at most 16 entries.

The transport worker compares each event with its current snapshot. It rejects
stale sessions, closed modals, changed IDs, disabled options/actions/slots, and
expired state before encoding a wire message. The component then performs its
own independent server-side validation.

## Modal input isolation

While a modal is visible:

1. Win32 cursor position is copied into the RmlUi context each frame.
2. Mouse button edges become RmlUi mouse events.
3. The runtime tracks the cursor display count and previous clip rectangle.
4. A renewable input lease owns keyboard, mouse, and game controls.
5. GTA-facing pad, keyboard, joystick, and mouse state is neutralized after the
   original pad update.

The physical GTA hook is installed only when the GTA SA 1.0 US signature
matches. If another ASI already installed an `E9` detour at `CPad::UpdatePads`,
OpenMP+ preserves that target as the original chain and neutralizes state after
it returns.

When a modal closes, ESC, ALT, and mouse buttons must first be physically
released. Four additional transition frames are then neutralized. This prevents
one long or low-FPS key press from leaking into GTA's pause, fire, aim, or camera
behavior.

The GTA executable's `USER32!SetCursorPos` IAT slot is guarded while OpenMP+ owns
a modal. Cursor-centering calls are reported as successful but are not applied.
On shutdown, the IAT entry is restored only if it still points to the OpenMP+
hook.

## SA-MP cursor bridge

For SA-MP 0.3.DL-R1, OpenMP+ validates:

- PE entry point `0x0FDB60`,
- the `CGame` reference,
- the `SetCursorMode` prologue signature.

Only after all checks pass does a modal acquire SA-MP cursor mode 2, and only
when the current mode is 0. On close, it returns to mode 0 immediately when the
same `samp.dll` and `CGame` instance remain active and OpenMP+ still owns mode 2.

This aligns Direct3D cursor visibility, camera lock, and input reactivation with
SA-MP's own chat/dialog lifecycle.

If profile, signature, or pointers cannot be validated, no fixed-offset call is
made. The runtime uses its guarded Win32/D3D fallback.

RmlUi `SetMouseCursor` changes are permitted only in the fallback modal. This
prevents `cursor: pointer` hover styles from visually replacing SA-MP's Direct3D
cursor.

## Close paths

Target/document selection, ESC, right click, timeout, disconnect, handshake loss,
visibility loss, and runtime stop converge on shared cleanup. Cleanup:

- releases pressed mouse state,
- releases the input lease,
- restores the clip rectangle,
- balances/hides the Win32 cursor as appropriate,
- recenters the foreground game cursor when required,
- releases SA-MP cursor mode ownership,
- clears or preserves the feature snapshot according to the close reason.

Chat/focus loss can temporarily release a document modal lease without deleting
the document, allowing safe reacquisition after gameplay focus returns.

## Visibility gate

Passive UI is visible only when:

- the transport handshake is `ready`,
- the GTA player world is ready,
- the GTA HUD is ready,
- main menu, pause menu, and front-end menu flags are inactive.

Opening the pause menu hides the document in the same frame; returning to
gameplay shows it again. If any fixed GTA state address cannot be read safely,
the policy fails closed and renders no OpenMP+ UI.

## Asset boundary

Runtime assets live beside the ASI:

```text
openmp-plus/
├── ui/
│   ├── foundation.rml
│   ├── theme.rcss
│   └── fonts/...
└── licenses/...
```

The file interface rejects:

- empty paths,
- absolute or rooted paths,
- paths longer than 1,024 characters,
- embedded nulls,
- `..` traversal,
- canonical escapes through junctions or symbolic links.

No network message can select an arbitrary asset path.

When Windows legacy file virtualization is active, `GetModuleFileName` can
describe the requested physical path while the ASI actually loads from
VirtualStore. OpenMP+ opens the module read-only and uses
`GetFinalPathNameByHandle` to find its real backing path, keeping ASI, RML, fonts,
and licenses under the same canonical root.

## Validation record

The completed UI runtime has been validated with:

- GTA SA 1.0 US and SA-MP 0.3.DL-R1,
- implicit 1920x1080 backbuffer selection while rejecting the 2048x1024
  intermediate target,
- hide/show behavior across loading, gameplay, and ESC pause states,
- target prompt, modal click, worker validation, server acceptance, and clear,
- physical pad/cursor isolation during target and document modals,
- SA-MP cursor mode 2 acquisition and mode 0 release,
- 1920x1080 at 120 DPI (`dpRatio=1.25`, safe inset `27,27,27,27`),
- English/Turkish locale selection and English fallback,
- repeated opt-in debugger open/close and pointer interaction,
- source/live ASI and UI asset SHA-256 equality,
- Release/Win32 core, integration, client-load, and release-pipeline tests.
