<#
.SYNOPSIS
Build and package a Windows x64 release of the NUCLEO-H753ZI BT.656 GUI.

.DESCRIPTION
Creates an isolated build virtual environment under build\release\venv,
runs the host-tool test suite, builds a one-file windowed executable with
PyInstaller, runs a smoke test against the frozen executable, and writes a
versioned folder + zip under Releases\.

.PARAMETER Version
Release version. Defaults to APP_VERSION from Tools\af_gui.py; if supplied it
must match APP_VERSION.

.PARAMETER Python
Base Python used to create the build virtual environment. Defaults to
AF_RELEASE_PYTHON, then "python" on PATH. Use a Python that includes tkinter.

.PARAMETER RecreateVenv
Delete and recreate build\release\venv (use after changing the base Python).
#>
[CmdletBinding()]
param(
    [string]$Version = "",
    [string]$Python = "",
    [switch]$RecreateVenv
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $Root

$AppName = "NUCLEO-H753ZI BT.656 Autofocus Console"
$ExeName = "NucleoH753_AF_GUI"

function Write-Utf8NoBom {
    param([string]$Path, [string]$Text)
    $encoding = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($Path, $Text, $encoding)
}

function Get-Sha256Lower {
    param([string]$Path)
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

$ToolsDir = Join-Path $Root "Tools"
$GuiScript = Join-Path $ToolsDir "af_gui.py"
$IconFile = Join-Path $ToolsDir "af_gui.ico"
$VersionFile = Join-Path $ToolsDir "af_gui_version_info.txt"
$Requirements = Join-Path $ToolsDir "requirements_gui_release.txt"
$ReleaseNotes = Join-Path $Root "Docs\RELEASE_NOTES.md"

foreach ($required in @($GuiScript, $IconFile, $VersionFile, $Requirements, $ReleaseNotes)) {
    if (-not (Test-Path -LiteralPath $required)) {
        throw "Required release input not found: $required"
    }
}

$guiText = [System.IO.File]::ReadAllText($GuiScript)
if ($guiText -notmatch 'APP_VERSION\s*=\s*"([^"]+)"') {
    throw "Could not read APP_VERSION from Tools\af_gui.py"
}
$declaredVersion = $Matches[1]
if (-not $Version) { $Version = $declaredVersion }
if ($Version -ne $declaredVersion) {
    throw "Version $Version does not match APP_VERSION=$declaredVersion in Tools\af_gui.py"
}
$versionFileText = [System.IO.File]::ReadAllText($VersionFile)
if ($versionFileText -notmatch ("ProductVersion',\s*'" + [regex]::Escape($Version) + "'")) {
    throw "Tools\af_gui_version_info.txt does not declare ProductVersion $Version"
}

if (-not $Python) {
    if ($env:AF_RELEASE_PYTHON) {
        $Python = $env:AF_RELEASE_PYTHON
    } else {
        $pythonCmd = Get-Command python -ErrorAction SilentlyContinue
        if (-not $pythonCmd) {
            throw "Python not found. Pass -Python <path-to-python.exe> or set AF_RELEASE_PYTHON."
        }
        $Python = $pythonCmd.Source
    }
} elseif (-not (Test-Path -LiteralPath $Python)) {
    $pythonCmd = Get-Command $Python -ErrorAction SilentlyContinue
    if (-not $pythonCmd) { throw "Python executable not found: $Python" }
    $Python = $pythonCmd.Source
}

$ReleaseRoot = Join-Path $Root "Releases"
$BuildRoot = Join-Path $Root "build\release"
$VenvDir = Join-Path $BuildRoot "venv"
$VenvPy = Join-Path $VenvDir "Scripts\python.exe"
$PyDist = Join-Path $BuildRoot "dist"
$PyWork = Join-Path $BuildRoot "work"
$PySpec = Join-Path $BuildRoot "spec"
$StageRoot = Join-Path $BuildRoot "package"
$PackageName = "$ExeName-v$Version-win64"
$StageDir = Join-Path $StageRoot $PackageName
$VersionDir = Join-Path $ReleaseRoot "v$Version"
$ZipPath = Join-Path $ReleaseRoot "$PackageName.zip"

Write-Host "=== Building $AppName v$Version ==="
Write-Host "Root:   $Root"
Write-Host "Python: $Python"

New-Item -ItemType Directory -Force -Path $BuildRoot | Out-Null

if ($RecreateVenv -and (Test-Path -LiteralPath $VenvDir)) {
    Write-Host "Recreating build virtual environment..."
    Remove-Item -LiteralPath $VenvDir -Recurse -Force
}
if (-not (Test-Path -LiteralPath $VenvPy)) {
    Write-Host "Creating build virtual environment..."
    & $Python -m venv $VenvDir
    if ($LASTEXITCODE -ne 0) { throw "Failed to create build virtual environment (exit $LASTEXITCODE)" }
}

Write-Host "Installing release build dependencies..."
& $VenvPy -m pip install --disable-pip-version-check -r $Requirements
if ($LASTEXITCODE -ne 0) { throw "pip install failed (exit $LASTEXITCODE)" }

Write-Host "Compiling host tools..."
& $VenvPy -m py_compile $GuiScript (Join-Path $ToolsDir "af_capture.py") `
    (Join-Path $ToolsDir "af_plot.py") (Join-Path $ToolsDir "make_gui_icon.py") `
    (Join-Path $Root "Tests\tools\test_host_tools.py")
if ($LASTEXITCODE -ne 0) { throw "py_compile failed (exit $LASTEXITCODE)" }

Write-Host "Running host-tool test suite..."
& $VenvPy (Join-Path $Root "Tests\tools\test_host_tools.py")
if ($LASTEXITCODE -ne 0) { throw "Host-tool tests failed (exit $LASTEXITCODE)" }

foreach ($dir in @($PyDist, $PyWork, $PySpec)) {
    if (Test-Path -LiteralPath $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
}

$addDataArg = "$IconFile;."
$pyiArgs = @(
    "-m", "PyInstaller",
    "--noconfirm", "--clean", "--onefile", "--windowed",
    "--name", $ExeName,
    "--icon", $IconFile,
    "--version-file", $VersionFile,
    "--paths", $ToolsDir,
    "--add-data", $addDataArg,
    "--distpath", $PyDist,
    "--workpath", $PyWork,
    "--specpath", $PySpec,
    $GuiScript
)
Write-Host "Running PyInstaller..."
& $VenvPy @pyiArgs
if ($LASTEXITCODE -ne 0) { throw "PyInstaller failed (exit $LASTEXITCODE)" }

$ExePath = Join-Path $PyDist "$ExeName.exe"
if (-not (Test-Path -LiteralPath $ExePath)) {
    throw "PyInstaller did not produce $ExePath"
}

$exeInfo = (Get-Item -LiteralPath $ExePath).VersionInfo
Write-Host ("Executable: {0:N0} bytes, ProductVersion={1}, FileVersion={2}" -f `
    (Get-Item -LiteralPath $ExePath).Length, $exeInfo.ProductVersion, $exeInfo.FileVersion)
if (($exeInfo.ProductVersion + "") -notlike "$Version*") {
    throw "Executable ProductVersion '$($exeInfo.ProductVersion)' does not start with $Version"
}

Write-Host "Running frozen executable smoke test..."
$smoke = Start-Process -FilePath $ExePath -ArgumentList "--smoke-test" -PassThru
if (-not $smoke.WaitForExit(120000)) {
    try { $smoke.Kill() } catch {}
    throw "Frozen executable smoke test timed out"
}
if ($smoke.ExitCode -ne 0) {
    throw "Frozen executable smoke test failed (exit $($smoke.ExitCode))"
}
Write-Host "Smoke test passed."

if (Test-Path -LiteralPath $StageRoot) { Remove-Item -LiteralPath $StageRoot -Recurse -Force }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null
Copy-Item -LiteralPath $ExePath -Destination (Join-Path $StageDir "$ExeName.exe")
Copy-Item -LiteralPath $ReleaseNotes -Destination (Join-Path $StageDir "RELEASE_NOTES.md")

$readmeTemplate = @'
NUCLEO-H753ZI BT.656 Autofocus Console v{{VERSION}}
============================================================

Standalone Windows x64 desktop GUI for the NUCLEO-H753ZI BT.656 autofocus
firmware and host-tool protocol. Python is NOT required on the target PC:
Python 3.15, Tk 9.0, pyserial 3.5 and matplotlib 3.11 are bundled in the exe.

QUICK START
-----------
1. Extract the complete zip folder to a writable location (do not run the exe
   from inside the zip).
2. Connect the NUCLEO board through its USB ST-LINK port.
3. Run NucleoH753_AF_GUI.exe.
4. Pick the ST-LINK COM port (normally auto-detected). The default baud rate
   is 921600. Press "Status" or "Self-test" to verify communication.
5. No camera or motor? Open the "Autofocus Sweep" tab, select Source = sim,
   and press "Start Sweep". The full coarse/fine sweep runs synthetically.

COMMAND LINE
------------
  NucleoH753_AF_GUI.exe --port COM5
  NucleoH753_AF_GUI.exe --port COM5 --baud 921600

The product version is shown in the window title and in the Windows file
properties of the executable.

TABS
----
- Connection bar: port refresh/selection, baud rate, Status, Self-test.
- Capture: capture 1-20 fields, view FRAME rows, save frames.csv, plot.
- Autofocus Sweep: source (camera/sim), metric, scan range, steps, settle,
  averaging, retries, simulation focus/noise, live chart and points table.
  Stop aborts via "af stop". Writes points CSV and summary JSON.
- Dump / Preview: fetch a PGM luma field, show byte progress and resizable
  preview, load an existing .pgm, or export the preview as PNG. Before a dump
  the GUI turns streaming off; do not keep external serial traffic running.
  At 921600 baud a full 720x288 dump takes roughly 2.3 seconds.
- Monitor: stream FRAME telemetry every 200 ms, live chart, CSV recording,
  Stop turns streaming off.
- Plot: open frames.csv or af_points.csv, show chart, table/summary and
  parabolic peak estimate, export a PNG chart (matplotlib is bundled).
- Console: activity log, raw diagnostic command entry, save log.

NOTES
-----
- This executable is not code-signed. Windows SmartScreen may show an
  "Unknown publisher" warning; choose More info -> Run anyway if you trust
  the source. Verify SHA256SUMS.txt before running if desired.
- Default firmware autofocus settings: scan 0..1000, coarse step 100, fine
  step 20, settle 40 ms, 3 averaged fields, 2 capture retries.
- Hardware limits: camera/decoder configuration (SCCB/I2C) is outside the
  firmware scope, and the firmware motor backend is simulated. Real board,
  camera and motor operation must be validated on your hardware.
- The standalone package contains the GUI app. CLI tools and source live in
  the repository: Tools/af_capture.py, Tools/af_plot.py, Tools/af_gui.py.
  Protocol and wiring details: Docs/PROTOCOL.md and Docs/HARDWARE.md.

See RELEASE_NOTES.md for the full v{{VERSION}} notes and verification scope.
'@
$quickstart = $readmeTemplate.Replace("{{VERSION}}", $Version).Replace("`r`n", "`n")
Write-Utf8NoBom -Path (Join-Path $StageDir "README.txt") -Text $quickstart

$stageNames = @("$ExeName.exe", "README.txt", "RELEASE_NOTES.md")
$stageLines = foreach ($name in $stageNames) {
    "{0}  {1}" -f (Get-Sha256Lower (Join-Path $StageDir $name)), $name
}
Write-Utf8NoBom -Path (Join-Path $StageDir "SHA256SUMS.txt") -Text (($stageLines -join "`n") + "`n")

New-Item -ItemType Directory -Force -Path $ReleaseRoot | Out-Null
if (Test-Path -LiteralPath $VersionDir) { Remove-Item -LiteralPath $VersionDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $VersionDir | Out-Null
Copy-Item -Path (Join-Path $StageDir "*") -Destination $VersionDir -Recurse -Force

if (Test-Path -LiteralPath $ZipPath) { Remove-Item -LiteralPath $ZipPath -Force }
Compress-Archive -Path $StageDir -DestinationPath $ZipPath -CompressionLevel Optimal
if (-not (Test-Path -LiteralPath $ZipPath)) { throw "Failed to create release zip" }

$rootLines = @(
    ("{0}  {1}" -f (Get-Sha256Lower $ZipPath), (Split-Path -Leaf $ZipPath)),
    ("{0}  v{1}/{2}" -f (Get-Sha256Lower (Join-Path $VersionDir "$ExeName.exe")), $Version, "$ExeName.exe")
)
Write-Utf8NoBom -Path (Join-Path $ReleaseRoot "SHA256SUMS.txt") -Text (($rootLines -join "`n") + "`n")

$zipSize = (Get-Item -LiteralPath $ZipPath).Length
Write-Host ""
Write-Host "=== Release complete ==="
Write-Host ("Folder: {0}" -f $VersionDir)
Write-Host ("Zip:    {0} ({1:N0} bytes)" -f $ZipPath, $zipSize)
Write-Host ("SHA256: {0}" -f (Get-Sha256Lower $ZipPath))
