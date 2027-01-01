$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
$OutputEncoding = [Console]::OutputEncoding
Set-Location -LiteralPath $PSScriptRoot
function Check-Exit { if ($LASTEXITCODE -ne 0) { throw "Build step failed ($LASTEXITCODE)" } }

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path $vswhere)) { throw 'Install Visual Studio 2022 with Desktop development with C++ and Windows SDK.' }
$vs = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'In Visual Studio Installer add Desktop development with C++ (MSVC v143 and Windows SDK) to VS 2022.' }
Write-Host "VS 2022: $vs"
$bundled = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
if (Test-Path "$bundled\cmake.exe") { $env:Path = "$bundled;$env:Path" }
foreach ($tool in 'cmake.exe','ctest.exe') {
    if (!(Get-Command $tool -ErrorAction SilentlyContinue)) { throw "Missing $tool. Add C++ CMake tools for Windows in Visual Studio Installer." }
}

$commit = $null
$dirty = $null
if ((Test-Path .git) -and (Get-Command git.exe -ErrorAction SilentlyContinue)) {
    $commit = git.exe rev-parse HEAD
    Check-Exit
    $changes = git.exe status --porcelain --untracked-files=normal
    Check-Exit
    $dirty = [bool]$changes
}

& cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_GENERATOR_INSTANCE=$vs"
Check-Exit
& cmake --build build --config Release --parallel
Check-Exit
& ctest --test-dir build -C Release --output-on-failure
Check-Exit
New-Item -ItemType Directory -Force -Path dist | Out-Null
if (!(Test-Path 'dist\MusicBar.ini')) { Copy-Item MusicBar.ini dist }
Copy-Item 'build\Release\MusicBar.exe' dist -Force
$license = Get-Content -LiteralPath .\LICENSE -Raw -Encoding UTF8
$readme = Get-Content -LiteralPath .\README.md -Raw -Encoding UTF8
$section = [regex]::Match($readme, '(?ms)^## Credits\r?\n(.+?)(?=^## )')
if (!$section.Success -or !$section.Groups[1].Value.Trim()) { throw 'Missing README credits' }
$credits = $section.Groups[1].Value.Trim() -replace '\[([^\]]+)\]\((https://[^)]+)\)', '$1 ($2)'
"$license`r`n`r`nCredits`r`n`r`n$credits" | Set-Content -LiteralPath 'dist\LICENSE.txt' -Encoding UTF8
$toolchain = [System.IO.File]::ReadAllLines((Resolve-Path -LiteralPath 'build\toolchain.txt').ProviderPath)
$exe = Get-Item -LiteralPath 'dist\MusicBar.exe'
$hash = (Get-FileHash -LiteralPath $exe.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
if ($exe.VersionInfo.ProductVersion -ne $toolchain[0]) { throw 'Resource version mismatch' }
$report = [ordered]@{
    version = $toolchain[0]
    commit = $commit
    dirty = $dirty
    compiler = $toolchain[1]
    windowsSdk = $toolchain[2]
    architecture = 'x64'
    configuration = 'Release'
    generatedUtc = [DateTime]::UtcNow.ToString('o')
    sha256 = $hash
}
$report | ConvertTo-Json | Set-Content -LiteralPath 'dist\build-info.json' -Encoding UTF8
"$hash  MusicBar.exe" | Set-Content -LiteralPath 'dist\SHA256SUMS.txt' -Encoding ASCII
Write-Host "SHA256 $hash"
Write-Host 'Ready: dist\MusicBar.exe'
