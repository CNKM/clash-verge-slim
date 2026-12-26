param(
  [string]$Version = '',
  [switch]$SkipBuild
)
# 打包发布目录与 zip（只使用 build\release 产物；不执行 build-release.cmd 除非未加 -SkipBuild）
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root 'dist'
$rel = Join-Path $root 'build\release'

# 版本号未显式传入时取自 res\app.rc 的 FileVersion（唯一版本源），不写死
if (-not $Version) {
  $rcPath = Join-Path $root 'res\app.rc'
  $rcText = Get-Content -LiteralPath $rcPath -Raw -Encoding UTF8
  if ($rcText -notmatch 'VALUE\s+"FileVersion",\s*"([^"]+)"') { throw 'FileVersion not found in res\app.rc' }
  $Version = $Matches[1]
}

if (-not $SkipBuild) {
  Write-Host "== 运行 build-release.cmd =="
  & cmd /c "`"$(Join-Path $root 'build-release.cmd')`""
  if ($LASTEXITCODE -ne 0) { throw "build-release.cmd failed: $LASTEXITCODE" }
}

$required = @(
  (Join-Path $rel 'ClashVergeSlim.exe'),
  (Join-Path $rel 'verge-svc.exe'),
  (Join-Path $root 'build\verge-mihomo.exe'),
  (Join-Path $root 'LICENSE'),
  (Join-Path $root 'NOTICE'),
  (Join-Path $root 'README.md'),
  (Join-Path $root "docs\RELEASE_NOTES-v$Version.md"),
  (Join-Path $root "resources\geo\Country.mmdb"),
  (Join-Path $root "resources\geo\geoip.dat"),
  (Join-Path $root "resources\geo\geosite.dat"),
  (Join-Path $root "resources\geo\ASN.mmdb"),
  (Join-Path $root "data\language\zh-CN.json"),
  (Join-Path $root "data\language\en-US.json")
)
foreach ($f in $required) {
  if (-not (Test-Path $f)) { throw "missing release input: $f" }
}

$stageName = "clash-verge-slim-v$Version-win64"
$stage = Join-Path $dist $stageName
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stage | Out-Null

Copy-Item (Join-Path $rel 'ClashVergeSlim.exe') $stage
Copy-Item (Join-Path $rel 'verge-svc.exe') $stage
Copy-Item (Join-Path $root 'build\verge-mihomo.exe') $stage
Copy-Item (Join-Path $root 'LICENSE') $stage
Copy-Item (Join-Path $root 'NOTICE') $stage
Copy-Item (Join-Path $root 'README.md') $stage
Copy-Item (Join-Path $root "docs\RELEASE_NOTES-v$Version.md") (Join-Path $stage 'RELEASE_NOTES.md')
New-Item -ItemType Directory -Force -Path (Join-Path $stage 'data') | Out-Null
foreach ($g in 'Country.mmdb','geoip.dat','geosite.dat','ASN.mmdb') {
  Copy-Item (Join-Path $root "resources\geo\$g") (Join-Path $stage 'data')
}
New-Item -ItemType Directory -Force -Path (Join-Path $stage 'data\language') | Out-Null
Copy-Item (Join-Path $root "data\language\*.json") (Join-Path $stage 'data\language')

$zip = Join-Path $dist "$stageName.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -CompressionLevel Optimal

Write-Host "== staged =="
Get-ChildItem $stage | ForEach-Object {
  $h = (Get-FileHash $_.FullName -Algorithm SHA256).Hash
  "{0,-28} {1,12}  {2}" -f $_.Name, $_.Length, $h
}
$zh = (Get-FileHash $zip -Algorithm SHA256).Hash
Write-Host ("zip: {0}  {1} bytes  sha256={2}" -f $zip, (Get-Item $zip).Length, $zh)
