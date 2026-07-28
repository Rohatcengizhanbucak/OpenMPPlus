# OpenMP+ Client Transport

## Connection model

OpenMP+ does not open an additional network socket. The ASI resolves the
RakClient instance already owned by `samp.dll` and registers RPC 221 on that
connection. Connection ownership, encryption, ordering, and disconnect behavior
therefore remain in the game client's existing network lifecycle.

```text
waiting_for_transport -> handshaking -> ready
          ^                  |            |
          +------------------+------------+
                disconnect or timeout
```

- `HELLO` is sent once per transport generation over the current game
  connection.
- `WELCOME` carries the server-owned session ID, accepted capabilities, and
  heartbeat interval.
- `PING` and `PONG` keep the session alive with monotonic sequence values.
- After three unanswered heartbeat intervals, the client starts a new handshake
  on the same game connection; it does not create a new socket.
- A RakClient pointer change or connection-generation change clears the previous
  session completely.

## Frame contract

Protocol `1` uses a 32-byte header and allows up to 4,096 payload bytes. The
decoder requires the exact frame length and rejects:

- invalid magic, protocol, or header size,
- unknown message types,
- oversized payloads,
- declared/actual size mismatches,
- malformed or trailing message data.

Native structure layouts are never transmitted directly. Multi-byte values are
encoded explicitly as little-endian.

## Client profile matrix

Profile selection uses the PE entry point rather than untrusted file-version
text.

| Client profile | PE entry point | SAMP info | RakClient field | Chat input |
| --- | ---: | ---: | ---: | ---: |
| SA-MP 0.3.7-R1 | `0x31DF13` | `0x21A0F8` | `0x3C9` | `0x21A0E8` |
| SA-MP 0.3.7-R3-1 | `0x0CC4D0` | `0x26E8DC` | `0x2C` | `0x26E8CC` |
| SA-MP 0.3.7-R4 | `0x0CBCB0` | `0x26EA0C` | `0x2C` | `0x26E9FC` |
| SA-MP 0.3.DL-R1 | `0x0FDB60` | `0x2ACA24` | `0x2C` | `0x2ACA14` |

All 28 required RakClient vtable entries must resolve to readable/executable
memory before RPC registration or transmission is enabled. On an unknown or
invalid profile, the ASI remains loaded but the network feature stays inactive.

Vtable slot 25 is the raw-data RPC overload; slot 26 is the BitStream overload.
OpenMP+ sends through slot 26 with an ABI-compatible, non-owning BitStream view.
Passing a raw frame pointer to the BitStream overload causes a null data read
near `samp.dll + 0x1FAC9` during the first `HELLO`.

The live validation environment on July 28, 2026 resolved PE entry point
`0x0FDB60` as SA-MP 0.3.DL-R1. The transport layer does not use GTA executable
addresses. It requires a 32-bit process and a functioning ASI loader.

> The signed 1.0 release matrix currently publishes support for GTA SA 1.0 US
> with SA-MP 0.3.DL-R1. Other address profiles remain code-level profiles until
> `release/compatibility.json` explicitly includes them.

## Capability negotiation

The client proposes capability bits in `HELLO`; the component returns only the
intersection it supports and permits for that client version.

| Capability | Bit | Minimum client feature level enforced by the 1.0 component |
| --- | ---: | --- |
| Target | `1 << 0` | 0.3 |
| Server-authoritative UI | `1 << 1` | 0.5 |
| Vehicle | `1 << 2` | 1.0 |
| Build metadata | `1 << 3` | Negotiated |
| Diagnostics | `1 << 4` | Negotiated |

Feature callers must use the negotiated capability result, not infer support
from a SemVer string.

## Abuse limits

The client applies separate buckets for `HELLO` and `PING`. The component
independently enforces limits per player and message type:

- `HELLO`: at most 4 messages per 10 seconds
- `PING`: at most 12 messages per 10 seconds
- active session idle timeout: 15 seconds
- client frames processed in one tick: at most 64
- client inbound queue: at most 128 frames

The server never trusts client-side rate limiting.

Application messages use their own monotonic sequence domain. Heartbeat
`PING/PONG` sequencing is evaluated independently.

## Diagnostics

Client log:

```text
%LOCALAPPDATA%\OpenMPPlus\client.log
```

The log records:

- resolved profile and address validation,
- RPC registration,
- connection-state transitions,
- handshake and reconnect behavior,
- accepted capabilities,
- sent, received, and rejected frame counters,
- runtime shutdown.

A deployment is not considered verified until the built ASI and installed ASI
have the same SHA-256 hash.

## Automated verification

The test suite covers:

- the address table for all four code-level profiles,
- `HELLO/WELCOME/PING/PONG`,
- capability masking for older protocol-1 clients,
- handshake restart on heartbeat timeout without a second transport,
- full cleanup across 100 consecutive connect/disconnect cycles,
- per-message rate limiting and queue bounds,
- malformed/truncated/trailing protocol inputs,
- real ASI load, exported functions, controlled shutdown, and unload.
