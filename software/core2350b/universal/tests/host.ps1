$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force build | Out-Null
    $cores = Get-Item ../superimpose/core/t9918.c, ../superimpose/core/v9990*.c, ../v9968/core/*.c
    gcc -std=c11 -Wall -O2 -Icommon -Icore -I../superimpose/core -I../v9968/core tests/test.c core/sms.c $cores.FullName -o build/test.exe
    if ($LASTEXITCODE) { throw 'compile' }
    & ./build/test.exe
    if ($LASTEXITCODE) { throw 'test' }
    & ../superimpose/tests/host.ps1
} finally { Pop-Location }

