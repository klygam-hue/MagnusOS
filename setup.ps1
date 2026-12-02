# Локальная подготовка инструментов. Системные PATH и реестр не изменяются.
param([switch]$Arm64)
$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
$pythonExe = Join-Path $projectRoot 'tools\python\python.exe'
if (-not (Test-Path -LiteralPath $pythonExe)) {
    New-Item -ItemType Directory -Force -Path (Join-Path $projectRoot 'tools') | Out-Null
    $archive = Join-Path $projectRoot 'tools\python.zip'
    Invoke-WebRequest 'https://www.python.org/ftp/python/3.13.9/python-3.13.9-embed-amd64.zip' -OutFile $archive
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne '91D828C2DA3A029B41699E918674A0CB379C02CF20DAB9C501306885F837402A') {
        throw 'Контрольная сумма Python не совпала'
    }
    Expand-Archive -LiteralPath $archive -DestinationPath (Join-Path $projectRoot 'tools\python') -Force
}
$setupArgs = @((Join-Path $projectRoot 'scripts\bootstrap.py'))
if ($Arm64) { $setupArgs += '--arm64' }
& $pythonExe @setupArgs
if ($LASTEXITCODE -ne 0) { throw 'Не удалось подготовить инструменты MagnusOS' }

