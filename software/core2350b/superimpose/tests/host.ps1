# Run from PowerShell with GCC and Python on PATH.
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force build | Out-Null
    foreach ($test in 'bd16', 'hires', 'patterns', 'line_irq', 'overlay', 'p2') {
        $files = switch ($test) {
            'bd16'     { Get-ChildItem core/v9990*.c }
            'overlay'  { Get-ChildItem core/v9990*.c }
            'p2'       { Get-ChildItem core/v9990*.c }
            'line_irq' { Get-Item core/v9990.c, core/v9990_cmd.c }
            default    { Get-ChildItem core/v9958*.c }
        }
        gcc -O2 -Icore -Icommon "tests/$test.c" $files.FullName -o "build/$test.exe"
        if ($LASTEXITCODE) { throw "Compile failed for $test" }
        & "./build/$test.exe"
        if ($LASTEXITCODE) { throw "$test failed" }
        Write-Output "$test passed"
    }
    python -B tests/test_flicker.py
    if ($LASTEXITCODE) { throw "Video detector tests failed" }
} finally {
    Pop-Location
}
