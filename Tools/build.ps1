# Build helper for the NUCLEO-H753ZI BT.656 autofocus firmware.
#
# Finds GNU make and the ARM GCC toolchain inside the installed STM32CubeIDE,
# puts the make plugin's sh.exe/busybox on PATH (required on Windows) and runs
# the project Makefile.
#
#   .\Tools\build.ps1                # incremental build
#   .\Tools\build.ps1 -Clean         # clean, then build
#   .\Tools\build.ps1 -Target size   # only run the 'size' target
#   .\Tools\build.ps1 -Jobs 4
param(
    [int]$Jobs = 8,
    [string]$Target = "all",
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$cubeIde = $env:STM32CUBEIDE_HOME

if (-not $cubeIde) {
    $candidates = @(
        Get-ChildItem "C:\ST" -Directory -Filter "STM32CubeIDE*" -ErrorAction SilentlyContinue
    )
    if ($candidates.Count -eq 0) {
        throw "STM32CubeIDE not found. Set STM32CUBEIDE_HOME to the IDE directory."
    }
    $cubeIde = ($candidates | Sort-Object Name | Select-Object -Last 1).FullName
}

$plugins = Join-Path $cubeIde "STM32CubeIDE\plugins"
if (-not (Test-Path $plugins)) {
    $plugins = Join-Path $cubeIde "plugins"
}

$makePlugin = Get-ChildItem $plugins -Directory `
    -Filter "com.st.stm32cube.ide.mcu.externaltools.make.win32_*" |
    Sort-Object Name | Select-Object -Last 1
$gccPlugin = Get-ChildItem $plugins -Directory `
    -Filter "com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.*" |
    Sort-Object Name | Select-Object -Last 1

if (-not $makePlugin -or -not $gccPlugin) {
    throw "Make or GNU ARM toolchain plugin not found under $plugins"
}

$makeBin = Join-Path $makePlugin.FullName "tools\bin"
$gccBin = Join-Path $gccPlugin.FullName "tools\bin"

if (-not (Test-Path (Join-Path $makeBin "make.exe"))) {
    throw "make.exe not found in $makeBin"
}
if (-not (Test-Path (Join-Path $gccBin "arm-none-eabi-gcc.exe"))) {
    throw "arm-none-eabi-gcc.exe not found in $gccBin"
}

# The bundled make needs its own sh.exe/mkdir.exe/rm.exe on PATH.
$env:PATH = "$makeBin;$env:PATH"
$toolchain = $gccBin -replace '\\', '/'

Write-Host "CubeIDE : $cubeIde"
Write-Host "Make    : $makeBin"
Write-Host "GCC     : $gccBin"
Write-Host ""

if ($Clean) {
    & (Join-Path $makeBin "make.exe") -C $root clean
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$makeArgs = @("-C", $root, "-j$Jobs", "TOOLCHAIN=$toolchain", $Target)
& (Join-Path $makeBin "make.exe") @makeArgs
exit $LASTEXITCODE
