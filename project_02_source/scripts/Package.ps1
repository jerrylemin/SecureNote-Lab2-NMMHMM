param(
    [Parameter(Mandatory = $true)] [string] $Workspace,
    [Parameter(Mandatory = $true)] [ValidatePattern('^\d{8}(-\d{8}){1,3}$')] [string] $SubmissionName
)

$ErrorActionPreference = 'Stop'
$workspaceRoot = (Resolve-Path -LiteralPath $Workspace).Path
$buildRoot = 'D:\SecureNote-Build'
$output = Join-Path $buildRoot output
$temp = Join-Path $buildRoot temp
$env:TEMP = $temp
$env:TMP = $temp
$report = Join-Path $output 'project_02_report\SecureNote_Report.pdf'
$binary = Join-Path $workspaceRoot 'SecureNote.exe'
$dashboard = Join-Path $workspaceRoot 'SecureNote-Dashboard.exe'
if (!(Test-Path -LiteralPath $dashboard -PathType Leaf)) { throw 'Dashboard executable is missing.' }
if (!(Test-Path -LiteralPath $binary -PathType Leaf)) { throw 'Release executable is missing.' }
if (!(Test-Path -LiteralPath $report -PathType Leaf)) { throw 'Submission report is missing.' }

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = Join-Path $output ($SubmissionName + '.zip')
$draft = Join-Path $temp ([guid]::NewGuid().ToString() + '.zip')
$zip = [System.IO.Compression.ZipFile]::Open($draft, 'Create')
try {
    foreach ($app in $binary, $dashboard) {
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $app, ('bin/' + [IO.Path]::GetFileName($app))) | Out-Null
    }
    foreach ($folder in 'project_02_source', 'project_02_test') {
        $source = Join-Path $workspaceRoot $folder
        $files = Get-ChildItem -LiteralPath $source -Recurse -File |
            Where-Object { $_.Extension -in '.cpp', '.hpp', '.json', '.ps1', '.iss', '.rc' -or $_.Name -eq 'CMakeLists.txt' }
        foreach ($file in $files) {
            $relative = $file.FullName.Substring($workspaceRoot.Length + 1).Replace('\','/')
            if ($relative -match '(^|/)(\.git|build|vcpkg_installed)(/|$)' -or $relative -match '(^|/)CMakeUserPresets\.json$') { continue }
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file.FullName, $relative) | Out-Null
        }
    }
    foreach ($name in 'build.bat', 'run-app.bat', 'README.md', 'CODE_GUIDE.md', 'LICENSE') {
        $source = Join-Path $workspaceRoot $name
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $source, "project_02_source/$name") | Out-Null
    }
    foreach ($file in Get-ChildItem -LiteralPath (Join-Path $workspaceRoot 'docs') -Filter '*.md' -File) {
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $zip, $file.FullName, "project_02_source/docs/$($file.Name)") | Out-Null
    }
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
        $zip, (Join-Path $workspaceRoot 'test.bat'), 'project_02_test/test.bat') | Out-Null
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
        $zip, $report, 'project_02_report/SecureNote_Report.pdf') | Out-Null
} finally {
    $zip.Dispose()
}

$verify = [System.IO.Compression.ZipFile]::OpenRead($draft)
try {
    foreach ($required in 'project_02_source/CMakeLists.txt', 'project_02_test/test.bat',
                          'project_02_report/SecureNote_Report.pdf', 'bin/SecureNote.exe', 'bin/SecureNote-Dashboard.exe') {
        if ($null -eq $verify.GetEntry($required)) { throw "ZIP entry missing: $required" }
    }
} finally {
    $verify.Dispose()
}
Move-Item -LiteralPath $draft -Destination $archive -Force
Copy-Item -LiteralPath $binary, $dashboard -Destination $output -Force
function Write-Checksum([string] $Path) {
    $hash = [Security.Cryptography.SHA256]::Create()
    $file = [IO.File]::OpenRead($Path)
    try {
        $digest = [BitConverter]::ToString($hash.ComputeHash($file)).Replace('-', '').ToLowerInvariant()
        '{0}  {1}' -f $digest, [IO.Path]::GetFileName($Path)
    } finally {
        $file.Dispose()
        $hash.Dispose()
    }
}
$checksums = Join-Path $output 'SHA256SUMS.txt'
@(Write-Checksum (Join-Path $output 'SecureNote.exe'); Write-Checksum (Join-Path $output 'SecureNote-Dashboard.exe'); Write-Checksum $archive) |
    Set-Content -LiteralPath $checksums -Encoding ASCII
$localCompiler = Join-Path $buildRoot 'dependencies\InnoSetup\ISCC.exe'
$compilerPath = if (Test-Path -LiteralPath $localCompiler -PathType Leaf) {
    $localCompiler
} else {
    (Get-Command ISCC.exe -ErrorAction SilentlyContinue).Source
}
if ($compilerPath) {
    & $compilerPath (Join-Path $workspaceRoot 'project_02_source\scripts\SecureNote.iss')
    if ($LASTEXITCODE -ne 0) { throw 'Installer compilation failed.' }
    Write-Checksum (Join-Path $output 'SecureNote-Setup.exe') | Add-Content -LiteralPath $checksums -Encoding ASCII
}
Write-Output $archive
