# Server-Authoritative UI

## Security model

OpenMP+ UI documents never execute RML or file paths supplied by a client or
server. The server sends a bounded typed model: document ID, lifetime, slots, and
allowed actions. The client renders that model through the packaged
`foundation.rml` template.

Every publication receives an unpredictable, non-zero `documentSessionId`.
Client actions are validated in this order:

1. transport session and monotonic sequence,
2. the document session published for that player,
3. document ID and expiration,
4. allowed and enabled action ID,
5. the exact enabled slot associated with the action,
6. payload permission and the 64-byte payload limit.

If any check fails, `OnPlayerOpenMPPlusDocumentAction` is not called. When a
`CLOSE_ON_SUCCESS` action is accepted, the registry record is consumed before
the callback, preventing replay of the same request.

## Limits

| Field | Limit |
| --- | ---: |
| Document title | 64 bytes |
| Slot label | 40 bytes |
| Slot value | 64 bytes |
| Action label | 40 bytes |
| Action payload | 64 bytes |
| Slots per document | 16 |
| Actions per document | 8 |
| Default lifetime | 30,000 ms |
| Maximum lifetime | 300,000 ms |

Duplicate IDs, zero IDs where prohibited, unsupported flags, malformed lengths,
trailing bytes, and invalid action/slot relationships are rejected.

## Wire messages

| Message | ID | Direction | Purpose |
| --- | ---: | --- | --- |
| `UI_DOCUMENT_OPEN` | 20 | server -> client | Publish the typed document snapshot |
| `UI_DOCUMENT_CLOSE` | 21 | both directions | Close the matching document session |
| `UI_DOCUMENT_ACTION` | 22 | client -> server | Submit an action for server validation |

Application frames use the transport session and application sequence domain.

## Pawn API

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

Action flags:

- `OMPPLUS_UI_ACTION_CLOSE_ON_SUCCESS`
- `OMPPLUS_UI_ACTION_ALLOW_PAYLOAD`

Slot `0` is reserved for document-wide actions such as Close or Confirm. Any
non-zero action slot must already exist in the same pending document.

## Construction lifecycle

```text
DocumentBegin
      |
      +--> DocumentAddSlot (0..16)
      |
      +--> DocumentAddAction (0..8)
      |
      +--> DocumentCommit
                |
                v
     published document session
                |
       action / close / timeout
                |
                v
             cleared
```

Pending construction is server-side. The client sees nothing until `Commit`
succeeds.

## Storage example

`examples/foundation.pwn` implements `/ompstorage` with two slots:

- an enabled water slot with an enabled `Take water` action,
- a locked slot whose action remains disabled,
- a document-wide Close action on slot `0` with `CLOSE_ON_SUCCESS`.

The server accepts `Take water` only with its exact slot ID. The disabled
slot/action pair is both visually unavailable and rejected by the registry.

## Client event bridge

The RmlUi callback never touches RakClient or a feature controller directly.
The render thread copies only the server-owned document session, document,
action, and slot IDs into a bounded 16-entry queue.

The transport worker compares each queued event with its current, unexpired
snapshot. Only a still-allowed event becomes a wire message. The component then
performs the full server-side registry validation before dispatching Pawn.

ESC and right click close the document and send a close message with the same
document session. Chat or focus loss releases modal input without discarding the
document; input can be reacquired when normal gameplay focus returns. Timeout,
disconnect, handshake loss, visibility loss, and runtime shutdown use the same
central cleanup path.

## Server implementation checklist

- Gate use on `OMPPLUS_CAPABILITY_UI`.
- Use stable, non-zero document/slot/action IDs.
- Keep gameplay state in the gamemode; document values are presentation data.
- Revalidate gameplay state inside the callback before changing inventory,
  currency, or ownership.
- Use short lifetimes for state that becomes stale quickly.
- Close or republish after the underlying server state changes.
- Permit payloads only when the action genuinely needs them.
- Treat payload text as untrusted input even after the transport checks.

## Test coverage

- protocol round trips,
- truncation at every byte boundary,
- trailing data and forged payload lengths,
- oversized payloads,
- unpublished/wrong session or document,
- unknown/disabled action,
- wrong/disabled slot,
- unauthorized payload,
- expiration,
- consumed-action replay,
- stale client events,
- input lease cleanup across every close path.
