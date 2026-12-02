param(
    [Parameter(Mandatory = $true)] [string] $Executable
)

$ErrorActionPreference = 'Stop'
$binary = Get-Item -LiteralPath $Executable
if ($binary.PSIsContainer -or $binary.Name -notin 'SecureNote.exe', 'SecureNote-Dashboard.exe') {
    throw 'Select a SecureNote Release executable.'
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if ($LASTEXITCODE -ne 0 -or !$vs) { throw 'MSVC Build Tools are required for dumpbin.' }
$versionFile = Join-Path $vs 'VC\Auxiliary\Build\Microsoft.VCToolsVersion.default.txt'
$version = (Get-Content -LiteralPath $versionFile -Raw).Trim()
$dumpbin = Join-Path $vs "VC\Tools\MSVC\$version\bin\Hostx64\x64\dumpbin.exe"
$logs = 'D:\SecureNote-Build\logs'
$env:TEMP = 'D:\SecureNote-Build\temp'
$env:TMP = $env:TEMP
$headers = & $dumpbin /HEADERS $binary.FullName
if ($LASTEXITCODE -ne 0 -or ($headers -join ' ') -notmatch '8664 machine \(x64\)') {
    throw 'The executable is not an x64 PE or dumpbin failed.'
}
$raw = & $dumpbin /DEPENDENTS $binary.FullName
if ($LASTEXITCODE -ne 0) { throw 'PE dependency inspection failed.' }
$raw | Set-Content -LiteralPath (Join-Path $logs ($binary.BaseName + '-pe-imports.log')) -Encoding UTF8
$imports = @($raw | ForEach-Object {
    if ($_ -match '^\s+([a-z0-9_.-]+\.dll)\s*$') { $Matches[1] }
} | Sort-Object -Unique)
if ($imports.Count -eq 0) { throw 'No imports recognized in dumpbin output.' }
foreach ($library in $imports) {
    if ($library -match '^(api-ms-win-|ext-ms-win-)') { continue }
    if ($library -match '^(Qt|libcrypto|libssl|vcruntime|msvcp|sodium|drogon|trantor|sqlite3)' -or
        !(Test-Path -LiteralPath (Join-Path "$env:SystemRoot\System32" $library) -PathType Leaf)) {
        throw "Unexpected non-system runtime import: $library"
    }
}
'PASS: x64 PE, {0} Windows system imports, file version {1}' -f $imports.Count, $binary.VersionInfo.FileVersion
