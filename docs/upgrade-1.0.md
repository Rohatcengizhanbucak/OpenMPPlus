# Upgrade from 0.6 to 1.0

OpenMP+ 1.0 keeps protocol `1` and the existing Target/Document Pawn signatures,
while adding the stable API/version contract, Vehicle feature, capability
masking, crash diagnostics, and complete integration coverage.

## Before the upgrade

- Back up the existing client and server roots.
- Preserve the 0.6 transactional install journal, if one exists.
- Build or obtain a signed 1.0 package from a trusted release process.
- Verify that the package channel matches the intended environment.
- Confirm the compatibility matrix matches the installed GTA, SA-MP, and
  open.mp versions.
- Schedule downtime for both game clients and `omp-server.exe`.

## Server upgrade

1. Stop all game clients and the open.mp server.
2. Select the trusted public key and expected channel explicitly.
3. Verify signature, storage, and source layers with
   `Test-OpenMPPlusRelease.ps1`.
4. Install the client/server roots with
   `Install-OpenMPPlusRelease.ps1`.
5. Start the server and confirm the log contains `OpenMP+ (1.0.0.0)` and
   `Foundation is ready`.
6. Connect a compatible client and verify handshake/capabilities in the client
   log.
7. Run the live hash gate against the same manifest.
8. Retain the installer's `TransactionPath`.

If verification fails, stop both processes and restore the committed transaction
with `Restore-OpenMPPlusRelease.ps1`.

## Pawn changes

Existing 0.6 Target and Document calls do not require signature changes. Add a
compile-time contract check:

```pawn
#if OMPPLUS_API_VERSION != 1
    #error Unsupported OpenMP+ Pawn API
#endif
```

At runtime:

1. Compare `OMPPlus_GetApiVersion()` with `OMPPLUS_API_VERSION`.
2. Wait for `OnPlayerOpenMPPlusReady`.
3. Check `OMPPlus_GetPlayerCapabilities(playerid)` before every feature family.
4. Use `OMPPlus_VehicleSetState` and `OMPPlus_VehicleClear` only when
   `OMPPLUS_CAPABILITY_VEHICLE` is present.
5. Continue revalidating gameplay state inside Target and Document callbacks.

## Client behavior changes

- Target and UI wire messages remain protocol-1 compatible.
- A successful Target selection no longer sends a redundant
  `TARGET_MODE(false)` for an already-consumed context.
- The Vehicle HUD is visible only while server state exists and its TTL has not
  expired.
- Crash handling writes a text diagnostic and minidump to the default
  diagnostics directory.
- English remains the safe client-shell locale fallback; server-owned gameplay
  text is unchanged.

## Backward compatibility

The 1.0 component does not reject an older protocol-1 client solely for being
older. Capability masking determines the safe feature level:

- clients below 0.3 do not receive Target,
- clients below 0.5 do not receive server-authoritative UI,
- clients below 1.0 do not receive Vehicle.

Older clients can continue using their negotiated Target/UI features while
Vehicle remains disabled. API 1 native and callback signatures are preserved
throughout the 1.x line.

## Rollback

Use only the transaction journal produced by the corresponding 1.0 install:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/Restore-OpenMPPlusRelease.ps1 `
  -TransactionPath <transaction.json> `
  -ClientRoot "C:\Games\GTA San Andreas" `
  -ServerRoot C:\openmp-server `
  -Confirm:$false
```

The restore script requires exact root matches and revalidates every scope and
relative path before moving backups.

## Post-upgrade acceptance

- [ ] Component reports version 1.0.0.
- [ ] Pawn API reports version 1.
- [ ] Wire protocol reports version 1.
- [ ] Expected capability bits appear for a 1.0 client.
- [ ] Target opens, selects, clears, and releases modal input.
- [ ] A typed document action reaches Pawn only for an allowed slot/action pair.
- [ ] Vehicle state appears, refreshes before TTL, and clears on exit.
- [ ] Manual diagnostic snapshot succeeds.
- [ ] Client/server shutdown leaves no locked file.
- [ ] Source, package, and live hashes match.
- [ ] Rollback path is retained and operationally documented.
