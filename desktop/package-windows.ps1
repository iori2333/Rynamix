param(
    [string]$BuildDir = "build/windows-release",
    [string]$OutputDir = "",
    [ValidateSet("auto", "installer", "zip")]
    [string]$Format = "auto",
    [string]$AssetDir = "",
    [switch]$SkipFormatCheck,
    [string]$PythonExecutable = ""
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if (-not [System.IO.Path]::IsPathRooted($BuildDir)) {
    $BuildDir = Join-Path $RepoRoot $BuildDir
}
if (-not $OutputDir) {
    $OutputDir = Join-Path $BuildDir "dist"
} elseif (-not [System.IO.Path]::IsPathRooted($OutputDir)) {
    $OutputDir = Join-Path $RepoRoot $OutputDir
}

function Find-VsDevCmd {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $installPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($installPath) {
            $candidate = Join-Path $installPath "Common7\Tools\VsDevCmd.bat"
            if (Test-Path $candidate) {
                return $candidate
            }
        }
    }
    return $null
}

function Find-InnoSetup {
    $cmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($cmd) {
        return $cmd.Source
    }
    foreach ($candidate in @(
        (Join-Path ${env:ProgramFiles(x86)} "Inno Setup 6\ISCC.exe"),
        (Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe"),
        (Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe")
    )) {
        if ($candidate -and (Test-Path $candidate)) {
            return $candidate
        }
    }
    return $null
}

function Invoke-InDevEnv([string]$CommandLine) {
    $vsDevCmd = Find-VsDevCmd
    if ($vsDevCmd) {
        $batch = [System.IO.Path]::Combine([System.IO.Path]::GetTempPath(), "rynamix-pkg-$([guid]::NewGuid().ToString('N')).cmd")
        try {
            $script = "@echo off`r`ncall `"$vsDevCmd`" -arch=x64 -no_logo || exit /b 1`r`n$CommandLine`r`n"
            [System.IO.File]::WriteAllText($batch, $script, [System.Text.Encoding]::ASCII)
            & cmd.exe /c $batch
        } finally {
            Remove-Item -LiteralPath $batch -Force -ErrorAction SilentlyContinue
        }
    } else {
        & cmd.exe /c $CommandLine
    }
    if ($LASTEXITCODE -ne 0) {
        throw "Command failed with exit code ${LASTEXITCODE}: $CommandLine"
    }
}

function Quote-Arg([string]$Value) {
    if ($Value -match '[\s"]') {
        return '"' + ($Value -replace '"', '\"') + '"'
    }
    return $Value
}

$cmakeArgs = @(
    "-S", $RepoRoot,
    "-B", $BuildDir,
    "-G", "Ninja",
    "-DCMAKE_BUILD_TYPE=Release",
    "-DBUILD_TESTING=OFF",
    "-DRDNX_ASSET_TOOLS=ON",
    "-DRDNX_RESOURCE_SOURCE=resources.rpak",
    "-DRDNX_MUSIC_PACKAGES_DIR=bundles",
    "-DRDNX_THEMES_DIR=themes"
)

if ($AssetDir) {
    $resolvedAssets = (Resolve-Path $AssetDir).Path
    $cmakeArgs += "-DRDNX_ASSET_DIR=$resolvedAssets"
}
if ($SkipFormatCheck) {
    $cmakeArgs += "-DRDNX_FORMAT_CHECK=OFF"
}
if ($PythonExecutable) {
    $cmakeArgs += "-DPython3_EXECUTABLE=$PythonExecutable"
}

$iscc = Find-InnoSetup
if ($Format -eq "installer" -and -not $iscc) {
    throw "Inno Setup (ISCC.exe) not found. Install it via 'winget install JRSoftware.InnoSetup' or 'scoop install inno-setup', or pass -Format zip."
}
if ($Format -eq "auto") {
    if ($iscc) {
        $generator = "INNOSETUP"
    } else {
        Write-Warning "Inno Setup (ISCC.exe) not found; falling back to portable ZIP archive. Install Inno Setup via 'winget install JRSoftware.InnoSetup' or 'scoop install inno-setup' for an .exe installer."
        $generator = "ZIP"
    }
} elseif ($Format -eq "installer") {
    $generator = "INNOSETUP"
} else {
    $generator = "ZIP"
}

if ($iscc) {
    $cmakeArgs += "-DCPACK_INNOSETUP_EXECUTABLE=$iscc"
}

Write-Host "==> Configuring Release build in $BuildDir"
Invoke-InDevEnv ("cmake " + (($cmakeArgs | ForEach-Object { Quote-Arg $_ }) -join " "))

Write-Host "==> Building rdnx and pack-assets"
Invoke-InDevEnv ("cmake --build " + (Quote-Arg $BuildDir) + " --target rdnx pack-assets")

New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
Write-Host "==> Packaging with CPack generator $generator into $OutputDir"
Invoke-InDevEnv ("cpack --config " + (Quote-Arg (Join-Path $BuildDir "CPackConfig.cmake")) + " -G $generator -B " + (Quote-Arg $OutputDir))

Write-Host "==> Done! Package output:"
Get-ChildItem -Path $OutputDir -File | Sort-Object LastWriteTime -Descending | Select-Object -First 5 Name, Length
