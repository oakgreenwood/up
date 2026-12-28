# Run from the unpacked Windows VST3 distribution, as the plugin user.
$ErrorActionPreference = 'Stop'
$bundle = Join-Path $PSScriptRoot 'Street Percussion.vst3'
if (!(Test-Path -LiteralPath $bundle)) { throw "Missing plugin bundle: $bundle" }
$plugins = Join-Path $env:LOCALAPPDATA 'Programs\Common\VST3'
$factory = Join-Path $env:APPDATA 'shroomnoise\ulichpercs\Grooves\Factory'
New-Item -ItemType Directory -Force -Path $plugins, $factory | Out-Null
Copy-Item -LiteralPath $bundle -Destination $plugins -Recurse -Force
$source = Join-Path $PSScriptRoot 'Factory'
if (Test-Path -LiteralPath $source) {
    Get-ChildItem -LiteralPath $source -Filter '*.mid' -File | Copy-Item -Destination $factory -Force
}
