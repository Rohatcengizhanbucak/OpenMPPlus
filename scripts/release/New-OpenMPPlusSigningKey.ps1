[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$PrivateKeyPath,
    [Parameter(Mandatory = $true)][string]$PublicKeyPath,
    [ValidateRange(3072, 4096)][int]$KeySize = 3072
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'OpenMPPlus.Release.psm1') -Force

if ((Test-Path -LiteralPath $PrivateKeyPath) -or
    (Test-Path -LiteralPath $PublicKeyPath)) {
    throw 'Refusing to overwrite an existing signing key.'
}

$rsa = New-Object System.Security.Cryptography.RSACryptoServiceProvider($KeySize)
try {
    $rsa.PersistKeyInCsp = $false
    $privateXml = ConvertTo-OmpRsaXml -Parameters $rsa.ExportParameters($true) -IncludePrivate
    $publicXml = ConvertTo-OmpRsaXml -Parameters $rsa.ExportParameters($false)
    Write-OmpUtf8NoBom -Path $PrivateKeyPath -Value $privateXml
    Write-OmpUtf8NoBom -Path $PublicKeyPath -Value $publicXml
    $identity = [System.Security.Principal.WindowsIdentity]::GetCurrent().Name
    $privateAcl = New-Object System.Security.AccessControl.FileSecurity
    $privateAcl.SetAccessRuleProtection($true, $false)
    $privateRule = New-Object System.Security.AccessControl.FileSystemAccessRule(
        $identity,
        [System.Security.AccessControl.FileSystemRights]::FullControl,
        [System.Security.AccessControl.AccessControlType]::Allow)
    [void]$privateAcl.AddAccessRule($privateRule)
    $privateKeyFullPath = [System.IO.Path]::GetFullPath($PrivateKeyPath)
    $fileSystemAclExtensions = 'System.IO.FileSystemAclExtensions' -as [type]
    if ($null -eq $fileSystemAclExtensions) {
        [System.IO.File]::SetAccessControl($privateKeyFullPath, $privateAcl)
    }
    else {
        $privateKeyFile = [System.IO.FileInfo]::new($privateKeyFullPath)
        $setAccessControl = $fileSystemAclExtensions.GetMethod(
            'SetAccessControl',
            [type[]]@(
                [System.IO.FileInfo],
                [System.Security.AccessControl.FileSecurity]
            ))
        if ($null -eq $setAccessControl) {
            throw 'The current PowerShell host cannot secure the private key ACL.'
        }
        [void]$setAccessControl.Invoke($null, @($privateKeyFile, $privateAcl))
    }
}
finally {
    $rsa.Dispose()
}

$fingerprint = Get-OmpPublicKeyFingerprint $PublicKeyPath
[PSCustomObject]@{
    PrivateKeyPath = [System.IO.Path]::GetFullPath($PrivateKeyPath)
    PublicKeyPath = [System.IO.Path]::GetFullPath($PublicKeyPath)
    PublicKeySha256 = $fingerprint
}
