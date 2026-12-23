# Builds the Cubase-Sixty installer: cubase\dist\CubaseSixty-Setup-<version>.exe
#
#   powershell -ExecutionPolicy Bypass -File cubase\installer\build-installer.ps1
#   powershell -ExecutionPolicy Bypass -File cubase\installer\build-installer.ps1 -NoBuild     (use the bridge as built)
#
# Needs Inno Setup 7 or 6 (https://jrsoftware.org/isdl.php; free) and a configured bridge build (cubase\bridge\build, see
# cubase\bridge\README.md). The version comes from cubase\VERSION.

param([switch]$NoBuild)

$ErrorActionPreference = 'Stop'
$cubase = Split-Path -Parent $PSScriptRoot                     # ...\cubase
$bridge = Join-Path $cubase 'bridge'
$release = Join-Path $bridge 'build\Release'
$version = (Get-Content (Join-Path $cubase 'VERSION') -Raw).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw "cubase\VERSION should be like 0.1.0, found: '$version'" }

$iscc = @(
    (Get-Command ISCC.exe -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source),
    "$env:ProgramFiles\Inno Setup 7\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 7\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 7\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup (7 or 6) was not found. If it is installed somewhere else, add its folder to PATH. Otherwise install it from https://jrsoftware.org/isdl.php and run this again.' }

if (-not $NoBuild) {
    # A dev build started from here (dev-restart.ps1) runs these very files, and Windows will not let them be replaced:
    # it is asked to quit first, as its tray menu would (19.11.2026). An installed copy runs from elsewhere: left alone.
    $devTray = Join-Path $release 'CubaseSixty.exe'
    $running = Get-Process -Name 'CubaseSixty', 'cubase_sixty_bridge' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($release, [StringComparison]::OrdinalIgnoreCase) }
    if ($running) {
        Write-Host "Quitting the dev build that runs from $release..."
        if (Test-Path $devTray) { & $devTray --quit; Start-Sleep -Milliseconds 500 }
        Get-Process -Name 'CubaseSixty', 'cubase_sixty_bridge' -ErrorAction SilentlyContinue |
            Where-Object { $_.Path -and $_.Path.StartsWith($release, [StringComparison]::OrdinalIgnoreCase) } |
            Stop-Process -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 500
    }
    # A copy stuck while exiting (Windows MIDI Services, 23.12.2026: LNK1104 on CubaseSixty.exe) cannot be ended, and
    # its files cannot be overwritten, but they can be renamed: set aside, the build writes new ones beside them. Old
    # set-aside files are deleted when they are free (after a restart).
    foreach ($name in 'CubaseSixty', 'cubase_sixty_bridge') {
        Get-ChildItem -Path $release -Filter "$name.old*.exe" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
        $exe = Join-Path $release "$name.exe"
        if (-not (Test-Path $exe)) { continue }
        try { [IO.File]::Open($exe, 'Open', 'ReadWrite', 'None').Close() }
        catch {
            $n = 0
            do { $n++; $aside = Join-Path $release ("$name.old" + $(if ($n -gt 1) { $n } else { '' }) + '.exe') } while (Test-Path $aside)
            Rename-Item $exe (Split-Path $aside -Leaf) -ErrorAction SilentlyContinue
            Write-Host "$name.exe is still held by a copy stuck while exiting: set aside as $(Split-Path $aside -Leaf)."
        }
    }
    Write-Host "Building the bridge and the tray app (Release)..."
    & cmake --build (Join-Path $bridge 'build') --config Release
    if ($LASTEXITCODE -ne 0) { throw 'Build failed. (Is a bridge from this build folder still running? Quit Cubase-Sixty from its tray icon first.)' }
}
foreach ($f in 'CubaseSixty.exe', 'cubase_sixty_bridge.exe', 'libusb-1.0.dll', 'msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') {
    if (-not (Test-Path (Join-Path $release $f))) { throw "Missing $release\$f" }
}

$out = Join-Path $cubase 'dist'
New-Item -ItemType Directory -Force -Path $out | Out-Null
Write-Host "Making the installer, version $version..."
& $iscc "/DAppVersion=$version" "/DBuildDir=$release" "/DOutDir=$out" (Join-Path $PSScriptRoot 'CubaseSixty.iss')
if ($LASTEXITCODE -ne 0) { throw 'Inno Setup failed.' }
Write-Host ""
Write-Host "Done: $out\CubaseSixty-Setup-$version.exe"
