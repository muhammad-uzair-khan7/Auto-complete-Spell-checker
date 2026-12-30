$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$compiler = Join-Path $PSScriptRoot '.tools\w64devkit\bin\g++.exe'
if (!(Test-Path -LiteralPath $compiler)) {
    $installed = Get-Command g++ -ErrorAction SilentlyContinue
    if (!$installed) { throw 'MinGW-w64 g++ was not found. Put g++ on PATH to rebuild. The supplied EXE runs without a compiler.' }
    $compiler = $installed.Source
}
& $compiler -std=c++17 -O2 -Wall -Wextra -municode -mwindows -static main.cpp -o Wordwise.exe -lgdiplus -lgdi32 -luser32
if ($LASTEXITCODE -ne 0) { throw 'Application compilation failed. Close Wordwise before rebuilding.' }
& $compiler -std=c++17 -O2 -Wall -Wextra -static tests.cpp -o tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Test compilation failed.' }
& .\tests.exe
if ($LASTEXITCODE -ne 0) { throw 'A verification test failed.' }
Write-Output 'Build and tests passed. Open Wordwise.exe.'
