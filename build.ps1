$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'tools\python\python.exe') (Join-Path $PSScriptRoot 'scripts\build.py')
if ($LASTEXITCODE -ne 0) { throw 'Сборка MagnusOS завершилась ошибкой' }

