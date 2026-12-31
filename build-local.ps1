[CmdletBinding()]
param(
    [string]$ToolchainDir = $env:LLVM_MINGW,
    [string]$BuildDirectory = 'build',
    [switch]$TestsOnly,
    [switch]$SkipTests
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if (-not $ToolchainDir) {
    $searchRoot = Join-Path (Split-Path -Parent $PSScriptRoot) '.toolchain'
    if (Test-Path -LiteralPath $searchRoot) {
        $candidate = Get-ChildItem -LiteralPath $searchRoot -Directory -Filter 'llvm-mingw-*-ucrt-x86_64' |
            Sort-Object Name -Descending | Select-Object -First 1
        if ($candidate) { $ToolchainDir = $candidate.FullName }
    }
}
if (-not $ToolchainDir) {
    throw 'Supply -ToolchainDir with the extracted official llvm-mingw Windows x64 folder, or set LLVM_MINGW.'
}
$compiler = Join-Path $ToolchainDir 'bin\x86_64-w64-mingw32-clang++.exe'
$resourceCompiler = Join-Path $ToolchainDir 'bin\x86_64-w64-mingw32-windres.exe'
foreach ($requiredTool in @($compiler, $resourceCompiler)) {
    if (-not (Test-Path -LiteralPath $requiredTool -PathType Leaf)) { throw "Tool not found: $requiredTool" }
}
if (-not [IO.Path]::IsPathRooted($BuildDirectory)) { $BuildDirectory = Join-Path $PSScriptRoot $BuildDirectory }
$buildPath = [IO.Path]::GetFullPath($BuildDirectory)
New-Item -ItemType Directory -Path $buildPath -Force | Out-Null
$testTemp = Join-Path $buildPath 'test-temp'
New-Item -ItemType Directory -Path $testTemp -Force | Out-Null
$previousTmp = $env:TMP
$previousTemp = $env:TEMP
$env:TMP = $testTemp
$env:TEMP = $testTemp
$commonFlags = @('-std=c++17', '-D_WIN32_WINNT=0x0A00', '-O2', '-Wall', '-Wextra', '-Wpedantic', '-Werror', '-static')

function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Command failed with exit code ${LASTEXITCODE}: $Program" }
}

Push-Location $PSScriptRoot
try {
    if (-not $TestsOnly) {
        Write-Host 'Building Penicillin for Windows x64 (warnings are errors)...'
        $resource = Join-Path $buildPath 'app.res'
        Invoke-Checked $resourceCompiler @('-I', $PSScriptRoot, 'app.rc', '-O', 'coff', '-o', $resource)
        $executable = Join-Path $buildPath 'Penicillin.exe'
        Invoke-Checked $compiler ($commonFlags + @('-municode', '-mwindows', 'main.cpp', $resource, '-o', $executable,
            '-lgdiplus', '-lcomdlg32', '-lshell32', '-lole32', '-luuid', '-lgdi32', '-luser32', '-lcomctl32'))
        Get-FileHash -LiteralPath $executable -Algorithm SHA256 | Format-List
    }
    if (-not $SkipTests) {
        foreach ($testSource in (Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'tests') -Filter '*_tests.cpp' | Sort-Object Name)) {
            $testExecutable = Join-Path $buildPath ($testSource.BaseName + '.exe')
            Write-Host "Building and running $($testSource.Name)..."
            Invoke-Checked $compiler ($commonFlags + @($testSource.FullName, '-o', $testExecutable,
                '-lgdiplus', '-lcomdlg32', '-lshell32', '-lole32', '-luuid', '-lgdi32', '-luser32', '-lcomctl32'))
            Invoke-Checked $testExecutable @()
        }
        $python = Get-Command python -ErrorAction SilentlyContinue
        if ($python) {
            $previousCxx = $env:CXX
            try {
                $env:CXX = $compiler
                Invoke-Checked $python.Source @('tests/layout_tests.py')
            } finally { $env:CXX = $previousCxx }
        } else { Write-Warning 'Python 3 was not found; layout_geometry was not run.' }
    }
} finally {
    $env:TMP = $previousTmp
    $env:TEMP = $previousTemp
    Pop-Location
}
