Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Write-OmpUtf8NoBom {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Value
    )

    $parent = Split-Path -Parent $Path
    if ($parent) {
        [System.IO.Directory]::CreateDirectory($parent) | Out-Null
    }
    $encoding = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($Path, $Value, $encoding)
}

function Get-OmpSha256Hex {
    param([Parameter(Mandatory = $true)][string]$Path)

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Hash input does not exist: $Path"
    }

    $stream = [System.IO.File]::OpenRead([System.IO.Path]::GetFullPath($Path))
    try {
        $sha = [System.Security.Cryptography.SHA256]::Create()
        try {
            return ([BitConverter]::ToString($sha.ComputeHash($stream))).
                Replace('-', '').ToLowerInvariant()
        }
        finally {
            $sha.Dispose()
        }
    }
    finally {
        $stream.Dispose()
    }
}

function ConvertTo-OmpSafeRelativePath {
    param([Parameter(Mandatory = $true)][string]$Path)

    $normalized = $Path.Replace('\', '/').Trim()
    if ([string]::IsNullOrWhiteSpace($normalized) -or
        [System.IO.Path]::IsPathRooted($normalized)) {
        throw "Release path must be relative: $Path"
    }

    $segments = $normalized.Split('/')
    if ($segments.Count -eq 0) {
        throw "Release path is empty."
    }
    foreach ($segment in $segments) {
        if ([string]::IsNullOrWhiteSpace($segment) -or
            $segment -eq '.' -or $segment -eq '..') {
            throw "Release path contains an unsafe segment: $Path"
        }
    }
    return [string]::Join('/', $segments)
}

function Resolve-OmpChildPath {
    param(
        [Parameter(Mandatory = $true)][string]$Root,
        [Parameter(Mandatory = $true)][string]$RelativePath
    )

    $safe = ConvertTo-OmpSafeRelativePath $RelativePath
    $rootFull = [System.IO.Path]::GetFullPath($Root)
    $rootPrefix = $rootFull.TrimEnd('\', '/') + [System.IO.Path]::DirectorySeparatorChar
    $candidate = [System.IO.Path]::GetFullPath(
        (Join-Path $rootFull $safe.Replace('/', [System.IO.Path]::DirectorySeparatorChar)))
    if (-not $candidate.StartsWith(
        $rootPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Release path escapes its root: $RelativePath"
    }
    return $candidate
}

function Assert-OmpRegularFile {
    param([Parameter(Mandatory = $true)][string]$Path)

    $item = Get-Item -LiteralPath $Path -Force
    if (-not $item.PSIsContainer -and
        (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0)) {
        return
    }
    throw "Release input must be a regular file: $Path"
}

function ConvertTo-OmpRsaXml {
    param(
        [Parameter(Mandatory = $true)]
        [System.Security.Cryptography.RSAParameters]$Parameters,
        [switch]$IncludePrivate
    )

    $fields = @('Modulus', 'Exponent')
    if ($IncludePrivate) {
        $fields += @('P', 'Q', 'DP', 'DQ', 'InverseQ', 'D')
    }

    $builder = New-Object System.Text.StringBuilder
    [void]$builder.Append('<RSAKeyValue>')
    foreach ($field in $fields) {
        $bytes = $Parameters.$field
        if ($null -eq $bytes -or $bytes.Length -eq 0) {
            throw "RSA key is missing field $field."
        }
        [void]$builder.Append('<').Append($field).Append('>')
        [void]$builder.Append([Convert]::ToBase64String($bytes))
        [void]$builder.Append('</').Append($field).Append('>')
    }
    [void]$builder.Append('</RSAKeyValue>')
    return $builder.ToString()
}

function Import-OmpRsaKey {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [switch]$RequirePrivate
    )

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "RSA key does not exist: $Path"
    }
    [xml]$xml = [System.IO.File]::ReadAllText($Path)
    if ($null -eq $xml.RSAKeyValue) {
        throw "RSA key has an invalid root element: $Path"
    }

    $parameters = New-Object System.Security.Cryptography.RSAParameters
    foreach ($field in @('Modulus', 'Exponent')) {
        $node = $xml.RSAKeyValue.SelectSingleNode($field)
        $value = if ($null -eq $node) { $null } else { $node.InnerText }
        if ([string]::IsNullOrWhiteSpace($value)) {
            throw "RSA key is missing field $field."
        }
        $parameters.$field = [Convert]::FromBase64String($value)
    }

    $privateFields = @('P', 'Q', 'DP', 'DQ', 'InverseQ', 'D')
    foreach ($field in $privateFields) {
        $node = $xml.RSAKeyValue.SelectSingleNode($field)
        $value = if ($null -eq $node) { $null } else { $node.InnerText }
        if (-not [string]::IsNullOrWhiteSpace($value)) {
            $parameters.$field = [Convert]::FromBase64String($value)
        }
    }
    if ($RequirePrivate -and ($null -eq $parameters.D -or $parameters.D.Length -eq 0)) {
        throw "RSA private key material is required: $Path"
    }

    $rsa = [System.Security.Cryptography.RSA]::Create()
    $rsa.ImportParameters($parameters)
    return $rsa
}

function Get-OmpPublicKeyFingerprint {
    param([Parameter(Mandatory = $true)][string]$PublicKeyPath)

    $rsa = Import-OmpRsaKey $PublicKeyPath
    try {
        $publicXml = ConvertTo-OmpRsaXml -Parameters $rsa.ExportParameters($false)
        $encoding = New-Object System.Text.UTF8Encoding($false)
        $bytes = $encoding.GetBytes($publicXml)
        $sha = [System.Security.Cryptography.SHA256]::Create()
        try {
            return ([BitConverter]::ToString($sha.ComputeHash($bytes))).
                Replace('-', '').ToLowerInvariant()
        }
        finally {
            $sha.Dispose()
        }
    }
    finally {
        $rsa.Dispose()
    }
}

function Test-OmpReleasePackage {
    param(
        [Parameter(Mandatory = $true)][string]$ReleaseRoot,
        [Parameter(Mandatory = $true)][string]$TrustedPublicKeyPath,
        [ValidateSet('stable', 'canary')][string]$ExpectedChannel
    )

    $manifestPath = Join-Path $ReleaseRoot 'release-manifest.json'
    $signaturePath = Join-Path $ReleaseRoot 'release-manifest.sig'
    if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf) -or
        -not (Test-Path -LiteralPath $signaturePath -PathType Leaf)) {
        throw "Release manifest or detached signature is missing."
    }

    $manifestBytes = [System.IO.File]::ReadAllBytes($manifestPath)
    $signatureText = [System.IO.File]::ReadAllText($signaturePath).Trim()
    try {
        $signature = [Convert]::FromBase64String($signatureText)
    }
    catch {
        throw "Release signature is not valid Base64."
    }

    $rsa = Import-OmpRsaKey $TrustedPublicKeyPath
    try {
        if ($rsa.KeySize -lt 3072) {
            throw 'Trusted release key must be at least RSA-3072.'
        }
        $validSignature = $rsa.VerifyData(
            $manifestBytes,
            $signature,
            [System.Security.Cryptography.HashAlgorithmName]::SHA256,
            [System.Security.Cryptography.RSASignaturePadding]::Pkcs1)
    }
    finally {
        $rsa.Dispose()
    }
    if (-not $validSignature) {
        throw "Release manifest signature is invalid."
    }

    $manifest = [System.Text.Encoding]::UTF8.GetString($manifestBytes) | ConvertFrom-Json
    if ($manifest.schemaVersion -ne 1 -or
        [string]::IsNullOrWhiteSpace($manifest.releaseId) -or
        [string]::IsNullOrWhiteSpace($manifest.version) -or
        $manifest.protocolVersion -lt 1 -or
        $manifest.signingAlgorithm -ne 'RSA-SHA256-PKCS1') {
        throw "Release manifest schema is invalid."
    }
    if ($manifest.channel -notin @('stable', 'canary')) {
        throw "Release manifest channel is invalid."
    }
    if ($PSBoundParameters.ContainsKey('ExpectedChannel') -and
        $manifest.channel -ne $ExpectedChannel) {
        throw "Expected channel '$ExpectedChannel', received '$($manifest.channel)'."
    }

    $trustedFingerprint = Get-OmpPublicKeyFingerprint $TrustedPublicKeyPath
    if ($manifest.signingKeySha256 -ne $trustedFingerprint) {
        throw "Manifest signing-key fingerprint does not match the trusted key."
    }
    if ($manifest.compatibility.protocolVersion -ne $manifest.protocolVersion -or
        $manifest.compatibility.clientVersion -ne $manifest.version -or
        $manifest.compatibility.componentVersion -ne $manifest.version) {
        throw "Client/component compatibility contract is inconsistent."
    }

    $seen = @{}
    $payloadRoot = Join-Path $ReleaseRoot 'payload'
    foreach ($artifact in @($manifest.artifacts)) {
        if ($artifact.scope -notin @('client', 'server')) {
            throw "Artifact scope is invalid: $($artifact.scope)"
        }
        $relativePath = ConvertTo-OmpSafeRelativePath ([string]$artifact.relativePath)
        $key = "$($artifact.scope)/$relativePath".ToLowerInvariant()
        if ($seen.ContainsKey($key)) {
            throw "Duplicate artifact path: $key"
        }
        $seen[$key] = $true

        $scopeRoot = Join-Path $payloadRoot $artifact.scope
        $artifactPath = Resolve-OmpChildPath $scopeRoot $relativePath
        Assert-OmpRegularFile $artifactPath
        $item = Get-Item -LiteralPath $artifactPath
        if ([int64]$artifact.size -ne [int64]$item.Length) {
            throw "Artifact size mismatch: $key"
        }
        $actualHash = Get-OmpSha256Hex $artifactPath
        if ($actualHash -ne ([string]$artifact.sha256).ToLowerInvariant()) {
            throw "Artifact hash mismatch: $key"
        }
    }
    if ($seen.Count -eq 0) {
        throw "Release manifest contains no artifacts."
    }

    $payloadItems = @(Get-ChildItem -LiteralPath $payloadRoot -Recurse -Force)
    if (@($payloadItems | Where-Object {
        ($_.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0
    }).Count -ne 0) {
        throw 'Release payload contains a reparse point.'
    }
    $payloadFiles = @($payloadItems | Where-Object { -not $_.PSIsContainer })
    if ($payloadFiles.Count -ne $seen.Count) {
        throw "Release payload contains unmanifested or missing files."
    }
    return $manifest
}

Export-ModuleMember -Function @(
    'Assert-OmpRegularFile',
    'ConvertTo-OmpRsaXml',
    'ConvertTo-OmpSafeRelativePath',
    'Get-OmpPublicKeyFingerprint',
    'Get-OmpSha256Hex',
    'Import-OmpRsaKey',
    'Resolve-OmpChildPath',
    'Test-OmpReleasePackage',
    'Write-OmpUtf8NoBom'
)
