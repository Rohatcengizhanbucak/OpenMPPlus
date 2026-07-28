[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$ReleaseRoot,
    [Parameter(Mandatory = $true)][string]$TrustedPublicKeyPath,
    [ValidateSet('stable', 'canary')][string]$ExpectedChannel,
    [string]$ClientBinaryPath,
    [string]$ClientAssetRoot,
    [string]$ServerComponentPath,
    [string]$PawnArtifactPath,
    [string]$LiveClientRoot,
    [string]$LiveServerRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'OpenMPPlus.Release.psm1') -Force

$verifyParameters = @{
    ReleaseRoot = $ReleaseRoot
    TrustedPublicKeyPath = $TrustedPublicKeyPath
}
if ($PSBoundParameters.ContainsKey('ExpectedChannel')) {
    $verifyParameters.ExpectedChannel = $ExpectedChannel
}
$manifest = Test-OmpReleasePackage @verifyParameters

function Assert-HashMatch {
    param(
        [Parameter(Mandatory = $true)][string]$ExpectedHash,
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Layer
    )

    Assert-OmpRegularFile $Path
    $actualHash = Get-OmpSha256Hex $Path
    if ($actualHash -ne $ExpectedHash.ToLowerInvariant()) {
        throw "$Layer hash mismatch: $Path"
    }
}

$sourceMode = $PSBoundParameters.ContainsKey('ClientBinaryPath') -or
    $PSBoundParameters.ContainsKey('ClientAssetRoot') -or
    $PSBoundParameters.ContainsKey('ServerComponentPath') -or
    $PSBoundParameters.ContainsKey('PawnArtifactPath')
if ($sourceMode -and
    (-not $ClientBinaryPath -or -not $ClientAssetRoot -or -not $ServerComponentPath)) {
    throw 'Source verification requires client binary, client asset root, and server component.'
}

$liveMode = $PSBoundParameters.ContainsKey('LiveClientRoot') -or
    $PSBoundParameters.ContainsKey('LiveServerRoot')
if ($liveMode -and (-not $LiveClientRoot -or -not $LiveServerRoot)) {
    throw 'Live verification requires both client and server roots.'
}

foreach ($artifact in @($manifest.artifacts)) {
    $relativePath = ConvertTo-OmpSafeRelativePath ([string]$artifact.relativePath)
    $expectedHash = ([string]$artifact.sha256).ToLowerInvariant()

    if ($sourceMode) {
        $sourcePath = $null
        if ($artifact.scope -eq 'client' -and $relativePath -eq 'openmp-plus.asi') {
            $sourcePath = $ClientBinaryPath
        }
        elseif ($artifact.scope -eq 'client' -and
                $relativePath.StartsWith(
                    'openmp-plus/', [System.StringComparison]::OrdinalIgnoreCase)) {
            $sourcePath = Resolve-OmpChildPath $ClientAssetRoot (
                $relativePath.Substring('openmp-plus/'.Length))
        }
        elseif ($artifact.scope -eq 'server' -and
                $relativePath -eq 'components/openmp-plus.dll') {
            $sourcePath = $ServerComponentPath
        }
        elseif ($artifact.scope -eq 'server' -and
                $relativePath -eq 'filterscripts/openmp-plus-target-demo.amx') {
            if (-not $PawnArtifactPath) {
                throw 'Manifest includes the Pawn artifact but no source path was supplied.'
            }
            $sourcePath = $PawnArtifactPath
        }
        else {
            throw "No source mapping exists for $($artifact.scope)/$relativePath."
        }
        Assert-HashMatch -ExpectedHash $expectedHash -Path $sourcePath -Layer source
    }

    if ($liveMode) {
        $liveRoot = if ($artifact.scope -eq 'client') {
            $LiveClientRoot
        }
        else {
            $LiveServerRoot
        }
        $livePath = Resolve-OmpChildPath $liveRoot $relativePath
        Assert-HashMatch -ExpectedHash $expectedHash -Path $livePath -Layer live
    }
}

[PSCustomObject]@{
    Valid = $true
    ReleaseId = $manifest.releaseId
    Version = $manifest.version
    Channel = $manifest.channel
    ArtifactCount = @($manifest.artifacts).Count
    Signature = 'valid'
    StorageHashes = 'valid'
    SourceHashes = if ($sourceMode) { 'valid' } else { 'not-requested' }
    LiveHashes = if ($liveMode) { 'valid' } else { 'not-requested' }
}
