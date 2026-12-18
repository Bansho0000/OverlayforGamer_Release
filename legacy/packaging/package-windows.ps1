# Overlay for Gamer — Windows distribution packager
# Copyright (C) 2026 Overlay for Gamer
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along
# with this program; if not, write to the Free Software Foundation, Inc.,
# 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

<#
.SYNOPSIS
    Overlay for Gamer の Windows 向け配布物（zip とインストーラー setup.exe）を作成します。
    インストーラーの作成には Inno Setup 6 が必要です（見つからない場合は zip だけ作ります）。

.PARAMETER Version
    配布バージョン（省略時は buildspec.json の version を使用）。

.PARAMETER Config
    CMake ビルド構成（既定: RelWithDebInfo）。

.PARAMETER BuildDir
    ビルド出力ディレクトリ（既定: <リポジトリルート>\build_x64）。

.PARAMETER OutputDir
    zip / setup.exe 出力ディレクトリ（既定: <リポジトリルート>\dist）。

.PARAMETER IsccPath
    Inno Setup の ISCC.exe のパス（省略時は標準のインストール先と PATH から探す）。

.PARAMETER SkipInstaller
    指定すると setup.exe を作らず、zip だけ作ります。
#>

[CmdletBinding()]
param(
    [string]$Version = "",
    [string]$Config = "RelWithDebInfo",
    [string]$BuildDir = "",
    [string]$OutputDir = "",
    [string]$IsccPath = "",
    [switch]$SkipInstaller
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $RepoRoot "build_x64"
}
if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $RepoRoot "dist"
}

$BuildSpecPath = Join-Path $RepoRoot "buildspec.json"
if (-not (Test-Path -LiteralPath $BuildSpecPath)) {
    throw "buildspec.json が見つかりません: $BuildSpecPath"
}

$BuildSpec = Get-Content -LiteralPath $BuildSpecPath -Raw -Encoding UTF8 | ConvertFrom-Json
$PluginName = [string]$BuildSpec.name
if ([string]::IsNullOrWhiteSpace($PluginName)) {
    $PluginName = "overlay-for-gamer-legacy" # Legacy: 名前を読めなかったときの既定値
}

if ([string]::IsNullOrWhiteSpace($Version)) {
    $Version = [string]$BuildSpec.version
}
if ([string]::IsNullOrWhiteSpace($Version)) {
    throw "バージョンを特定できませんでした。buildspec.json の version または -Version を指定してください。"
}

# 必須ファイルの検証
$DllPath = Join-Path (Join-Path $BuildDir $Config) "$PluginName.dll"
if (-not (Test-Path -LiteralPath $DllPath)) {
    throw "ビルド済み DLL が見つかりません: $DllPath`n先に cmake --build --preset windows-x64 --config $Config を実行してください。"
}

$ReadmePath = Join-Path $PSScriptRoot "README.txt"
if (-not (Test-Path -LiteralPath $ReadmePath)) {
    throw "README.txt が見つかりません: $ReadmePath"
}

$LicensePath = Join-Path $PSScriptRoot "LICENSE.txt"
if (-not (Test-Path -LiteralPath $LicensePath)) {
    $LicensePath = Join-Path $RepoRoot "LICENSE"
    if (-not (Test-Path -LiteralPath $LicensePath)) {
        throw "LICENSE.txt / LICENSE が見つかりません。"
    }
}

$DataDir = Join-Path $RepoRoot "data"
$LocaleDir = Join-Path $DataDir "locale"
$SkinsDir = Join-Path $DataDir "skins"
$CustomDir = Join-Path $DataDir "custom"

$LocaleFiles = @("ja-JP.ini", "en-US.ini")
foreach ($localeFile in $LocaleFiles) {
    $fullLocalePath = Join-Path $LocaleDir $localeFile
    if (-not (Test-Path -LiteralPath $fullLocalePath)) {
        throw "言語ファイルが見つかりません: $fullLocalePath"
    }
}

if (-not (Test-Path -LiteralPath $SkinsDir)) {
    throw "同梱スキンフォルダが見つかりません: $SkinsDir"
}

# カスタム配置で使うデータ（色・テンプレート・入力の一覧）。プラグインが実行時に読む。
$CustomFiles = @("themes.json", "inputs.json", "templates/index.json")
foreach ($customFile in $CustomFiles) {
    $fullCustomPath = Join-Path $CustomDir $customFile
    if (-not (Test-Path -LiteralPath $fullCustomPath)) {
        throw "カスタム配置のデータが見つかりません: $fullCustomPath"
    }
}
$CustomTemplateFiles = @(Get-ChildItem -LiteralPath (Join-Path $CustomDir "templates") -Filter "*.ofg.json" -File | Sort-Object Name)
if ($CustomTemplateFiles.Count -eq 0) {
    throw "カスタム配置のテンプレートが見つかりません: $(Join-Path $CustomDir "templates")"
}

# 出力先フォルダ作成
if (-not (Test-Path -LiteralPath $OutputDir)) {
    New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
}

$ZipFileName = "$PluginName-$Version-windows.zip"
$ZipPath = Join-Path $OutputDir $ZipFileName
if (Test-Path -LiteralPath $ZipPath) {
    Remove-Item -LiteralPath $ZipPath -Force
}

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

# 除外対象ファイル名・拡張子
$ExcludedFileNames = @(".DS_Store", "Thumbs.db")
$ExcludedExtensions = @(".pdb", ".ilk", ".exp", ".lib")

$EntryList = New-Object System.Collections.Generic.List[object]

function Add-PackageEntry {
    param(
        [string]$SourcePath,
        [string]$EntryName
    )
    $normalizedEntry = $EntryName -replace "\\", "/"
    $EntryList.Add([PSCustomObject]@{
        SourcePath = $SourcePath
        EntryName  = $normalizedEntry
    })
}

# ルートファイル
Add-PackageEntry -SourcePath $ReadmePath -EntryName "README.txt"
Add-PackageEntry -SourcePath $LicensePath -EntryName "LICENSE.txt"

# Legacy: プラグイン DLL は OBS 32 以前の置き場所（プラグインフォルダの bin/64bit）。
# OBS 30〜32 は %ProgramData%\obs-studio\plugins\<PluginName>\bin\64bit から DLL を読み込む。
Add-PackageEntry -SourcePath $DllPath -EntryName "$PluginName/bin/64bit/$PluginName.dll"

# 言語ファイル
foreach ($localeFile in $LocaleFiles) {
    $fullLocalePath = Join-Path $LocaleDir $localeFile
    Add-PackageEntry -SourcePath $fullLocalePath -EntryName "$PluginName/data/locale/$localeFile"
}

# 同梱スキン
$SkinsDirResolved = (Resolve-Path -LiteralPath $SkinsDir).Path
$SkinFiles = Get-ChildItem -LiteralPath $SkinsDirResolved -Recurse -File | Sort-Object FullName
if ($SkinFiles.Count -eq 0) {
    throw "同梱スキンファイルが見つかりません: $SkinsDirResolved"
}

foreach ($file in $SkinFiles) {
    if ($ExcludedFileNames -contains $file.Name) {
        continue
    }
    if ($ExcludedExtensions -contains $file.Extension.ToLowerInvariant()) {
        continue
    }
    $relativePath = $file.FullName.Substring($SkinsDirResolved.Length).TrimStart("\", "/")
    Add-PackageEntry -SourcePath $file.FullName -EntryName "$PluginName/data/skins/$relativePath"
}

# カスタム配置のデータ（data/custom）
foreach ($customFile in $CustomFiles) {
    Add-PackageEntry -SourcePath (Join-Path $CustomDir $customFile) -EntryName "$PluginName/data/custom/$customFile"
}
foreach ($file in $CustomTemplateFiles) {
    Add-PackageEntry -SourcePath $file.FullName -EntryName "$PluginName/data/custom/templates/$($file.Name)"
}

# zip 生成
$zipArchive = [System.IO.Compression.ZipFile]::Open($ZipPath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($item in $EntryList) {
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $zipArchive,
            $item.SourcePath,
            $item.EntryName,
            [System.IO.Compression.CompressionLevel]::Optimal
        ) | Out-Null
    }
} finally {
    $zipArchive.Dispose()
}

$ZipInfo = Get-Item -LiteralPath $ZipPath
$SizeKB = [math]::Round($ZipInfo.Length / 1KB, 2)
Write-Host "[overlay-for-gamer] Package created: $($ZipInfo.FullName)"
Write-Host "[overlay-for-gamer] Entries: $($EntryList.Count), Size: $($ZipInfo.Length) bytes ($SizeKB KB)"

# ---------------------------------------------------------------------------
# インストーラー（setup.exe）
# ---------------------------------------------------------------------------
if ($SkipInstaller) {
    Write-Host "[overlay-for-gamer] -SkipInstaller が指定されたため、setup.exe は作りません。"
    return
}

function Find-Iscc {
    param([string]$Preferred)
    if (-not [string]::IsNullOrWhiteSpace($Preferred)) {
        if (Test-Path -LiteralPath $Preferred) { return (Resolve-Path -LiteralPath $Preferred).Path }
        throw "指定された ISCC.exe が見つかりません: $Preferred"
    }
    $candidates = @()
    if ($env:LOCALAPPDATA) { $candidates += (Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe") }
    if (${env:ProgramFiles(x86)}) { $candidates += (Join-Path ${env:ProgramFiles(x86)} "Inno Setup 6\ISCC.exe") }
    if ($env:ProgramFiles) { $candidates += (Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe") }
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate) { return $candidate }
    }
    $onPath = Get-Command "ISCC.exe" -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }
    return $null
}

$Iscc = Find-Iscc -Preferred $IsccPath
if (-not $Iscc) {
    Write-Warning "[overlay-for-gamer] Inno Setup 6（ISCC.exe）が見つからないため、setup.exe は作りませんでした。zip は作成済みです。"
    return
}

$IssPath = Join-Path $PSScriptRoot "installer.iss"
if (-not (Test-Path -LiteralPath $IssPath)) {
    throw "installer.iss が見つかりません: $IssPath"
}

# setup.exe に入れる中身（= C:\ProgramData\obs-studio\plugins\<PluginName>\ の中身）を並べる
$StagingDir = Join-Path $BuildDir "installer-staging"
if (Test-Path -LiteralPath $StagingDir) {
    Remove-Item -LiteralPath $StagingDir -Recurse -Force
}
New-Item -ItemType Directory -Path $StagingDir -Force | Out-Null

$PluginPrefix = "$PluginName/"
foreach ($item in $EntryList) {
    if ($item.EntryName.StartsWith($PluginPrefix)) {
        $relative = $item.EntryName.Substring($PluginPrefix.Length)
    } else {
        # README.txt / LICENSE.txt はプラグインフォルダの直下に置く
        $relative = $item.EntryName
    }
    $destPath = Join-Path $StagingDir ($relative -replace "/", "\")
    $destDir = Split-Path -Parent $destPath
    if (-not (Test-Path -LiteralPath $destDir)) {
        New-Item -ItemType Directory -Path $destDir -Force | Out-Null
    }
    Copy-Item -LiteralPath $item.SourcePath -Destination $destPath -Force
}

$OutputDirResolved = (Resolve-Path -LiteralPath $OutputDir).Path
& $Iscc "/Q" "/DAppVersion=$Version" "/DPluginName=$PluginName" "/DStagingDir=$StagingDir" "/DOutputDir=$OutputDirResolved" $IssPath
if ($LASTEXITCODE -ne 0) {
    throw "Inno Setup でのインストーラー作成に失敗しました（終了コード $LASTEXITCODE）。"
}

$SetupPath = Join-Path $OutputDirResolved "$PluginName-$Version-windows-setup.exe"
if (-not (Test-Path -LiteralPath $SetupPath)) {
    throw "setup.exe が見つかりません: $SetupPath"
}
$SetupInfo = Get-Item -LiteralPath $SetupPath
$SetupKB = [math]::Round($SetupInfo.Length / 1KB, 2)
Write-Host "[overlay-for-gamer] Installer created: $($SetupInfo.FullName) ($SetupKB KB)"
