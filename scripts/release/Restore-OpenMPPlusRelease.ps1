[CmdletBinding(SupportsShouldProcess = $true, ConfirmImpact = 'High')]
param(
    [Parameter(Mandatory = $true)][string]$TransactionPath,
    [Parameter(Mandatory = $true)][string]$ClientRoot,
    [Parameter(Mandatory = $true)][string]$ServerRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'OpenMPPlus.Release.psm1') -Force

Assert-OmpRegularFile $TransactionPath
$journal = Get-Content -LiteralPath $TransactionPath -Raw -Encoding UTF8 | ConvertFrom-Json
if ($journal.schemaVersion -ne 1 -or $journal.status -ne 'committed') {
    throw 'Only a committed OpenMP+ transaction can be restored.'
}

$roots = @{
    client = [System.IO.Path]::GetFullPath($ClientRoot)
    server = [System.IO.Path]::GetFullPath($ServerRoot)
}
if ($roots.client -ne [System.IO.Path]::GetFullPath([string]$journal.clientRoot) -or
    $roots.server -ne [System.IO.Path]::GetFullPath([string]$journal.serverRoot)) {
    throw 'Rollback roots do not match the committed transaction.'
}

$releaseToken = ([string]$journal.releaseId -replace '[^0-9A-Za-z._-]', '_')
$entries = @($journal.entries)
foreach ($entry in $entries) {
    if ($entry.scope -notin @('client', 'server')) {
        throw "Rollback entry has an invalid scope: $($entry.scope)"
    }
    $relativePath = ConvertTo-OmpSafeRelativePath ([string]$entry.relativePath)
    if ([bool]$entry.hadOriginal) {
        $root = $roots[[string]$entry.scope]
        $backupRoot = Join-Path (
            Join-Path $root '.openmp-plus-update') (Join-Path $releaseToken 'backup')
        $backup = Resolve-OmpChildPath $backupRoot $relativePath
        if (-not (Test-Path -LiteralPath $backup -PathType Leaf)) {
            throw "Rollback backup is missing: $backup"
        }
    }
}

if (-not $PSCmdlet.ShouldProcess(
    "$($roots.client) and $($roots.server)",
    "Rollback OpenMP+ release $($journal.releaseId)")) {
    return
}

$reverseEntries = @($entries)
[array]::Reverse($reverseEntries)
foreach ($entry in $reverseEntries) {
    $root = $roots[[string]$entry.scope]
    $relativePath = ConvertTo-OmpSafeRelativePath ([string]$entry.relativePath)
    $target = Resolve-OmpChildPath $root $relativePath
    $backupRoot = Join-Path (
        Join-Path $root '.openmp-plus-update') (Join-Path $releaseToken 'backup')
    $backup = Resolve-OmpChildPath $backupRoot $relativePath

    if (Test-Path -LiteralPath $target -PathType Leaf) {
        Remove-Item -LiteralPath $target -Force
    }
    if ([bool]$entry.hadOriginal) {
        [System.IO.Directory]::CreateDirectory((Split-Path -Parent $target)) | Out-Null
        Move-Item -LiteralPath $backup -Destination $target
    }
}

$journal.status = 'restored'
Write-OmpUtf8NoBom -Path $TransactionPath -Value (
    $journal | ConvertTo-Json -Depth 6)

[PSCustomObject]@{
    Restored = $true
    ReleaseId = $journal.releaseId
    Version = $journal.version
    RestoredFiles = $entries.Count
}
