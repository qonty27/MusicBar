param([switch]$PortableOnly,[string]$Iscc,[switch]$RequireClean)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
function Assert-CleanSource {
    $head=git.exe rev-parse --verify HEAD
    if($LASTEXITCODE -or !$head){throw 'Cannot determine Git revision'}
    $changes=git.exe status --porcelain --untracked-files=normal
    if($LASTEXITCODE -or $changes){throw 'Use a clean checkout for packaging'}
    return $head
}
if($RequireClean){
    $revision=Assert-CleanSource
}
& powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\build.ps1
if($LASTEXITCODE){throw 'Build or CTest failed'}
$meta=Get-Content .\dist\build-info.json -Raw | ConvertFrom-Json
$version=$meta.version
if($RequireClean){
    if($meta.dirty -ne $false -or $meta.commit -ne $revision -or (Assert-CleanSource) -ne $revision){
        throw 'Source changed during build'
    }
}
$prefix="MusicBar-$version-x64"
$stage=Join-Path $env:TEMP ('MusicBar-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    foreach($name in 'MusicBar.exe','LICENSE.txt','build-info.json','SHA256SUMS.txt'){
        Copy-Item -LiteralPath "dist\$name" -Destination $stage
    }
    if((Get-FileHash -LiteralPath "$stage\MusicBar.exe" -Algorithm SHA256).Hash -ne $meta.sha256){
        throw 'Staged executable differs from build report'
    }
    # Never distribute the developer's INI or overwrite the user's live settings.
    Get-Content -LiteralPath .\MusicBar.ini -Raw -Encoding UTF8 |
        Set-Content -LiteralPath "$stage\MusicBar.defaults.ini" -Encoding Unicode -NoNewline
    Copy-Item -LiteralPath "$stage\MusicBar.defaults.ini" -Destination "$stage\MusicBar.portable.ini"
    $zip="dist\$prefix-portable.zip"
    $payload=@('MusicBar.exe','MusicBar.portable.ini','LICENSE.txt')
    $files=@($payload | ForEach-Object {Join-Path $stage $_})
    $temporaryZip=Join-Path $stage 'portable.zip'
    Compress-Archive -LiteralPath $files -DestinationPath $temporaryZip
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive=[IO.Compression.ZipFile]::OpenRead($temporaryZip)
    try {
        if($archive.Entries.Count -ne $payload.Count){throw 'Unexpected ZIP contents'}
        foreach($name in $payload){
            $entry=$archive.GetEntry($name)
            if(!$entry){throw "Missing ZIP entry: $name"}
            $stream=$entry.Open()
            try { $actual=(Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
            finally { $stream.Dispose() }
            $expected=(Get-FileHash -LiteralPath (Join-Path $stage $name) -Algorithm SHA256).Hash
            if($actual -ne $expected){throw "Corrupt ZIP entry: $name"}
        }
    } finally { $archive.Dispose() }
    $artifacts=@($zip)
    if(!$PortableOnly){
        New-Item -ItemType File -Path "$stage\MusicBar.installed" | Out-Null
        if(!$Iscc){
            $Iscc=@("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
                "$([Environment]::GetFolderPath('ProgramFilesX86'))\Inno Setup 6\ISCC.exe",
                "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
                (Get-Command ISCC.exe -CommandType Application -ErrorAction SilentlyContinue).Source) |
                Where-Object {$_ -and (Test-Path -LiteralPath $_ -PathType Leaf)} | Select-Object -First 1
        }
        if(!$Iscc){throw 'Install Inno Setup 6.3+ with Russian language support, specify -Iscc or use -PortableOnly.'}
        & $Iscc "/DAppVersion=$version" "/DNumericVersion=$($meta.version)" "/DStage=$stage" "/O$stage" ".\MusicBar.iss"
        if($LASTEXITCODE){throw 'Installer compilation failed'}
        $setup="$prefix-setup.exe"
        $installer=Get-Item -LiteralPath "$stage\$setup"
        if($installer.Length -eq 0){throw "Empty installer: $setup"}
        # Compare the numeric PE version
        # with the application version independently of localized text fields.
        $info=[System.Diagnostics.FileVersionInfo]::GetVersionInfo($installer.FullName)
        $binaryVersion='{0}.{1}.{2}.{3}' -f $info.FileMajorPart,$info.FileMinorPart,$info.FileBuildPart,$info.FilePrivatePart
        $expectedVersion="$($meta.version).0"
        Write-Host "Setup: $setup ($($installer.Length) bytes), PE=$binaryVersion, ProductVersion='$($info.ProductVersion)'"
        if($binaryVersion -ne $expectedVersion){
            throw "Installer PE version mismatch: expected $expectedVersion, got $binaryVersion (FileVersion='$($info.FileVersion)')"
        }
        $artifacts+="dist\$setup"
    }
    if($RequireClean -and (Assert-CleanSource) -ne $revision){throw 'Source changed during packaging'}
    Move-Item -LiteralPath $temporaryZip -Destination $zip -Force
    if(!$PortableOnly){Move-Item -LiteralPath $installer.FullName -Destination "dist\$setup" -Force}
    foreach($item in $artifacts){
        $hash=(Get-FileHash -LiteralPath $item -Algorithm SHA256).Hash
        "$hash  $(Split-Path $item -Leaf)" | Set-Content -Encoding ASCII -LiteralPath "$item.sha256"
        Write-Host "Ready: $item"
    }
} finally {
    Remove-Item -LiteralPath $stage -Recurse -Force
}
