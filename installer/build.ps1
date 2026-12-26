# Builds JupiterSetup.exe in the repository root from the Release preset.
# Run inside D:\titania\toolchain\Enter-Toolchain.ps1 after building windows-msvc-release.
param([string] $Preset = 'windows-msvc-release')

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'app.ps1')
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build\$Preset"

# Extend a build-local copy of the pinned installer, never the shared checkout.
# Earlier Jupiter framework apps share Programs\Jupiter. Keep this app in its own folder.
$ui = Get-TitaniaUiRoot $build
$setup = Join-Path $build 'jupiter-installer'
foreach ($folder in 'tools', 'installer', 'installer\licenses') {
    New-Item -ItemType Directory -Force -Path (Join-Path $setup $folder) | Out-Null
}
Copy-Item -LiteralPath (Join-Path $ui 'tools\Build-TitaniaInstaller.ps1') -Destination "$setup\tools" -Force
Copy-Item -Path "$ui\installer\licenses\*.txt" -Destination "$setup\installer\licenses" -Force
$template = Get-Content -Raw -LiteralPath "$ui\installer\Titania.iss"
$default = 'DefaultDirName={localappdata}\Programs\{#AppName}'
if (!$template.Contains($default)) { throw 'Review the default install folder in the Titania installer.' }
$template = $template.Replace($default, 'DefaultDirName={localappdata}\Programs\JupiterEdit')
$upgrade = Get-Content -Raw -LiteralPath "$PSScriptRoot\upgrade.iss"
Set-Content -LiteralPath "$setup\installer\Titania.iss" -Value "$template`n$upgrade" -Encoding utf8

& (Join-Path $setup 'tools\Build-TitaniaInstaller.ps1') @App `
    -BuildDir $build `
    -Files @('Jupiter.exe', 'jupiter-cli.exe', 'text-utils', 'WebView2Loader.dll') `
    -DeleteFolders @('text-utils') `
    -SetupIcon (Join-Path $root 'app\resources\app.ico') `
    -OutputDir $root `
    -Notices @((Join-Path $root 'LICENSE'), (Join-Path $root 'THIRD_PARTY.md'))
