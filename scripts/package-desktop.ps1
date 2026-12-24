<#
.SYNOPSIS
    Builds the Dev Dialogue desktop app and packs it into a Windows installer.

.DESCRIPTION
    1. cmake --build the desktop app (Release)
    2. windeployqt the Qt runtime into dist\stage
    3. compile installer\dev-dialogue.iss -> dist\DevDialogue-Setup-<version>-x64.exe

    Requires: CMake + Ninja + Qt 6 (MSYS2 ucrt64), Inno Setup 6.
#>
[CmdletBinding()]
param(
    [string] $Configuration = 'Release',
    [string] $AppVersion = '1.0.0',
    [string] $ReleaseTag = 'latest',
    # Where the bootstrapper fetches the full installer from. Defaults to the
    # GitHub release of the main branch ('latest').
    [string] $PayloadUrl = ''
)

$ErrorActionPreference = 'Stop'

$root     = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $root 'apps\desktop\build'
$stageDir = Join-Path $root 'dist\stage'
$issFile  = Join-Path $root 'installer\dev-dialogue.iss'
$exeName  = 'DevDialogue.exe'

function Find-Tool {
    param([string] $Name, [string[]] $Candidates)
    foreach ($candidate in $Candidates) {
        if (Test-Path $candidate) { return $candidate }
    }
    $onPath = Get-Command $Name -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }
    return $null
}

# 0. Ensure WebView2 SDK is present (ignored from git via apps/desktop/third_party/).
$webview2Dir = Join-Path $root 'apps\desktop\third_party\webview2'
$webview2Header = Join-Path $webview2Dir 'build\native\include\WebView2.h'
if (-not (Test-Path $webview2Header)) {
    Write-Host '== Downloading Microsoft.Web.WebView2 NuGet package =='
    New-Item -ItemType Directory -Path $webview2Dir -Force | Out-Null
    $nupkgZip = Join-Path $env:TEMP 'Microsoft.Web.WebView2.zip'
    Invoke-WebRequest -Uri 'https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2' -OutFile $nupkgZip -UseBasicParsing
    Expand-Archive -Path $nupkgZip -DestinationPath $webview2Dir -Force
    Remove-Item $nupkgZip -Force -ErrorAction SilentlyContinue
}

# 1. Configure (or update embedded app version if build folder already exists).
$cacheFile = Join-Path $buildDir 'CMakeCache.txt'
if (-not (Test-Path $cacheFile)) {
    Write-Host '== Configuring (CMake) =='
    $cmakeArgs = @(
        '-B', $buildDir,
        '-S', (Join-Path $root 'apps\desktop'),
        "-DCMAKE_BUILD_TYPE=$Configuration",
        "-DDEVDIALOGUE_APP_VERSION=$AppVersion",
        '-DDEVDIALOGUE_PACKAGED_RELEASE=ON'
    )
    $candidates = @('C:\msys64\ucrt64')
    $gppCmd = Get-Command 'g++' -ErrorAction SilentlyContinue
    if ($gppCmd) {
        $candidates = @((Split-Path (Split-Path $gppCmd.Source -Parent) -Parent)) + $candidates
    }
    $msysPrefix = $candidates |
        Where-Object { $_ -and [System.IO.File]::Exists([System.IO.Path]::Combine($_, 'lib\cmake\Qt6\Qt6Config.cmake')) } |
        Select-Object -First 1
    if ($msysPrefix) {
        $cmakeArgs += @(
            '-G', 'Ninja',
            "-DCMAKE_PREFIX_PATH=$msysPrefix",
            "-DCMAKE_C_COMPILER=$(Join-Path $msysPrefix 'bin\gcc.exe')",
            "-DCMAKE_CXX_COMPILER=$(Join-Path $msysPrefix 'bin\g++.exe')"
        )
    }
    & cmake @cmakeArgs
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
} else {
    $cachedVersionLine = Select-String -Path $cacheFile -Pattern '^DEVDIALOGUE_APP_VERSION:[^=]+=(.*)$' | Select-Object -First 1
    $cachedVersion = if ($cachedVersionLine) { $cachedVersionLine.Matches[0].Groups[1].Value.Trim() } else { '' }
    if ($cachedVersion -ne $AppVersion) {
        & cmake "-DDEVDIALOGUE_APP_VERSION=$AppVersion" "-DDEVDIALOGUE_PACKAGED_RELEASE=ON" $buildDir
        if ($LASTEXITCODE -ne 0) { throw 'CMake version update failed.' }
    }
}

# 2. Build.
Write-Host '== Building =='
cmake --build $buildDir --config $Configuration --target DevDialogue --parallel
if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }

# 3. Locate the executable (single-config generators put it straight in build/).
$exe = Join-Path $buildDir (Join-Path $Configuration $exeName)
if (-not (Test-Path $exe)) { $exe = Join-Path $buildDir $exeName }
if (-not (Test-Path $exe)) { throw "Built executable not found in $buildDir." }

# 4. Locate windeployqt and the Qt tool directories.
$qtBin = if ($env:MSYS2_UCRT_BIN) { $env:MSYS2_UCRT_BIN } else { 'C:\msys64\ucrt64\bin' }
$vcpkgQtBin = Join-Path $buildDir 'vcpkg_installed\x64-windows\tools\Qt6\bin'
$vcpkgBin = Join-Path $buildDir 'vcpkg_installed\x64-windows\bin'
$deploy = Find-Tool 'windeployqt' @(
    (Join-Path $vcpkgQtBin 'windeployqt.exe'),
    (Join-Path $vcpkgQtBin 'windeployqt6.exe'),
    (Join-Path $qtBin 'windeployqt.exe'),
    (Join-Path $qtBin 'windeployqt-qt6.exe'),
    (Join-Path $qtBin 'windeployqt6.exe')
)
if (-not $deploy) { throw 'windeployqt not found. Install Qt 6 (MSYS2 or vcpkg) or add it to PATH.' }
$deployDir = Split-Path -Parent $deploy
$qtTools = Join-Path (Split-Path -Parent $deployDir) 'share\qt6\bin'

# windeployqt starts qmlimportscanner.
$env:PATH = "$deployDir;$vcpkgBin;$qtBin;$qtTools;$env:PATH"

# 5. Stage the runtime: the executable, the Qt runtime, the plugins and the
#    QML modules - nothing else, no build leftovers.
Write-Host '== Staging runtime =='
if (Test-Path $stageDir) { Remove-Item $stageDir -Recurse -Force }
New-Item -ItemType Directory -Path $stageDir | Out-Null
Copy-Item $exe (Join-Path $stageDir $exeName) -Force
$webview2Loader = Join-Path $root 'apps\desktop\third_party\webview2\build\native\x64\WebView2Loader.dll'
if (Test-Path $webview2Loader) {
    Copy-Item $webview2Loader (Join-Path $stageDir 'WebView2Loader.dll') -Force
}
& $deploy --qmldir (Join-Path $root 'apps\desktop\qml') --no-translations (Join-Path $stageDir $exeName)
if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed.' }

# Copy third-party runtime dependencies that windeployqt does not deploy
# (e.g. double-conversion.dll, zstd.dll, pcre2-16.dll, libpng16.dll, freetype.dll, harfbuzz.dll, zlib1.dll).
# CMake and vcpkg place these directly into the build directory and vcpkg bin directory.
Get-ChildItem -Path $buildDir -Filter '*.dll' -File | Where-Object {
    $_.Name -notmatch '(?i)gtest|gmock'
} | ForEach-Object {
    $targetFile = Join-Path $stageDir $_.Name
    if (-not (Test-Path $targetFile)) {
        Copy-Item $_.FullName $targetFile -Force
    }
}
if (Test-Path $vcpkgBin) {
    Get-ChildItem -Path $vcpkgBin -Filter '*.dll' -File | Where-Object {
        $_.Name -notmatch '(?i)gtest|gmock|designer|uitools|shadertools'
    } | ForEach-Object {
        $targetFile = Join-Path $stageDir $_.Name
        if (-not (Test-Path $targetFile)) {
            Copy-Item $_.FullName $targetFile -Force
        }
    }
}

# The QML module of the app itself has to sit next to the executable: the QML
# engine resolves "import DevDialogue.App" from the file system, not from the
# resource. The module list comes from the qmldir CMake generates in the build.
$moduleDir = Join-Path $stageDir 'DevDialogue\App'
Remove-Item (Join-Path $stageDir 'DevDialogue') -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Path $moduleDir -Force | Out-Null
Copy-Item (Join-Path $root 'apps\desktop\qml') (Join-Path $moduleDir 'qml') -Recurse -Force
Copy-Item (Join-Path $buildDir 'DevDialogue\App\qmldir') (Join-Path $moduleDir 'qmldir') -Force
Copy-Item (Join-Path $buildDir 'DevDialogue\App\DevDialogue.qmltypes') (Join-Path $moduleDir 'DevDialogue.qmltypes') -Force -ErrorAction SilentlyContinue

# windeployqt does not write this file: Qt needs it to find the plugins and
# the QML import path next to the executable.
@"
[Paths]
Prefix = .
QmlImports = qml
Plugins = .
"@ | Set-Content -Path (Join-Path $stageDir 'qt.conf') -Encoding ASCII

# windeployqt does not copy every runtime dependency of the build (ICU,
# double-conversion, zstd, pcre2, libpng, freetype, etc.). Resolve the dependency closure and fill any gaps.
$objdump = Find-Tool 'objdump' @(
    (Join-Path $qtBin 'objdump.exe'),
    'C:\msys64\mingw64\bin\objdump.exe'
)
if ($objdump) {
    $present = @{}
    $alreadyScanned = @{}
    $queue = [System.Collections.Generic.Queue[string]]::new()
    Get-ChildItem $stageDir -Recurse -File -Include *.dll, *.exe | ForEach-Object {
        $present[$_.Name] = $true
        $queue.Enqueue($_.FullName)
    }
    $candidateDirs = @($vcpkgBin, $buildDir, $qtBin)
    while ($queue.Count -gt 0) {
        $filePath = $queue.Dequeue()
        if ($alreadyScanned[$filePath]) { continue }
        $alreadyScanned[$filePath] = $true

        $imports = & $objdump -p $filePath 2>$null |
            Select-String 'DLL Name' |
            ForEach-Object { ($_.Line -replace '.*DLL Name:\s*', '').Trim() }
        foreach ($import in $imports) {
            if ($present[$import]) { continue }
            foreach ($dir in $candidateDirs) {
                $source = Join-Path $dir $import
                if (Test-Path $source) {
                    $dest = Join-Path $stageDir $import
                    Copy-Item $source $dest -Force
                    $present[$import] = $true
                    $queue.Enqueue($dest)
                    break
                }
            }
        }
    }
}

# 5b. Stage the local .NET API backend (api\DevDialogue.Api.exe + api\AvatarAssets).
$apiProj = Join-Path $root 'apps\api\DevDialogue.Api.csproj'
if (Test-Path $apiProj) {
    Write-Host '== Publishing API Backend =='
    $apiStage = Join-Path $stageDir 'api'
    dotnet publish $apiProj -c $Configuration -r win-x64 --self-contained true -o $apiStage --nologo
    if ($LASTEXITCODE -ne 0) { throw 'API publish failed.' }
}

# 6. Compile the installer.
$iscc = Find-Tool 'ISCC' @(
    (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
    'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
    'C:\Program Files\Inno Setup 6\ISCC.exe',
    'C:\ProgramData\chocolatey\bin\iscc.exe',
    (Join-Path $env:USERPROFILE 'scoop\apps\inno-setup\current\ISCC.exe'),
    (Join-Path $env:USERPROFILE 'scoop\shims\iscc.exe')
)
if (-not $iscc) {
    throw 'Inno Setup 6 (ISCC.exe) not found. Install it with: winget install JRSoftware.InnoSetup'
}

Write-Host '== Building installer =='
& $iscc "/DAppVersion=$AppVersion" $issFile
if ($LASTEXITCODE -ne 0) { throw 'Inno Setup failed.' }

# 7. Bootstrapper: a small installer that downloads the installer above.
$bootstrapIss = Join-Path $root 'installer\dev-dialogue-bootstrap.iss'
$payload = Get-ChildItem (Join-Path $root 'dist') -Filter "DevDialogue-Setup-$AppVersion-x64.exe" |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $payload) {
    $payload = Get-ChildItem (Join-Path $root 'dist') -Filter 'DevDialogue-Setup-*.exe' |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
}
if (-not $payload) { throw 'Installer was not produced.' }
$payloadHash = (Get-FileHash $payload.FullName -Algorithm SHA256).Hash.ToLower()

$stableCopy = Join-Path $root 'dist\DevDialogue-Setup-x64.exe'
Copy-Item $payload.FullName $stableCopy -Force

if (-not $PayloadUrl) {
    $remote = (& git -C $root remote get-url origin) -join ''
    $slug = ($remote -replace '^.*github\.com[:/]', '') -replace '\.git$', ''
    $PayloadUrl = "https://github.com/$slug/releases/download/$ReleaseTag/DevDialogue-Setup-x64.exe"
}

Write-Host '== Building bootstrapper =='
& $iscc "/DAppVersion=$AppVersion" "/DPayloadUrl=$PayloadUrl" "/DPayloadSha256=$payloadHash" "/DPayloadSize=$($payload.Length)" $bootstrapIss
if ($LASTEXITCODE -ne 0) { throw 'Inno Setup (bootstrapper) failed.' }

$commitSha = ((& git -C $root rev-parse --short HEAD) -join '').Trim()
$manifest = @{
    version = $AppVersion
    commit = $commitSha
    installerUrl = $PayloadUrl
    sha256 = $payloadHash
    size = $payload.Length
    publishedAt = (Get-Date).ToUniversalTime().ToString('o')
} | ConvertTo-Json -Depth 3
$manifestPath = Join-Path $root 'dist\latest.json'
Set-Content -Path $manifestPath -Value $manifest -Encoding UTF8

# 8. Report.
$bootstrap = Get-ChildItem (Join-Path $root 'dist') -Filter 'DevDialogue-Bootstrap-*.exe' |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
Write-Host ''
Write-Host ('Full installer:  {0}  ({1:N1} MB)' -f $payload.FullName, ($payload.Length / 1MB))
Write-Host ('Bootstrapper:   {0}  ({1:N1} MB)' -f $bootstrap.FullName, ($bootstrap.Length / 1MB))
Write-Host ('Payload URL:    {0}' -f $PayloadUrl)
Write-Host ('Staged runtime: {0:N1} MB' -f ((Get-ChildItem $stageDir -Recurse -File | Measure-Object Length -Sum).Sum / 1MB))
