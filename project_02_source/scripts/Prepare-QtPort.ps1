param(
    [Parameter(Mandatory = $true)] [string] $VcpkgRoot,
    [Parameter(Mandatory = $true)] [string] $OverlayRoot
)

$ErrorActionPreference = 'Stop'
$expected = 'd015e31e90838a4c9dfa3eed45979bc70d9357fc'
$revision = git -C $VcpkgRoot rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $revision -ne $expected) {
    throw 'The SecureNote build requires the vcpkg revision recorded in vcpkg.json.'
}
$source = Join-Path $VcpkgRoot 'ports\qtbase'
$target = Join-Path $OverlayRoot 'qtbase'
New-Item -ItemType Directory -Force -Path $target | Out-Null
Get-ChildItem -LiteralPath $source -Force | Copy-Item -Destination $target -Recurse -Force
$portfile = Join-Path $target 'portfile.cmake'
$text = [IO.File]::ReadAllText($portfile)
$marker = '                        -DFEATURE_force_debug_info:BOOL=ON'
if ($text.IndexOf($marker, [StringComparison]::Ordinal) -lt 0) {
    throw 'The pinned Qt configure arguments changed.'
}
$replacement = '                        -DFEATURE_cxx20:BOOL=ON' + [Environment]::NewLine + $marker
[IO.File]::WriteAllText($portfile, $text.Replace($marker, $replacement), [Text.UTF8Encoding]::new($false))

$downloads = $env:VCPKG_DOWNLOADS
if ([string]::IsNullOrWhiteSpace($downloads)) { exit 0 }
$portData = [IO.File]::ReadAllText((Join-Path $target 'port.data.cmake'))
$name = 'qtbase-everywhere-src-6.11.0.tar.xz'
$expectedHash = [regex]::Match($portData, '[0-9a-f]{128}').Value
if (!$expectedHash) { throw 'The pinned Qt SHA-512 is missing.' }
$archive = Join-Path $downloads $name
if (!(Test-Path -LiteralPath $archive -PathType Leaf)) {
    $candidate = Join-Path $env:TEMP "$name.$PID.download"
    $mirrors = @(
        "https://mirrors.ocf.berkeley.edu/qt/archive/qt/6.11/6.11.0/submodules/$name",
        "https://download.qt.io/archive/qt/6.11/6.11.0/submodules/$name"
    )
    foreach ($mirror in $mirrors) {
        & curl.exe --fail --silent --show-error --location --max-time 135 --output $candidate $mirror
        if ($LASTEXITCODE -ne 0) { continue }
        $digest = [Security.Cryptography.SHA512]::Create()
        $sourceStream = [IO.File]::OpenRead($candidate)
        try { $actual = [BitConverter]::ToString($digest.ComputeHash($sourceStream)).Replace('-', '') }
        finally { $sourceStream.Dispose(); $digest.Dispose() }
        if ($actual -ne $expectedHash) { throw 'Downloaded Qt source failed SHA-512 verification.' }
        Move-Item -LiteralPath $candidate -Destination $archive -ErrorAction Stop
        break
    }
    if (!(Test-Path -LiteralPath $archive -PathType Leaf)) {
        throw 'Both Qt source mirrors were unavailable.'
    }
}
