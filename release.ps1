# Prepares a release of the version in src\core\version.h: builds, tests, packs, and signs the file that tells the stores of
# the players about it. Publishes nothing; the last line says how to.
#   .\release.ps1 -Key <your key file> [-Game <game exe>]
# Without a key it stops before signing. .github\workflows\release.yml uses that, and signs and publishes in a step of its own.
# What is new comes from release-notes\<version>.en.txt and .pt.txt. The first key: docs\UPDATES.md.
param([string]$Key = '', [string]$Game = '')
$ErrorActionPreference = 'Stop'
if ($Key) { $Key = (Resolve-Path $Key).Path }
Set-Location $PSScriptRoot

if (-not ((Get-Content src\core\version.h -Raw) -match 'MODSTORE_VERSION "([0-9.]+)"')) { throw 'No version in src\core\version.h.' }
$version = $Matches[1]
if (git status --porcelain) { throw 'There are changes that are not committed. A release has to be what is in the repository.' }
$notes = @{}
foreach ($language in 'en', 'pt') {
    $file = "release-notes\$version.$language.txt"
    if (-not (Test-Path $file)) { throw "$file is missing." }
    $notes[$language] = [IO.File]::ReadAllText((Resolve-Path $file).Path).Trim().Replace("`r`n", "`n")
}

.\build.ps1 -Game $Game -Package "ModStore-$version"

$out = "dist\release-$version"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory $out | Out-Null
Copy-Item build\ModStore.dll, "dist\ModStore-$version.zip" $out
$dll = Get-Item "$out\ModStore.dll"
$about = [ordered]@{
    format = 1; version = $version; released = (Get-Date).ToUniversalTime().ToString('yyyy-MM-dd')
    url = "https://github.com/black-crow-dev/ModStore6/releases/download/v$version/ModStore.dll"
    sha256 = (Get-FileHash $dll -Algorithm SHA256).Hash.ToLower(); size = $dll.Length; notes = $notes
} | ConvertTo-Json
[IO.File]::WriteAllText("$PSScriptRoot\$out\update.json", $about)   # UTF-8, without a mark at the start
if (-not $Key) { "`nReady in $out, but not signed."; exit 0 }
& .\build\modstore_sign.exe sign $Key "$out\update.json"
if ($LASTEXITCODE) { throw 'Signing failed.' }
& .\build\modstore_sign.exe check "$out\update.json"
if ($LASTEXITCODE) { throw 'The signature does not fit the key in src\store\self_key.h, so no store would take this release.' }

"`nReady in $out. To publish it:"
"gh release create v$version -R black-crow-dev/ModStore6 --target $(git rev-parse HEAD) --title `"Mod Store $version`" --notes-file release-notes\$version.en.txt $((Get-ChildItem $out | ForEach-Object { "$out\$($_.Name)" }) -join ' ')"
