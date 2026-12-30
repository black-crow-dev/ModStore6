# Builds build\ModStore.dll and runs the tests. Needs Visual Studio 2022 or its Build Tools, with the C++ workload.
#   .\build.ps1                       build and test
#   .\build.ps1 -Game <game exe>      also check the addresses against your own copy of the game (read only, never run)
#   .\build.ps1 -Package <name>       also write dist\<name>.zip, ready to extract into the mods folder
param([string]$Game = '', [string]$Package = '')
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw 'Visual Studio 2022 or its Build Tools were not found.' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'The C++ workload of Visual Studio was not found.' }
$cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ninja = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'

# The compiler's environment, taken from vcvars64.bat.
if (-not $env:VSCMD_VER) {
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && set" | ForEach-Object {
        if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
}
& $cmake -S . -B build -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" -DCMAKE_BUILD_TYPE=Release | Out-Null
if ($LASTEXITCODE) { throw 'CMake could not configure the project.' }
$clean = @(); if ($Package) { $clean = @('--clean-first') }   # what is given to others never holds a file from an earlier build
& $cmake --build build @clean
if ($LASTEXITCODE) { throw 'The build failed.' }
$details = (Get-Item build\ModStore.dll).VersionInfo
if (-not $details.FileVersion) { throw 'ModStore.dll does not say its version.' }
"$($details.ProductName) $($details.FileVersion), $($details.CompanyName), $($details.Comments)"

$testArgs = @(); if ($Game) { $testArgs = @('--game', $Game) }
& .\build\modstore_tests.exe @testArgs
if ($LASTEXITCODE) { throw 'A test failed.' }

if ($Package) {
    New-Item -ItemType Directory -Force dist | Out-Null
    $files = @('build\ModStore.dll') + @(Get-ChildItem 'THIRD-PARTY.md' -ErrorAction SilentlyContinue | ForEach-Object FullName)
    $stage = "dist\$Package"
    if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
    New-Item -ItemType Directory -Force $stage | Out-Null
    Copy-Item $files $stage
    if (Test-Path "$stage\THIRD-PARTY.md") { Rename-Item "$stage\THIRD-PARTY.md" 'ModStore-licences.txt' }
    Compress-Archive -Path "$stage\*" -DestinationPath "dist\$Package.zip" -Force
    Get-FileHash "dist\$Package.zip" -Algorithm SHA256 | ForEach-Object { "$($_.Hash.ToLower())  $Package.zip" } | Tee-Object "dist\$Package.sha256"
}
