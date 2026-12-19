$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

# скрипт запускается на чистом компьютере github actions
if ($env:GITHUB_ACTIONS -ne 'true') {
    throw 'этот скрипт предназначен для github actions'
}
$repo = Split-Path $PSScriptRoot -Parent
Set-Location $repo
$projectDir = Join-Path $repo 'EngineLab2/EngineLab1'
$solution = Join-Path $repo 'EngineLab2/EngineLab1.sln'
$project = Join-Path $projectDir 'EngineLab1.vcxproj'
$external = Join-Path $repo 'EngineLab2/external'

function Require-File([string]$Path) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { throw "нет нужного файла: $Path" }
    if ((Get-Item -LiteralPath $Path).Length -eq 0) { throw "пустой файл: $Path" }
}

Require-File $solution
Require-File $project
Require-File (Join-Path $projectDir 'CrashReporter.cpp')
Require-File (Join-Path $external 'assimp/lib/assimp-vc145-mt.lib')
Require-File (Join-Path $external 'assimp/bin/x64/assimp-vc145-mt.dll')
if (!(Select-String -LiteralPath (Join-Path $projectDir 'CrashReporter.cpp') -SimpleMatch 'BuildInfo.generated.h' -Quiet)) {
    throw 'в CrashReporter.cpp не подключен BuildInfo.generated.h'
}

$sha = (& git rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or $sha -notmatch '^[0-9a-f]{40}$') { throw 'не удалось определить коммит' }
if ($sha -ne $env:GITHUB_SHA) { throw 'получен другой коммит вместо коммита события' }
$buildId = "gh-$($env:GITHUB_RUN_ID)-$($env:GITHUB_RUN_ATTEMPT)"
if ($buildId -notmatch '^gh-[0-9]+-[0-9]+$') { throw 'некорректный buildId' }
$runUrl = "$($env:GITHUB_SERVER_URL)/$($env:GITHUB_REPOSITORY)/actions/runs/$($env:GITHUB_RUN_ID)"

# этот файл создается до компиляции, поэтому номер сборки попадет внутрь exe
@"
#pragma once
#define ENGINE_BUILD_ID "$buildId"
#define ENGINE_COMMIT_SHA "$sha"
"@ | Set-Content -LiteralPath (Join-Path $projectDir 'BuildInfo.generated.h') -Encoding utf8

$artifacts = Join-Path $repo 'artifacts'
# готовые файлы из старой сборки использовать нельзя
if (Test-Path -LiteralPath $artifacts) { throw 'папка artifacts уже существует; нужна чистая сборка' }
$out = Join-Path $artifacts 'build'
$runtime = Join-Path $artifacts 'runtime'
$symbols = Join-Path $artifacts 'symbols'
$dist = Join-Path $artifacts 'dist'
foreach ($dir in @($out, $runtime, $symbols, $dist)) {
    New-Item -ItemType Directory -Path $dir | Out-Null
}

# остальные библиотеки уже находятся в external, raylib восстанавливается через nuget
& nuget restore $solution -PackagesDirectory (Join-Path $repo 'EngineLab2/packages') -Source 'https://api.nuget.org/v3/index.json' -NonInteractive
if ($LASTEXITCODE -ne 0) { throw 'не удалось восстановить пакеты nuget' }

# собираем один раз: и exe, и итоговый pdb берутся из этого запуска msbuild
$buildArgs = @(
    $project,
    '/m', '/t:Rebuild', '/p:Configuration=Release', '/p:Platform=x64',
    '/p:PlatformToolset=v143',
    "/p:SolutionDir=$repo\EngineLab2\",
    "/p:OutDir=$out\",
    "/p:IntDir=$artifacts\obj\",
    "/bl:$artifacts\build.binlog"
)
& msbuild @buildArgs
if ($LASTEXITCODE -ne 0) { throw 'сборка c++ завершилась ошибкой' }

$exe = Join-Path $out 'EngineLab1.exe'
$pdb = Join-Path $out 'EngineLab1.pdb'
Require-File $exe
Require-File $pdb
Copy-Item -LiteralPath $exe -Destination $runtime
Copy-Item -LiteralPath $pdb -Destination $symbols

# забираем dll из выхода сборки и поставки assimp
Get-ChildItem -LiteralPath $out -Filter '*.dll' -File | Copy-Item -Destination $runtime
Get-ChildItem -LiteralPath (Join-Path $external 'assimp/bin/x64') -Filter '*.dll' -File | Copy-Item -Destination $runtime -Force

foreach ($folder in @('Assets', 'Scripts', 'ThirdPartyLicenses')) {
    $source = Join-Path $out $folder
    if (!(Test-Path -LiteralPath $source -PathType Container)) { throw "не скопирована папка $folder" }
    Copy-Item -LiteralPath $source -Destination $runtime -Recurse
}

# запускаем из папки игры, чтобы относительные пути к ресурсам работали
@'
@echo off
cd /d "%~dp0"
EngineLab1.exe
'@ | Set-Content -LiteralPath (Join-Path $runtime 'start.cmd') -Encoding ascii

@'
# Запуск

Windows 10/11 x64, видеодрайвер с поддержкой OpenGL 3.3.
Если не установлен Microsoft Visual C++ Redistributable x64, установите актуальную версию:
https://aka.ms/vc14/vc_redist.x64.exe

Полностью распакуйте runtime ZIP в отдельную доступную для записи папку вне проекта.
Запустите start.cmd. Не запускайте игру из окна архиватора.
Enter — игра со сбором кристаллов; WASD — движение; Space — прыжок.
F4 в меню — сцена с агентами. Esc — возврат в меню.
F8 в меню — намеренное падение для проверки отчета.

Отчеты: %LOCALAPPDATA%\ArhiEngine\CrashReports
Логи запусков: %LOCALAPPDATA%\ArhiEngine\Logs

Для разбора дампа нужны symbols ZIP и runtime ZIP одной сборки.
Найдите релиз по buildId из report.txt, исходники — по commitSHA из build-info.json.
Сторонние DLL включены в runtime; собственный модуль движка — EngineLab1.exe.
Его итоговый PDB находится в symbols ZIP. PDB сторонних библиотек не прилагаются.
'@ | Set-Content -LiteralPath (Join-Path $runtime 'README.md') -Encoding utf8

$meta = [ordered]@{
    buildId = $buildId
    commitSHA = $sha
    actionsRunUrl = $runUrl
    configuration = 'Release'
    platform = 'x64'
    createdUTC = [DateTime]::UtcNow.ToString('o')
}
$json = $meta | ConvertTo-Json
foreach ($folder in @($runtime, $symbols, $dist)) {
    $json | Set-Content -LiteralPath (Join-Path $folder 'build-info.json') -Encoding utf8
}

$requiredRuntime = @(
    'EngineLab1.exe', 'assimp-vc145-mt.dll', 'start.cmd', 'README.md', 'build-info.json',
    'Assets/Scenes/collection_scene.json', 'Assets/Models/unit_cube.obj',
    'Assets/Materials/arena.json', 'Assets/Prefabs/game_mode.json', 'Scripts/bootstrap.lua'
)
foreach ($name in $requiredRuntime) { Require-File (Join-Path $runtime $name) }

# архивируем папки целиком, включая скрытые файлы настроек
Add-Type -AssemblyName System.IO.Compression.FileSystem
$runtimeZip = Join-Path $dist "engine-$buildId-runtime.zip"
$symbolsZip = Join-Path $dist "engine-$buildId-symbols.zip"
[IO.Compression.ZipFile]::CreateFromDirectory($runtime, $runtimeZip)
[IO.Compression.ZipFile]::CreateFromDirectory($symbols, $symbolsZip)

function Check-Zip([string]$Path, [string[]]$Required) {
    $archive = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $entries = @{}
        foreach ($entry in $archive.Entries) { $entries[$entry.FullName.Replace('\', '/')] = $entry }
        foreach ($name in $Required) {
            if (!$entries.ContainsKey($name) -or $entries[$name].Length -eq 0) {
                throw "в архиве $Path отсутствует $name или файл пустой"
            }
        }
        $reader = [IO.StreamReader]::new($entries['build-info.json'].Open())
        try { $identity = $reader.ReadToEnd() | ConvertFrom-Json } finally { $reader.Dispose() }
        if ($identity.buildId -ne $buildId -or $identity.commitSHA -ne $sha) {
            throw "не совпали идентификаторы в $Path"
        }
    } finally { $archive.Dispose() }
}
Check-Zip $runtimeZip $requiredRuntime
Check-Zip $symbolsZip @('EngineLab1.pdb', 'build-info.json')

@"
# Engine Lab 5

- buildId: $buildId
- commit SHA: $sha
- Actions run: $runUrl

runtime.zip — игра, ресурсы и инструкция запуска.
symbols.zip — итоговый PDB от той же сборки.

Для проверки распакуйте runtime ZIP вне репозитория и запустите start.cmd.
Enter — игровая сцена, F4 — агенты, F8 в меню — тестовое падение.
"@ | Set-Content -LiteralPath (Join-Path $dist 'release-notes.md') -Encoding utf8

Write-Host "Готово: $runtimeZip"
Write-Host "Готово: $symbolsZip"
