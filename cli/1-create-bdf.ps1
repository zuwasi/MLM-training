# ============================================================================
# 1-create-bdf.ps1 - create a C/C++test build data file (.bdf) from the
# command line, without any GUI.
#
# Runs the normal make build under Parasoft's cpptesttrace utility, which
# records every compiler invocation (source files, include paths, options)
# into one .bdf file. No license is needed for this step.
#
# Usage (from anywhere - paths are resolved relative to this script):
#   powershell -ExecutionPolicy Bypass -File cli\1-create-bdf.ps1
#   powershell -ExecutionPolicy Bypass -File cli\1-create-bdf.ps1 -CppTestHome "D:\tools\cpptest"
#
# Trainee checklist:
#   1. If your C/C++test is not in C:\parasoft\CPP_STD\cpptest, pass -CppTestHome.
#   2. If you have no 'make' on PATH but 'mingw32-make', pass -MakeCmd mingw32-make.
# ============================================================================

param(
    # C/C++test Standard installation folder (contains bin\cpptesttrace.exe)
    [string]$CppTestHome = "C:\parasoft\CPP_STD\cpptest",

    # Project to trace. Default: the buggy training version, ..\training
    [string]$ProjectDir = "",

    # Build command: "make" or "mingw32-make"
    [string]$MakeCmd = "",

    # Output .bdf file name (written into the project directory)
    [string]$Bdf = "em-cli.bdf"
)

$ErrorActionPreference = "Stop"

# --- resolve paths -----------------------------------------------------------
if (-not $ProjectDir) { $ProjectDir = Join-Path $PSScriptRoot "..\training" }
$ProjectDir = (Resolve-Path $ProjectDir).Path

$trace = Join-Path $CppTestHome "bin\cpptesttrace.exe"
if (-not (Test-Path $trace)) {
    throw "cpptesttrace.exe not found at '$trace'. Pass your install folder: -CppTestHome 'C:\path\to\cpptest'"
}

# --- pick the build command, mirroring training\build.bat --------------------
if (-not $MakeCmd) {
    if (Get-Command make -ErrorAction SilentlyContinue) { $MakeCmd = "make" }
    elseif (Get-Command mingw32-make -ErrorAction SilentlyContinue) { $MakeCmd = "mingw32-make" }
    else { throw "Neither make nor mingw32-make found on PATH. Install MinGW make or pass -MakeCmd." }
}

# --- trace the build ----------------------------------------------------------
$bdfPath = Join-Path $ProjectDir $Bdf
if (Test-Path $bdfPath) { Remove-Item $bdfPath -Force }

Write-Host "Tracing build in $ProjectDir with $trace ..."
Push-Location $ProjectDir
try {
    & $trace "--cpptesttraceOutputFile=$bdfPath" "--cpptesttraceProjectName=EM-CLI" $MakeCmd clean all
    $buildExit = $LASTEXITCODE
} finally {
    Pop-Location
}
if ($buildExit -ne 0) { throw "Build failed (exit code $buildExit) - fix the build before analyzing." }

if (-not (Test-Path $bdfPath)) { throw "Build ran but no .bdf was written - check the cpptesttrace invocation." }

# --- summary ------------------------------------------------------------------
$lineCount = (Get-Content $bdfPath | Measure-Object -Line).Lines
Write-Host ""
Write-Host "BDF created: $bdfPath ($lineCount lines)"
Write-Host "Compiler invocations captured: $((Select-String -Path $bdfPath -Pattern '^arg=g\+\+').Count) gcc/g++ commands"
Write-Host ""
Write-Host "Next step:  powershell -ExecutionPolicy Bypass -File cli\2-run-analysis.ps1"
