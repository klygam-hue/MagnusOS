param([ValidateSet("all","rv32","rv64","armv7","arm64","x86_64")][string]$Target = "all")
$ErrorActionPreference = 'Stop'
if ($Target -in @("all","x86_64")) {
    & (Join-Path $PSScriptRoot 'build.ps1')
}
if ($Target -in @("all","arm64")) { & (Join-Path $PSScriptRoot 'build-arm64.ps1') }
if ($Target -notin @("arm64","x86_64")) {
    & (Join-Path $PSScriptRoot 'tools\python\python.exe') (Join-Path $PSScriptRoot 'scripts\build_serial.py') $Target
    if ($LASTEXITCODE -ne 0) { throw 'MagnusOS build failed. Run .\setup.ps1 -AllArch first.' }
}
