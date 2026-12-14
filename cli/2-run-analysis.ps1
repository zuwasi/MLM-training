# ============================================================================
# 2-run-analysis.ps1 - run static analysis from the command line with the
# MISRA C 2025 rule set, using the .bdf created by 1-create-bdf.ps1.
#
# Usage (from anywhere - paths are resolved relative to this script):
#   powershell -ExecutionPolicy Bypass -File cli\2-run-analysis.ps1
#   powershell -ExecutionPolicy Bypass -File cli\2-run-analysis.ps1 -Bdf em-cli.bdf -Compiler gcc_13-64
#
# Equivalent GUI flow: project settings -> test configuration "MISRA C 2025".
# Same engine, same rules - just driven from the console.
#
# Trainee checklist:
#   1. Create the .bdf first (1-create-bdf.ps1).
#   2. Edit cli\cpptest.properties: accept the EULA and fill in your license.
#   3. If your C/C++test is not in C:\parasoft\CPP_STD\cpptest, pass -CppTestHome.
#   4. If the tool asks for a compiler family, pass -Compiler (list with:
#      cpptestcli.exe -list-compilers).
# ============================================================================

param(
    # C/C++test Standard installation folder (contains cpptestcli.exe)
    [string]$CppTestHome = "C:\parasoft\CPP_STD\cpptest",

    # Build data file created by 1-create-bdf.ps1 (inside the project folder)
    [string]$Bdf = "em-cli.bdf",

    # Test configuration: any builtin:// or user:// name, or a .properties path
    [string]$Config = "builtin://MISRA C 2025",

    # Compiler family matching the compiler that built the code.
    # Default matches the training toolchain (MSYS2 g++ 16, 64-bit).
    # Run "cpptestcli.exe -list-compilers" to see valid values.
    [string]$Compiler = "gcc_16-64",

    # Properties file with EULA + license + report settings
    [string]$Settings = "$PSScriptRoot\cpptest.properties",

    # Where the HTML (and CSV) report is written
    [string]$ReportDir = "$PSScriptRoot\reports\misra-c-2025"
)

$ErrorActionPreference = "Stop"

# --- resolve paths -----------------------------------------------------------
if (-not $Bdf.Contains(":") -and -not $Bdf.StartsWith("\\")) {
    # relative: look in training\ first (the traced project), then next to the script
    $candidate = Join-Path $PSScriptRoot "..\training\$Bdf"
    if (Test-Path $candidate) { $Bdf = (Resolve-Path $candidate).Path }
    else { $Bdf = (Resolve-Path (Join-Path $PSScriptRoot $Bdf)).Path }
}
if (-not (Test-Path $Bdf)) { throw "BDF not found: '$Bdf'. Run 1-create-bdf.ps1 first." }
if (-not (Test-Path $Settings)) { throw "Properties file not found: '$Settings'." }

# Merge a machine-local license file (cli\license.local.properties, gitignored)
# into a temporary settings copy, so licenses are never committed to the repo.
$localLicense = Join-Path $PSScriptRoot "license.local.properties"
if (Test-Path $localLicense) {
    $merged = Join-Path $env:TEMP "mlm-cli-settings.properties"
    @( (Get-Content $Settings -Raw).TrimEnd(), (Get-Content $localLicense -Raw).TrimEnd() ) |
        Where-Object { $_ } | Set-Content $merged -Encoding ASCII
    $Settings = $merged
    Write-Host "Using machine-local license settings: $localLicense"
}

$cli = Join-Path $CppTestHome "cpptestcli.exe"
if (-not (Test-Path $cli)) {
    throw "cpptestcli.exe not found at '$cli'. Pass your install folder: -CppTestHome 'C:\path\to\cpptest'"
}

# --- build the command line ---------------------------------------------------
$args = @(
    "-input", $Bdf,
    "-config", $Config,
    "-localsettings", $Settings,
    "-report", $ReportDir,
    "-property", "cpptest.report.csv.file=$ReportDir\report.csv"
)
if ($Compiler) { $args += @("-compiler", $Compiler) }

Write-Host "Running: $cli"
Write-Host ($args -join " ")
Write-Host ""

& $cli @args
$exit = $LASTEXITCODE

# --- interpret the result ------------------------------------------------------
Write-Host ""
if ($exit -eq 0) {
    Write-Host "Analysis finished. Report: $ReportDir\index.html"
    if (Test-Path "$ReportDir\report.html") { Write-Host "Violations report: $ReportDir\report.html (CSV: $ReportDir\report.csv)" }
    if (Test-Path "$ReportDir\index.html") { Start-Process "$ReportDir\index.html" }
} else {
    Write-Warning "cpptestcli exited with code $exit."
    Write-Host "Most common causes on a fresh machine:"
    Write-Host "  - 'License not set'  -> create cli\license.local.properties with your license settings"
    Write-Host "     (network license server: cpptest.license.use_network=true, license.network.url,"
    Write-Host "      license.network.user, license.network.password, license.network.auth.enabled=true;"
    Write-Host "      local password key: cpptest.license.use_network=false + cpptest.license.local.password)"
    Write-Host "  - 'EULA'             -> keep parasoft.eula.accepted=true in cli\cpptest.properties"
    Write-Host "  - compiler family    -> run: $cli -list-compilers  and pass -Compiler <id>"
}
exit $exit
