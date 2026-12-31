$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force build | Out-Null
    sdasz80 -los build/video.rel tests/video.asm
    if ($LASTEXITCODE) { throw 'assembler' }
    sdldz80 -n -i build/video.ihx build/video.rel
    if ($LASTEXITCODE) { throw 'linker' }
    makebin -p -s 65536 build/video.ihx build/video.raw
    if ($LASTEXITCODE) { throw 'makebin' }
    $raw = [IO.File]::ReadAllBytes((Resolve-Path build/video.raw))
    [IO.File]::WriteAllBytes("$PSScriptRoot/VIDEO.BIN", $raw[49145..($raw.Length-1)])
    $b = [IO.File]::ReadAllBytes((Resolve-Path tests/VIDEO.BIN))
    if ($b[0] -ne 254 -or $b.Length -ne ([BitConverter]::ToUInt16($b,3)-0xc000+8)) { throw 'BLOAD header' }
} finally { Pop-Location }

