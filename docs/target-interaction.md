# OpenMP+ Target Interaction

## Security model

The target menu is not a free-form list of client-generated operations. For each
publication, the component creates an unpredictable `contextId` and stores:

- player,
- context and target IDs,
- absolute expiration,
- enabled and disabled options,
- publication state.

The client submits only `contextId + targetId + optionId`. Before dispatching a
Pawn callback, the component revalidates transport session, monotonic sequence,
context, target, expiration, option existence, and enabled state.

A successful selection consumes the context. Republishing the same target
creates a new context ID, so a delayed selection from the previous publication
is rejected even when `targetId` is unchanged.

## Client state machine

```text
passive prompt
      |
      | ALT
      v
modal menu ---- ESC / right click --> cleared
      |
      +---- chat / focus loss -----> passive prompt
      |
      +---- valid selection -------> cleared
      |
      +---- timeout/disconnect ----> cleared
```

The passive prompt owns no input lease and never blocks gameplay. The modal menu
renews a 650 ms lease for keyboard, mouse, and game controls.

ESC, right click, focus loss, chat input, timeout, disconnect, and runtime
shutdown release the lease. Gameplay keys such as WASD, arrows, jump, and sprint
do not close the menu; while the modal is open, their game-facing state is
neutralized.

With `OMPPLUS_TARGET_FLAG_DIRECT_SELECT`, ALT submits the first enabled option
without creating a modal lease. `OMPPLUS_TARGET_FLAG_HIDE_PROMPT` keeps the
passive hint hidden.

## Render-to-network bridge

RmlUi reads a thread-safe `TargetController::Snapshot`. The
`target_select(option.id)` callback does not access the controller or RakClient.
It writes only the current context, target, and option IDs into a bounded
16-entry queue.

The transport worker consumes the command and rechecks that:

- the context remains active,
- the modal remains open,
- context and target IDs still match,
- the option exists and remains enabled.

Only then does it create `TARGET_SELECT`. The component independently performs
the server-side session, expiration, and single-use registry checks.

## Pawn API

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

Limits:

| Field | Limit |
| --- | ---: |
| Options | 8 |
| Title | 48 bytes |
| Option label | 48 bytes |
| Default lifetime | 1,000 ms |
| Maximum lifetime | 30,000 ms |

Zero option IDs, duplicate option IDs, unsupported flags, and values outside the
limits are rejected.

## Example

```pawn
if (OMPPlus_GetPlayerCapabilities(playerid) & OMPPLUS_CAPABILITY_TARGET)
{
    if (OMPPlus_TargetBegin(playerid, 1001, "Vehicle", 30000))
    {
        OMPPlus_TargetAddOption(playerid, 1001, 1, "Inspect", true);
        OMPPlus_TargetAddOption(playerid, 1001, 2, "Locked action", false);
        OMPPlus_TargetCommit(playerid, 1001);
    }
}

public OnPlayerOpenMPPlusTargetSelect(playerid, targetid, optionid)
{
    if (targetid == 1001 && optionid == 1)
    {
        // Revalidate distance, ownership, and current world state here.
    }
    return 1;
}
```

The complete `/omptarget` demo is in `examples/foundation.pwn`.

## Protocol messages

| Message | ID | Direction | Purpose |
| --- | ---: | --- | --- |
| `TARGET_CONTEXT` | 10 | server -> client | Publish an expiring context and option list |
| `TARGET_CLEAR` | 11 | server -> client | Close only the matching context |
| `TARGET_MODE` | 12 | client -> server | Report modal open/close state |
| `TARGET_SELECT` | 13 | client -> server | Submit an option for validation |

Application messages use a monotonic sequence separate from heartbeat
`PING/PONG` sequencing.

## Validation checklist

- The callback must revalidate current gamemode state.
- A disabled visual option must also be disabled in the server registry.
- A short-lived target should be republished rather than given an excessive TTL.
- Clear a target when the entity disappears or the player leaves its valid
  interaction range.
- Do not infer authorization from `OnPlayerOpenMPPlusTargetMode`; it reports UI
  mode only.

Automated tests cover malformed and stale selections, duplicate IDs, direct
select, modal input cleanup, timeout, focus/chat transitions, disconnect, and
shutdown.
