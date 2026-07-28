[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$ClientBinaryPath,
    [Parameter(Mandatory = $true)][string]$ClientAssetRoot,
    [Parameter(Mandatory = $true)][string]$ServerComponentPath,
    [string]$PawnArtifactPath,
    [Parameter(Mandatory = $true)][string]$OutputRoot,
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?$')]
    [string]$Version,
    [Parameter(Mandatory = $true)]
    [ValidateSet('stable', 'canary')][string]$Channel,
    [Parameter(Mandatory = $true)][string]$PrivateKeyPath,
    [string]$CompatibilityPath =
        (Join-Path (Split-Path -Parent $PSScriptRoot) '..\release\compatibility.json'),
    [ValidateRange(1, 65535)][int]$ProtocolVersion = 1,
    [string]$BuildId = 'local',
    [switch]$CreateArchive
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'OpenMPPlus.Release.psm1') -Force

foreach ($requiredFile in @($ClientBinaryPath, $ServerComponentPath, $PrivateKeyPath,
                             $CompatibilityPath)) {
    Assert-OmpRegularFile $requiredFile
}
if (-not (Test-Path -LiteralPath $ClientAssetRoot -PathType Container)) {
    throw "Client asset root does not exist: $ClientAssetRoot"
}
if ($PawnArtifactPath) {
    Assert-OmpRegularFile $PawnArtifactPath
}

$compatibilityDocument = Get-Content -LiteralPath $CompatibilityPath -Raw -Encoding UTF8 |
    ConvertFrom-Json
$compatibilityEntry = @($compatibilityDocument.matrix |
    Where-Object { $_.channel -eq $Channel }) | Select-Object -First 1
if ($null -eq $compatibilityEntry) {
    throw "Compatibility table has no '$Channel' entry."
}
if ($compatibilityEntry.protocolVersion -ne $ProtocolVersion) {
    throw 'Requested protocol does not match the compatibility table.'
}
$versionPrefix = "$($compatibilityEntry.releaseMajor).$($compatibilityEntry.releaseMinor)."
if (-not $Version.StartsWith($versionPrefix, [System.StringComparison]::Ordinal)) {
    throw "Version '$Version' is outside the '$Channel' compatibility row."
}

$publicParameters = $null
$privateKey = Import-OmpRsaKey $PrivateKeyPath -RequirePrivate
try {
    $publicParameters = $privateKey.ExportParameters($false)
}
finally {
    $privateKey.Dispose()
}
$publicXml = ConvertTo-OmpRsaXml -Parameters $publicParameters
$temporaryPublicKey = Join-Path ([System.IO.Path]::GetTempPath()) (
    'openmp-plus-public-' + [Guid]::NewGuid().ToString('N') + '.xml')
Write-OmpUtf8NoBom -Path $temporaryPublicKey -Value $publicXml
try {
    $keyFingerprint = Get-OmpPublicKeyFingerprint $temporaryPublicKey
}
finally {
    Remove-Item -LiteralPath $temporaryPublicKey -Force
}

$channelRoot = Join-Path ([System.IO.Path]::GetFullPath($OutputRoot)) $Channel
$releaseRoot = Join-Path $channelRoot $Version
if (Test-Path -LiteralPath $releaseRoot) {
    throw "Release already exists and is immutable: $releaseRoot"
}
[System.IO.Directory]::CreateDirectory($channelRoot) | Out-Null
$stagingRoot = Join-Path $channelRoot (
    ".$Version.staging-" + [Guid]::NewGuid().ToString('N'))
[System.IO.Directory]::CreateDirectory($stagingRoot) | Out-Null

$artifacts = New-Object System.Collections.Generic.List[object]
function Add-ReleaseArtifact {
    param(
        [Parameter(Mandatory = $true)][string]$Source,
        [Parameter(Mandatory = $true)][ValidateSet('client', 'server')][string]$Scope,
        [Parameter(Mandatory = $true)][string]$RelativePath
    )

    Assert-OmpRegularFile $Source
    $safePath = ConvertTo-OmpSafeRelativePath $RelativePath
    $scopeRoot = Join-Path (Join-Path $stagingRoot 'payload') $Scope
    $destination = Resolve-OmpChildPath $scopeRoot $safePath
    [System.IO.Directory]::CreateDirectory((Split-Path -Parent $destination)) | Out-Null
    Copy-Item -LiteralPath $Source -Destination $destination
    $item = Get-Item -LiteralPath $destination
    $artifacts.Add([ordered]@{
        scope = $Scope
        relativePath = $safePath
        size = [int64]$item.Length
        sha256 = Get-OmpSha256Hex $destination
    })
}

try {
    Add-ReleaseArtifact -Source $ClientBinaryPath -Scope client `
        -RelativePath 'openmp-plus.asi'
    $assetRootFull = [System.IO.Path]::GetFullPath($ClientAssetRoot)
    foreach ($asset in Get-ChildItem -LiteralPath $assetRootFull -Recurse -File -Force |
        Sort-Object FullName) {
        Assert-OmpRegularFile $asset.FullName
        $assetRelative = $asset.FullName.Substring(
            $assetRootFull.TrimEnd('\', '/').Length).TrimStart('\', '/')
        Add-ReleaseArtifact -Source $asset.FullName -Scope client `
            -RelativePath ('openmp-plus/' + $assetRelative.Replace('\', '/'))
    }
    Add-ReleaseArtifact -Source $ServerComponentPath -Scope server `
        -RelativePath 'components/openmp-plus.dll'
    if ($PawnArtifactPath) {
        Add-ReleaseArtifact -Source $PawnArtifactPath -Scope server `
            -RelativePath 'filterscripts/openmp-plus-target-demo.amx'
    }

    $sortedArtifacts = @($artifacts | Sort-Object scope, relativePath)
    $releaseId = "$Channel-$Version-$BuildId"
    $manifest = [ordered]@{
        schemaVersion = 1
        releaseId = $releaseId
        version = $Version
        channel = $Channel
        buildId = $BuildId
        protocolVersion = $ProtocolVersion
        publishedAtUtc = [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ')
        signingAlgorithm = 'RSA-SHA256-PKCS1'
        signingKeySha256 = $keyFingerprint
        compatibility = [ordered]@{
            clientVersion = $Version
            componentVersion = $Version
            protocolVersion = $ProtocolVersion
            gtaProfiles = @($compatibilityEntry.gtaProfiles)
            sampProfiles = @($compatibilityEntry.sampProfiles)
            openmpRange = $compatibilityEntry.openmpRange
        }
        artifacts = $sortedArtifacts
    }
    $manifestJson = $manifest | ConvertTo-Json -Depth 8
    $manifestPath = Join-Path $stagingRoot 'release-manifest.json'
    Write-OmpUtf8NoBom -Path $manifestPath -Value $manifestJson

    $manifestBytes = [System.IO.File]::ReadAllBytes($manifestPath)
    $rsa = Import-OmpRsaKey $PrivateKeyPath -RequirePrivate
    try {
        $signature = $rsa.SignData(
            $manifestBytes,
            [System.Security.Cryptography.HashAlgorithmName]::SHA256,
            [System.Security.Cryptography.RSASignaturePadding]::Pkcs1)
    }
    finally {
        $rsa.Dispose()
    }
    Write-OmpUtf8NoBom -Path (Join-Path $stagingRoot 'release-manifest.sig') `
        -Value ([Convert]::ToBase64String($signature))

    Move-Item -LiteralPath $stagingRoot -Destination $releaseRoot
    if ($CreateArchive) {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $archivePath = Join-Path $channelRoot ("OpenMPPlus-$Channel-$Version.zip")
        if (Test-Path -LiteralPath $archivePath) {
            throw "Release archive already exists: $archivePath"
        }
        [System.IO.Compression.ZipFile]::CreateFromDirectory(
            $releaseRoot, $archivePath,
            [System.IO.Compression.CompressionLevel]::Optimal, $false)
    }
}
catch {
    if (Test-Path -LiteralPath $stagingRoot) {
        Remove-Item -LiteralPath $stagingRoot -Recurse -Force
    }
    throw
}

[PSCustomObject]@{
    ReleaseRoot = $releaseRoot
    Version = $Version
    Channel = $Channel
    ArtifactCount = $artifacts.Count
    SigningKeySha256 = $keyFingerprint
}
