# Build the Doxygen HTML documentation locally.
#
#   .\Tools\build_docs.ps1                      # find doxygen.exe on PATH, %TEMP%\doxygen-1.18.0 or Program Files
#   .\Tools\build_docs.ps1 -Doxygen C:\path\to\doxygen.exe
#   .\Tools\build_docs.ps1 -Clean -Open         # clean output, rebuild and open index.html
#
# Output: build\doxygen\html\index.html (git-ignored).
param(
    [string]$Doxygen = "",
    [string]$Doxyfile = "",
    [switch]$Clean,
    [switch]$Open
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $Doxyfile) { $Doxyfile = Join-Path $root "Doxyfile" }
if (-not (Test-Path $Doxyfile)) { throw "Doxyfile not found: $Doxyfile" }

$doxyOut = Join-Path $root "build\doxygen"
$outHtml = Join-Path $doxyOut "html"
if ($Clean -and (Test-Path $doxyOut)) {
    Remove-Item $doxyOut -Recurse -Force
}
# Doxygen does not create missing parent directories (for example build/ on a
# clean checkout), so make the output directory up front.
New-Item -ItemType Directory -Path $doxyOut -Force | Out-Null

if (-not $Doxygen) {
    $cmd = Get-Command doxygen -ErrorAction SilentlyContinue
    if ($cmd) { $Doxygen = $cmd.Source }
}
if (-not $Doxygen) {
    $candidates = @(
        (Join-Path $env:TEMP "doxygen-1.18.0\doxygen.exe"),
        "C:\Program Files\doxygen\bin\doxygen.exe"
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) { $Doxygen = $candidate; break }
    }
}
if (-not $Doxygen -or -not (Test-Path $Doxygen)) {
    throw "doxygen.exe not found. Install Doxygen 1.18.0 or pass -Doxygen <path>."
}

Write-Host "Doxygen  : $(& $Doxygen --version) ($Doxygen)"
Write-Host "Doxyfile : $Doxyfile"

Push-Location $root
try {
    & $Doxygen $Doxyfile
    $code = $LASTEXITCODE
} finally {
    Pop-Location
}
if ($code -ne 0) { exit $code }

$index = Join-Path $outHtml "index.html"
if (-not (Test-Path $index)) { throw "Doxygen finished but $index is missing." }
Write-Host "HTML     : $index"

if ($Open) { Start-Process $index }
exit 0
