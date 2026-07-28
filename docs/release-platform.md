# Release Platform

OpenMP+ release tooling treats package creation, storage verification,
installation, and rollback as one signed chain. A compiled ASI or component is
not a release by itself.

## Package layout

Each immutable release root contains:

```text
<channel>/<version>/
├── release-manifest.json
├── release-manifest.sig
└── payload/
    ├── client/
    │   ├── openmp-plus.asi
    │   └── openmp-plus/...
    └── server/
        ├── components/openmp-plus.dll
        └── filterscripts/openmp-plus-target-demo.amx   # optional
```

The exact UTF-8 bytes of `release-manifest.json` are signed with
RSA-SHA256-PKCS1. Production keys must be at least RSA-3072.

## Trust chain

The private key is never copied into a package, repository, or live
installation. The installer receives a trusted public key through the separate
`TrustedPublicKeyPath` argument.

Verification happens in this order:

1. Verify the detached manifest signature.
2. Compare the trusted public-key fingerprint with the manifest.
3. Validate manifest schema, release ID, channel, version, and compatibility.
4. Validate every artifact scope and root-confined relative path.
5. Validate every payload file's size and SHA-256.
6. Reject payload files that are not declared in the manifest.

A package is rejected before installation when any step fails.

## Channels and compatibility

`release/compatibility.json` keeps `stable` and `canary` entries separate. Each
entry defines:

- release major/minor,
- wire protocol version,
- matching client and component ranges,
- supported GTA profiles,
- supported SA-MP profiles,
- supported open.mp server range.

For the current 1.0 line, both channels require:

- release `1.0.x`,
- protocol `1`,
- client/component `1.0.x`,
- GTA SA 1.0 US,
- SA-MP 0.3.DL-R1,
- open.mp `>=1.5.0 <2.0.0`.

Package creation fails when the requested version has no matching channel entry.
The verifier also requires manifest client/component versions to agree with the
release version and all declared protocol values to agree.

## 1. Create a signing key

Create keys only in a secured directory outside the repository and release
output. The script refuses to overwrite an existing key and limits the private
key ACL to the current Windows identity.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/New-OpenMPPlusSigningKey.ps1 `
  -PrivateKeyPath C:\secure\openmp-plus-private.xml `
  -PublicKeyPath C:\secure\openmp-plus-public.xml
```

Back up the private key through an appropriate secret-management process. Do not
commit it, place it under `out/releases`, or copy it to a game/server host.

## 2. Build and test

```powershell
cmake --preset windows-x86
cmake --build --preset windows-x86-release --parallel
ctest --preset windows-x86-release
```

If the Pawn demo is included, compile it before package creation and pass its AMX
path explicitly.

## 3. Create an immutable package

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/New-OpenMPPlusRelease.ps1 `
  -ClientBinaryPath out/build/windows-x86/dist/client/Release/openmp-plus.asi `
  -ClientAssetRoot out/build/windows-x86/dist/client/Release/openmp-plus `
  -ServerComponentPath out/build/windows-x86/dist/server/components/Release/openmp-plus.dll `
  -PawnArtifactPath out/foundation-1.0.0.amx `
  -OutputRoot out/releases `
  -Version 1.0.0 `
  -Channel canary `
  -PrivateKeyPath C:\secure\openmp-plus-private.xml `
  -BuildId <git-commit> `
  -CreateArchive
```

The same channel/version root cannot be written twice. A changed build requires
a new version according to the release policy.

## 4. Verify signature and stored payload

The minimum verification checks the signature and every stored payload hash:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/Test-OpenMPPlusRelease.ps1 `
  -ReleaseRoot out/releases/canary/1.0.0 `
  -TrustedPublicKeyPath C:\secure\openmp-plus-public.xml `
  -ExpectedChannel canary
```

## 5. Verify source, storage, and live layers

Supplying build outputs enables source verification. Supplying both installation
roots enables live verification.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/Test-OpenMPPlusRelease.ps1 `
  -ReleaseRoot out/releases/canary/1.0.0 `
  -TrustedPublicKeyPath C:\secure\openmp-plus-public.xml `
  -ExpectedChannel canary `
  -ClientBinaryPath out/build/windows-x86/dist/client/Release/openmp-plus.asi `
  -ClientAssetRoot out/build/windows-x86/dist/client/Release/openmp-plus `
  -ServerComponentPath out/build/windows-x86/dist/server/components/Release/openmp-plus.dll `
  -PawnArtifactPath out/foundation-1.0.0.amx `
  -LiveClientRoot "C:\Games\GTA San Andreas" `
  -LiveServerRoot C:\openmp-server
```

The release is complete only when all requested layers report valid:

- `Signature`
- `StorageHashes`
- `SourceHashes`
- `LiveHashes`

## 6. Transactional installation

Stop the game client and open.mp server before installation so the ASI,
component, AMX, and UI files are not locked.

```powershell
$install = powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/Install-OpenMPPlusRelease.ps1 `
  -ReleaseRoot out/releases/canary/1.0.0 `
  -TrustedPublicKeyPath C:\secure\openmp-plus-public.xml `
  -ClientRoot "C:\Games\GTA San Andreas" `
  -ServerRoot C:\openmp-server `
  -ExpectedChannel canary

$install
```

The installer verifies the complete package before changing live files. Under
each client/server root it prepares:

```text
.openmp-plus-update/<releaseId>/stage
.openmp-plus-update/<releaseId>/backup
```

Stage and backup stay on the same volume as their live target. Existing files
move to backup; verified staged files move into place. Every applied record is
journaled.

If an apply or final-hash check fails, applied entries are processed in reverse
order and the transaction becomes `rolled-back`.

## 7. Manual rollback

Keep the installer's `TransactionPath`. A committed transaction can be restored
while the client and server are stopped:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts/release/Restore-OpenMPPlusRelease.ps1 `
  -TransactionPath <transaction.json> `
  -ClientRoot "C:\Games\GTA San Andreas" `
  -ServerRoot C:\openmp-server `
  -Confirm:$false
```

Restore requires the command-line roots to exactly match the committed journal.
Every scope and relative path is validated again before backup files are moved.

## Promotion checklist

Before promoting canary artifacts to a stable release process:

- [ ] Clean Release/Win32 build completed.
- [ ] All CTest suites passed.
- [ ] Pawn artifact was built from the same commit, if included.
- [ ] Build ID is the exact Git commit SHA.
- [ ] Package signature and stored hashes are valid.
- [ ] Installation completed through the transactional installer.
- [ ] Server loaded the expected OpenMP+ version.
- [ ] Client log shows the expected profile, handshake, and capabilities.
- [ ] Live ASI, assets, component, and AMX match the manifest.
- [ ] Rollback transaction path is retained and tested according to operations policy.
- [ ] Private signing key is absent from repository, archive, package, and live roots.

## Automated release tests

The PowerShell integration suite covers:

- manifest and payload tampering,
- wrong channel,
- path traversal,
- immutable release roots,
- source/storage/live hash equality,
- successful installation,
- manual rollback,
- injected mid-apply failure and automatic rollback.
