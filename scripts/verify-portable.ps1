param(
    [string] $Path = "$PSScriptRoot\..\dist\AudioDeviceSwitcher.exe"
)

$ErrorActionPreference = 'Stop'
$exe = Get-Item -LiteralPath $Path
$previousLocale = $env:LC_ALL
try {
    # Match GNU binutils output even when the host uses a translated locale.
    $env:LC_ALL = 'C'
    $headers = objdump.exe -p $exe.FullName
} finally {
    $env:LC_ALL = $previousLocale
}
if ($LASTEXITCODE -ne 0 -or !($headers -match 'file format pei-x86-64$') -or
    !($headers -match '^Subsystem\s+0*2\s')) {
    throw 'Expected an x64 Windows GUI executable.'
}

# Only inbox Windows DLLs and UCRT API sets may be dynamically linked.
$systemDlls = @(
    'advapi32.dll', 'comctl32.dll', 'd2d1.dll', 'dwrite.dll', 'dwmapi.dll', 'gdi32.dll', 'gdiplus.dll',
    'kernel32.dll', 'msvcrt.dll', 'ole32.dll', 'oleaut32.dll', 'propsys.dll',
    'shcore.dll', 'shell32.dll', 'ucrtbase.dll', 'user32.dll', 'uxtheme.dll'
)
$imports = foreach ($line in $headers) {
    if ($line -match '^\s*DLL Name:\s+(\S+)') { $Matches[1] }
}
if (!$imports) { throw 'Could not read the PE import table.' }
foreach ($dll in $imports) {
    if ($dll -notin $systemDlls -and $dll -notmatch '^api-ms-win-crt-[a-z0-9-]+\.dll$') {
        throw "Unexpected DLL dependency: $dll"
    }
}
Write-Host "Verified x64 GUI imports: $($imports -join ', ')"

# Prevent DLLs in the build directory or toolchain PATH from masking packaging bugs.
$dir = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) "ADS test $([guid]::NewGuid())")
$copy = Join-Path $dir.FullName $exe.Name
$process = New-Object System.Diagnostics.Process
try {
    Copy-Item -LiteralPath $exe.FullName -Destination $copy
    $process.StartInfo.FileName = $copy
    $process.StartInfo.Arguments = '--self-test'
    $process.StartInfo.WorkingDirectory = $dir.FullName
    $process.StartInfo.UseShellExecute = $false
    $process.StartInfo.WindowStyle = 'Hidden'
    $process.StartInfo.EnvironmentVariables['PATH'] = "$env:SystemRoot\System32;$env:SystemRoot"
    if (!$process.Start()) { throw 'Could not launch the isolated executable.' }
    if (!$process.WaitForExit(15000)) {
        $process.Kill()
        $process.WaitForExit()
        throw 'Isolated self-test timed out.'
    }
    if ($process.ExitCode -ne 0) { throw "Isolated self-test failed with exit code $($process.ExitCode)." }
    Write-Host "Verified $($exe.Name) $($exe.VersionInfo.FileVersion) ($($exe.Length) bytes)"
} finally {
    $process.Dispose()
    [IO.File]::Delete($copy)
    [IO.Directory]::Delete($dir.FullName)
}
