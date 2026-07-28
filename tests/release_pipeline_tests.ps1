[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$SourceRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force

$releaseScripts = Join-Path $SourceRoot 'scripts\release'
Import-Module (Join-Path $releaseScripts 'OpenMPPlus.Release.psm1') -Force

function Assert-True {
    param(
        [Parameter(Mandatory = $true)][bool]$Condition,
        [Parameter(Mandatory = $true)][string]$Message
    )
    if (-not $Condition) {
        throw $Message
    }
}

function Assert-Throws {
    param(
        [Parameter(Mandatory = $true)][scriptblock]$Action,
        [Parameter(Mandatory = $true)][string]$Message
    )
    try {
        & $Action
    }
    catch {
        return
    }
    throw $Message
}

$testRoot = Join-Path ([System.IO.Path]::GetTempPath()) (
    'openmp-plus-release-tests-' + [Guid]::NewGuid().ToString('N'))
[System.IO.Directory]::CreateDirectory($testRoot) | Out-Null

try {
    $sourceClient = Join-Path $testRoot 'source\client'
    $sourceAssets = Join-Path $sourceClient 'openmp-plus'
    $sourceServer = Join-Path $testRoot 'source\server'
    [System.IO.Directory]::CreateDirectory((Join-Path $sourceAssets 'ui')) | Out-Null
    [System.IO.Directory]::CreateDirectory((Join-Path $sourceAssets 'licenses')) | Out-Null
    [System.IO.Directory]::CreateDirectory($sourceServer) | Out-Null

    $clientBinary = Join-Path $sourceClient 'openmp-plus.asi'
    $serverComponent = Join-Path $sourceServer 'openmp-plus.dll'
    $pawnArtifact = Join-Path $sourceServer 'openmp-plus-target-demo.amx'
    Write-OmpUtf8NoBom -Path $clientBinary -Value 'client-0.6.0'
    Write-OmpUtf8NoBom -Path (Join-Path $sourceAssets 'ui\foundation.rml') `
        -Value '<rml>release test</rml>'
    Write-OmpUtf8NoBom -Path (Join-Path $sourceAssets 'ui\theme.rcss') `
        -Value 'body { color: white; }'
    Write-OmpUtf8NoBom -Path (Join-Path $sourceAssets 'licenses\NOTICE.txt') `
        -Value 'release test license'
    Write-OmpUtf8NoBom -Path $serverComponent -Value 'component-0.6.0'
    Write-OmpUtf8NoBom -Path $pawnArtifact -Value 'pawn-0.6.0'

    $privateKey = Join-Path $testRoot 'keys\private.xml'
    $publicKey = Join-Path $testRoot 'keys\public.xml'
    [void](& (Join-Path $releaseScripts 'New-OpenMPPlusSigningKey.ps1') `
        -PrivateKeyPath $privateKey -PublicKeyPath $publicKey)

    $releasesRoot = Join-Path $testRoot 'releases'
    $stable = & (Join-Path $releaseScripts 'New-OpenMPPlusRelease.ps1') `
        -ClientBinaryPath $clientBinary `
        -ClientAssetRoot $sourceAssets `
        -ServerComponentPath $serverComponent `
        -PawnArtifactPath $pawnArtifact `
        -OutputRoot $releasesRoot `
        -Version '0.6.0' `
        -Channel stable `
        -PrivateKeyPath $privateKey `
        -BuildId test
    $stableRoot = [string]$stable.ReleaseRoot
    Assert-True ($stable.ArtifactCount -eq 6) 'Unexpected stable artifact count.'

    $canary = & (Join-Path $releaseScripts 'New-OpenMPPlusRelease.ps1') `
        -ClientBinaryPath $clientBinary `
        -ClientAssetRoot $sourceAssets `
        -ServerComponentPath $serverComponent `
        -PawnArtifactPath $pawnArtifact `
        -OutputRoot $releasesRoot `
        -Version '0.6.0' `
        -Channel canary `
        -PrivateKeyPath $privateKey `
        -BuildId test
    [void](& (Join-Path $releaseScripts 'Test-OpenMPPlusRelease.ps1') `
        -ReleaseRoot $canary.ReleaseRoot `
        -TrustedPublicKeyPath $publicKey `
        -ExpectedChannel canary)

    $stableOne = & (Join-Path $releaseScripts 'New-OpenMPPlusRelease.ps1') `
        -ClientBinaryPath $clientBinary `
        -ClientAssetRoot $sourceAssets `
        -ServerComponentPath $serverComponent `
        -PawnArtifactPath $pawnArtifact `
        -OutputRoot $releasesRoot `
        -Version '1.0.0' `
        -Channel stable `
        -PrivateKeyPath $privateKey `
        -BuildId test
    [void](& (Join-Path $releaseScripts 'Test-OpenMPPlusRelease.ps1') `
        -ReleaseRoot $stableOne.ReleaseRoot `
        -TrustedPublicKeyPath $publicKey `
        -ExpectedChannel stable)

    Assert-Throws -Message 'Immutable release was overwritten.' -Action {
        & (Join-Path $releaseScripts 'New-OpenMPPlusRelease.ps1') `
            -ClientBinaryPath $clientBinary `
            -ClientAssetRoot $sourceAssets `
            -ServerComponentPath $serverComponent `
            -OutputRoot $releasesRoot `
            -Version '0.6.0' `
            -Channel stable `
            -PrivateKeyPath $privateKey
    }
    Assert-Throws -Message 'Wrong channel was accepted.' -Action {
        & (Join-Path $releaseScripts 'Test-OpenMPPlusRelease.ps1') `
            -ReleaseRoot $stableRoot `
            -TrustedPublicKeyPath $publicKey `
            -ExpectedChannel canary
    }
    Assert-Throws -Message 'Root escape was accepted.' -Action {
        Resolve-OmpChildPath $testRoot '..\escape.bin'
    }

    $tamperedManifestRoot = Join-Path $testRoot 'tampered-manifest'
    Copy-Item -LiteralPath $stableRoot -Destination $tamperedManifestRoot -Recurse
    [System.IO.File]::AppendAllText(
        (Join-Path $tamperedManifestRoot 'release-manifest.json'), ' ')
    Assert-Throws -Message 'Tampered manifest signature was accepted.' -Action {
        & (Join-Path $releaseScripts 'Test-OpenMPPlusRelease.ps1') `
            -ReleaseRoot $tamperedManifestRoot `
            -TrustedPublicKeyPath $publicKey
    }

    $tamperedPayloadRoot = Join-Path $testRoot 'tampered-payload'
    Copy-Item -LiteralPath $stableRoot -Destination $tamperedPayloadRoot -Recurse
    [System.IO.File]::AppendAllText(
        (Join-Path $tamperedPayloadRoot 'payload\client\openmp-plus.asi'), 'tampered')
    Assert-Throws -Message 'Tampered payload hash was accepted.' -Action {
        & (Join-Path $releaseScripts 'Test-OpenMPPlusRelease.ps1') `
            -ReleaseRoot $tamperedPayloadRoot `
            -TrustedPublicKeyPath $publicKey
    }

    $liveClient = Join-Path $testRoot 'live\client'
    $liveServer = Join-Path $testRoot 'live\server'
    [System.IO.Directory]::CreateDirectory($liveClient) | Out-Null
    [System.IO.Directory]::CreateDirectory((Join-Path $liveServer 'components')) |
        Out-Null
    Write-OmpUtf8NoBom -Path (Join-Path $liveClient 'openmp-plus.asi') `
        -Value 'previous-client'
    Write-OmpUtf8NoBom -Path (Join-Path $liveServer 'components\openmp-plus.dll') `
        -Value 'previous-component'

    $installation = & (Join-Path $releaseScripts 'Install-OpenMPPlusRelease.ps1') `
        -ReleaseRoot $stableRoot `
        -TrustedPublicKeyPath $publicKey `
        -ClientRoot $liveClient `
        -ServerRoot $liveServer `
        -ExpectedChannel stable `
        -Confirm:$false
    Assert-True $installation.Installed 'Signed release was not installed.'
    Assert-Throws -Message 'A committed release was installed twice.' -Action {
        & (Join-Path $releaseScripts 'Install-OpenMPPlusRelease.ps1') `
            -ReleaseRoot $stableRoot `
            -TrustedPublicKeyPath $publicKey `
            -ClientRoot $liveClient `
            -ServerRoot $liveServer `
            -ExpectedChannel stable `
            -Confirm:$false
    }

    [void](& (Join-Path $releaseScripts 'Test-OpenMPPlusRelease.ps1') `
        -ReleaseRoot $stableRoot `
        -TrustedPublicKeyPath $publicKey `
        -ExpectedChannel stable `
        -ClientBinaryPath $clientBinary `
        -ClientAssetRoot $sourceAssets `
        -ServerComponentPath $serverComponent `
        -PawnArtifactPath $pawnArtifact `
        -LiveClientRoot $liveClient `
        -LiveServerRoot $liveServer)

    $restored = & (Join-Path $releaseScripts 'Restore-OpenMPPlusRelease.ps1') `
        -TransactionPath $installation.TransactionPath `
        -ClientRoot $liveClient `
        -ServerRoot $liveServer `
        -Confirm:$false
    Assert-True $restored.Restored 'Committed release did not roll back.'
    Assert-True (
        [System.IO.File]::ReadAllText((Join-Path $liveClient 'openmp-plus.asi')) -eq
        'previous-client') 'Client rollback content is incorrect.'
    Assert-True (
        [System.IO.File]::ReadAllText(
            (Join-Path $liveServer 'components\openmp-plus.dll')) -eq
        'previous-component') 'Server rollback content is incorrect.'
    Assert-True (-not (Test-Path -LiteralPath (
        Join-Path $liveServer 'filterscripts\openmp-plus-target-demo.amx'))) `
        'Rollback left a newly introduced Pawn artifact behind.'

    Assert-Throws -Message 'Injected install failure was not reported.' -Action {
        & (Join-Path $releaseScripts 'Install-OpenMPPlusRelease.ps1') `
            -ReleaseRoot $stableRoot `
            -TrustedPublicKeyPath $publicKey `
            -ClientRoot $liveClient `
            -ServerRoot $liveServer `
            -ExpectedChannel stable `
            -TestFailAfterApplyCount 2 `
            -Confirm:$false
    }
    Assert-True (
        [System.IO.File]::ReadAllText((Join-Path $liveClient 'openmp-plus.asi')) -eq
        'previous-client') 'Automatic failure rollback did not restore the client.'
    $serverAfterFailure = [System.IO.File]::ReadAllText(
        (Join-Path $liveServer 'components\openmp-plus.dll'))
    Assert-True ($serverAfterFailure -eq 'previous-component') (
        "Automatic failure rollback did not restore the server; actual='$serverAfterFailure'.")
}
finally {
    if (Test-Path -LiteralPath $testRoot) {
        Remove-Item -LiteralPath $testRoot -Recurse -Force
    }
}

Write-Output 'OpenMP+ release pipeline tests passed.'
