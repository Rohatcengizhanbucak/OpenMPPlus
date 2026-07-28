[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)][string]$ReleaseRoot,
    [Parameter(Mandatory = $true)][string]$TrustedPublicKeyPath,
    [Parameter(Mandatory = $true)][string]$ClientRoot,
    [Parameter(Mandatory = $true)][string]$ServerRoot,
    [ValidateSet('stable', 'canary')][string]$ExpectedChannel,
    [ValidateRange(0, 10000)][int]$TestFailAfterApplyCount = 0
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

$roots = @{
    client = [System.IO.Path]::GetFullPath($ClientRoot)
    server = [System.IO.Path]::GetFullPath($ServerRoot)
}
foreach ($root in $roots.Values) {
    [System.IO.Directory]::CreateDirectory($root) | Out-Null
}

$releaseToken = ([string]$manifest.releaseId -replace '[^0-9A-Za-z._-]', '_')
$transactionDirectory = Join-Path (
    Join-Path $roots.client '.openmp-plus-update\transactions') $releaseToken
$transactionPath = Join-Path $transactionDirectory 'transaction.json'
if (Test-Path -LiteralPath $transactionPath -PathType Leaf) {
    $previousJournal = Get-Content -LiteralPath $transactionPath -Raw -Encoding UTF8 |
        ConvertFrom-Json
    if ($previousJournal.status -eq 'committed') {
        throw "Release is already committed; restore it before reinstalling: $transactionPath"
    }
}
$entries = New-Object System.Collections.Generic.List[object]
$applied = New-Object System.Collections.Generic.List[object]

foreach ($artifact in @($manifest.artifacts)) {
    $scope = [string]$artifact.scope
    $relativePath = ConvertTo-OmpSafeRelativePath ([string]$artifact.relativePath)
    $root = $roots[$scope]
    $updateRoot = Join-Path $root '.openmp-plus-update'
    $transactionRoot = Join-Path $updateRoot $releaseToken
    $stageRoot = Join-Path $transactionRoot 'stage'
    $backupRoot = Join-Path $transactionRoot 'backup'
    $sourceRoot = Join-Path (Join-Path $ReleaseRoot 'payload') $scope
    $source = Resolve-OmpChildPath $sourceRoot $relativePath
    $staged = Resolve-OmpChildPath $stageRoot $relativePath
    $target = Resolve-OmpChildPath $root $relativePath
    $backup = Resolve-OmpChildPath $backupRoot $relativePath

    [System.IO.Directory]::CreateDirectory((Split-Path -Parent $staged)) | Out-Null
    Copy-Item -LiteralPath $source -Destination $staged
    if ((Get-OmpSha256Hex $staged) -ne ([string]$artifact.sha256).ToLowerInvariant()) {
        throw "Staged artifact hash mismatch: $scope/$relativePath"
    }
    $entries.Add([PSCustomObject]@{
        scope = $scope
        relativePath = $relativePath
        target = $target
        staged = $staged
        backup = $backup
        hadOriginal = Test-Path -LiteralPath $target -PathType Leaf
    })
}

[System.IO.Directory]::CreateDirectory($transactionDirectory) | Out-Null

function Write-Transaction {
    param([Parameter(Mandatory = $true)][string]$Status)

    $journalEntries = @($entries | ForEach-Object {
        [ordered]@{
            scope = $_.scope
            relativePath = $_.relativePath
            hadOriginal = [bool]$_.hadOriginal
        }
    })
    $journal = [ordered]@{
        schemaVersion = 1
        releaseId = $manifest.releaseId
        version = $manifest.version
        channel = $manifest.channel
        clientRoot = $roots.client
        serverRoot = $roots.server
        status = $Status
        entries = $journalEntries
    }
    Write-OmpUtf8NoBom -Path $transactionPath -Value (
        $journal | ConvertTo-Json -Depth 6)
}

function Undo-AppliedEntries {
    $reverseEntries = $applied.ToArray()
    [array]::Reverse($reverseEntries)
    foreach ($entry in $reverseEntries) {
        if (Test-Path -LiteralPath $entry.target -PathType Leaf) {
            Remove-Item -LiteralPath $entry.target -Force
        }
        if ($entry.hadOriginal -and
            (Test-Path -LiteralPath $entry.backup -PathType Leaf)) {
            [System.IO.Directory]::CreateDirectory(
                (Split-Path -Parent $entry.target)) | Out-Null
            Move-Item -LiteralPath $entry.backup -Destination $entry.target
        }
    }
}

Write-Transaction -Status prepared
if (-not $PSCmdlet.ShouldProcess(
    "$($roots.client) and $($roots.server)",
    "Install signed OpenMP+ release $($manifest.releaseId)")) {
    return
}

try {
    $applyCount = 0
    foreach ($entry in $entries) {
        [System.IO.Directory]::CreateDirectory(
            (Split-Path -Parent $entry.target)) | Out-Null
        if ($entry.hadOriginal) {
            [System.IO.Directory]::CreateDirectory(
                (Split-Path -Parent $entry.backup)) | Out-Null
            if (Test-Path -LiteralPath $entry.backup) {
                throw "Backup already exists; refusing to overwrite it: $($entry.backup)"
            }
            Move-Item -LiteralPath $entry.target -Destination $entry.backup
        }

        try {
            Move-Item -LiteralPath $entry.staged -Destination $entry.target
            $applied.Add($entry)
        }
        catch {
            if ($entry.hadOriginal -and
                (Test-Path -LiteralPath $entry.backup -PathType Leaf)) {
                Move-Item -LiteralPath $entry.backup -Destination $entry.target
            }
            throw
        }

        ++$applyCount
        if ($TestFailAfterApplyCount -gt 0 -and
            $applyCount -ge $TestFailAfterApplyCount) {
            throw 'Deterministic update failure requested by the test harness.'
        }
    }

    foreach ($artifact in @($manifest.artifacts)) {
        $liveRoot = $roots[[string]$artifact.scope]
        $livePath = Resolve-OmpChildPath $liveRoot ([string]$artifact.relativePath)
        if ((Get-OmpSha256Hex $livePath) -ne
            ([string]$artifact.sha256).ToLowerInvariant()) {
            throw "Post-install hash mismatch: $($artifact.scope)/$($artifact.relativePath)"
        }
    }
    Write-Transaction -Status committed
}
catch {
    Undo-AppliedEntries
    Write-Transaction -Status rolled-back
    throw
}

[PSCustomObject]@{
    Installed = $true
    ReleaseId = $manifest.releaseId
    Version = $manifest.version
    Channel = $manifest.channel
    TransactionPath = $transactionPath
    AppliedFiles = $applied.Count
}
