$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'tools\python\python.exe') (Join-Path $PSScriptRoot 'scripts\build_arm64.py')
if ($LASTEXITCODE -ne 0) { throw 'Сборка MagnusOS ARM64 завершилась ошибкой' }
