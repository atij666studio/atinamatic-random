# ==============================================================================
#  build.ps1 - AtiNAMatiC-Random (Windows, Visual Studio 2022 or newer, x64)
#   .\build.ps1                        build, install VST3 + CLAP system-wide, fill Installer\Bundle
#   .\build.ps1 -NoInstall             build + fill Installer\Bundle only
#   .\build.ps1 -NoInstall -Installer  also make Installer\Output\AtiNAMatiC-Random-<version>-Setup.exe
#   .\build.ps1 -Tests <libraryRoot>   also build + run the smoke test (needs a test library)
#  Needs Python 3 with the "markdown" package (the manual), and Edge or Chrome for its PDF.
# ==============================================================================
param(
    [switch]$NoInstall,
    [switch]$Installer,
    [string]$Tests = ""
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
Set-Location $root
$pluginName = "AtiNAMatiC-Random"
$version = (Select-String -Path "$root\CMakeLists.txt" -Pattern 'project\(AtiNAMatiCRandom VERSION ([0-9.]+)').Matches[0].Groups[1].Value
$testsFlag = if ($Tests) { "ON" } else { "OFF" }

Write-Host "`n==> Configuring $pluginName $version ..." -ForegroundColor Cyan
cmake -S . -B build -A x64 "-DRANDOM_BUILD_TESTS=$testsFlag" -Wno-dev   # newest installed Visual Studio
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }

Write-Host "`n==> Building Release ..." -ForegroundColor Cyan
cmake --build build --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw "cmake build failed" }

if ($Tests) {
    & "$root\build\Release\RandomSmokeTest.exe" $Tests
    if ($LASTEXITCODE -ne 0) { Write-Warning "RandomSmokeTest reported failures" }
}

$arts = "$root\build\AtiNAMatiCRandom_artefacts\Release"

if (-not $NoInstall) {
    Write-Host "`n==> Installing VST3 + CLAP system-wide ..." -ForegroundColor Cyan
    $dst = "${env:CommonProgramFiles}\VST3\$pluginName.vst3"
    if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
    Copy-Item -Recurse "$arts\VST3\$pluginName.vst3" $dst
    New-Item -ItemType Directory -Path "${env:CommonProgramFiles}\CLAP" -Force | Out-Null
    Copy-Item -Force "$arts\CLAP\$pluginName.clap" "${env:CommonProgramFiles}\CLAP\"
}

Write-Host "`n==> Filling Installer\Bundle ..." -ForegroundColor Cyan
$bundle = "$root\Installer\Bundle"
if (Test-Path $bundle) { Remove-Item $bundle -Recurse -Force }
New-Item -ItemType Directory -Path "$bundle\VST3", "$bundle\CLAP", "$bundle\notices" -Force | Out-Null
Copy-Item -Recurse "$arts\VST3\$pluginName.vst3" "$bundle\VST3\"
Copy-Item "$arts\CLAP\$pluginName.clap" "$bundle\CLAP\"
Copy-Item "$arts\Standalone\A-Random.exe" $bundle
Copy-Item "$root\THIRD-PARTY-NOTICES.md" "$bundle\notices\THIRD-PARTY-NOTICES.txt"
Copy-Item "$root\LICENSE" "$bundle\notices\LICENSE-GPLv3.txt"
Copy-Item "$root\ThirdParty\NAMCore\LICENSE" "$bundle\notices\NAMCore-LICENSE.txt"
Copy-Item "$root\ThirdParty\RTNeural\LICENSE" "$bundle\notices\RTNeural-LICENSE.txt"
foreach ($f in "COPYING.MPL2", "COPYING.BSD", "COPYING.APACHE", "COPYING.MINPACK", "COPYING.README") {
    Copy-Item "$root\ThirdParty\eigen\$f" "$bundle\notices\eigen-$f.txt"
}

# The user manual: HTML in the installer, PDF next to the installers (attached to every release)
& python "$root\tools\make_manual.py" "$root\docs\AtiNAMatiC-Random-Manual.md" --title "AtiNAMatiC-Random User Manual" `
    --html "$bundle\AtiNAMatiC-Random-Manual.html" --accent "#7040c0" --ink "#1d1a26" `
    $(if ($Installer) { "--pdf"; "$root\Installer\Output\$pluginName-$version-User-Manual.pdf" })
if ($LASTEXITCODE -ne 0) { throw "manual build failed (needs Python with the 'markdown' package)" }

if ($Installer) {
    $iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
    if (-not (Test-Path $iscc)) { throw "Inno Setup 6 not found" }
    & $iscc /Q "/DAppVersion=$version" "$root\Installer\AtiNAMatiC-Random.iss"
    if ($LASTEXITCODE -ne 0) { throw "ISCC failed" }
    Write-Host "    Installer\Output\$pluginName-$version-Setup.exe" -ForegroundColor Green
}
Write-Host "`n==> Done." -ForegroundColor Green
