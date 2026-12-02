# Builds the public OTA image and (with -Publish) uploads it as a GitHub
# release. Prints the JSON to publish retained on team-tree/ota (as admin).
#
#   powershell -ExecutionPolicy Bypass -File scripts\release.ps1            # build + check only
#   powershell -ExecutionPolicy Bypass -File scripts\release.ps1 -Publish   # + GitHub release
#
# Bump FW_VERSION in include/Config.h first. The release image contains no
# broker credentials (env team-tree-release); trees read them from NVS, so
# every tree must have run a USB build >= 1.2.5 once before it gets an OTA.

param([switch]$Publish)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$pio = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\pio.exe'
if (-not (Test-Path $pio)) { $pio = 'pio' }

$config = Get-Content 'include\Config.h' -Raw
if ($config -notmatch '#define FW_VERSION "([^"]+)"') { throw 'FW_VERSION not found in include/Config.h' }
$version = $Matches[1]
$tag = "v$version"
Write-Host "== Team-Tree $version =="

if ($Publish) {
  # Windows PowerShell turns native stderr into errors; "not found" is expected.
  $ErrorActionPreference = 'Continue'
  gh release view $tag *> $null
  $exists = $LASTEXITCODE -eq 0
  $ErrorActionPreference = 'Stop'
  if ($exists) { throw "Release $tag already exists - bump FW_VERSION first." }
}

& $pio run -e team-tree-release
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }

$bin = '.pio\build\team-tree-release\firmware.bin'
$bytes = [IO.File]::ReadAllBytes((Resolve-Path $bin))

# Safety net: the image will be public, so it must not contain the broker
# password from include/secrets.h.
if (Test-Path 'include\secrets.h') {
  $secrets = Get-Content 'include\secrets.h' -Raw
  if ($secrets -match '#define MQTT_DEFAULT_PASS "([^"]+)"') {
    $needle = [Text.Encoding]::ASCII.GetString($bytes).Contains($Matches[1])
    if ($needle) { throw 'The release image contains the broker password - aborting.' }
  }
}

New-Item -ItemType Directory -Force 'dist' | Out-Null
$asset = "dist\team-tree-$version.bin"
Copy-Item $bin $asset -Force
$sha = (Get-FileHash $asset -Algorithm SHA256).Hash.ToLower()
Write-Host ("Image:  {0} ({1:N0} bytes)" -f $asset, $bytes.Length)
Write-Host "SHA256: $sha"

$repo = (gh repo view --json nameWithOwner -q .nameWithOwner)
$url = "https://github.com/$repo/releases/download/$tag/team-tree-$version.bin"

if ($Publish) {
  gh release create $tag $asset --title "Firmware $version" --notes "OTA image for the Team-Tree (no credentials included)."
  if ($LASTEXITCODE -ne 0) { throw 'gh release create failed' }
} else {
  Write-Host "(not published - run with -Publish to create the GitHub release)"
}

$payload = '{"version":"' + $version + '","url":"' + $url + '","sha256":"' + $sha + '"}'
Write-Host ''
Write-Host 'Publish this as admin, retained, QoS 1, on team-tree/ota:'
Write-Host $payload
