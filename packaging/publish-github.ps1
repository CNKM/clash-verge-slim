param(
  [Parameter(Mandatory = $true)][string]$Repo,           # 例如 CNKM/clash-verge-slim
  [string]$Tag = 'v0.1.0',
  [string]$Zip = '',
  [string]$NotesFile = '',
  [string]$Token = $env:GITHUB_TOKEN,
  [string]$Proxy = '',                                   # 可选：http://127.0.0.1:7897
  [switch]$Draft,
  [switch]$ReplaceExisting                               # 已存在同 tag 的 Release：更新正文、删同名旧资产、上传新资产
)
# 仅生成、不自动执行：本机 git 传输与 github.com 直连均不通，发布须走 GitHub REST API。
# 运行前请确认：用户已明确说“发布”，且已通过 build-release.cmd + stage-release.ps1 生成 release zip。
# 令牌：优先 -Token / 环境变量 GITHUB_TOKEN，否则从 Windows 凭据管理器（git credential fill）读取。
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $Zip) { $Zip = Join-Path $root "dist\clash-verge-slim-$Tag-win64.zip" }
if (-not $NotesFile) { $NotesFile = Join-Path $root "docs\RELEASE_NOTES-$Tag.md" }
if (-not (Test-Path $Zip)) { throw "zip not found: $Zip" }
if (-not (Test-Path $NotesFile)) { throw "notes not found: $NotesFile" }
if (-not $Token) {
  $cred = ("protocol=https`nhost=github.com`n`n" | git credential fill 2>$null)
  $pw = ($cred | Where-Object { $_ -like 'password=*' } | Select-Object -First 1)
  if ($pw) { $Token = $pw.Substring(9) }
}
if (-not $Token) { throw "GITHUB_TOKEN (or -Token) is required" }

$headers = @{
  Authorization          = "Bearer $Token"
  Accept                 = 'application/vnd.github+json'
  'X-GitHub-Api-Version' = '2022-11-28'
  'User-Agent'           = 'clash-verge-slim-release'
}
$api = 'https://api.github.com'
function Call([string]$method, [string]$url, $bodyObj = $null) {
  $p = @{ Method = $method; Uri = $url; Headers = $headers; TimeoutSec = 600 }
  if ($Proxy) { $p['Proxy'] = $Proxy }
  if ($null -ne $bodyObj) {
    $p['Body'] = [Text.Encoding]::UTF8.GetBytes(($bodyObj | ConvertTo-Json -Depth 6))
    $p['ContentType'] = 'application/json; charset=utf-8'
  }
  return Invoke-RestMethod @p
}

$notes = [System.IO.File]::ReadAllText($NotesFile, [System.Text.Encoding]::UTF8)
$rel = $null
if ($ReplaceExisting) {
  try { $rel = Call 'Get' "$api/repos/$Repo/releases/tags/$Tag" } catch { $rel = $null }
}
if ($rel) {
  Write-Host "PATCH $api/repos/$Repo/releases/$($rel.id) (tag=$Tag)"
  $rel = Call 'Patch' "$api/repos/$Repo/releases/$($rel.id)" @{ name = "Clash Verge Slim $Tag"; body = $notes; draft = [bool]$Draft; prerelease = $false }
  $zipName = Split-Path $Zip -Leaf
  foreach ($a in @($rel.assets)) {
    if ($a.name -eq $zipName) {
      Write-Host "delete old asset id=$($a.id) name=$($a.name)"
      [void](Call 'Delete' "$api/repos/$Repo/releases/assets/$($a.id)")
    }
  }
} else {
  Write-Host "POST $api/repos/$Repo/releases (tag=$Tag)"
  $rel = Call 'Post' "$api/repos/$Repo/releases" @{ tag_name = $Tag; name = "Clash Verge Slim $Tag"; body = $notes; draft = [bool]$Draft; prerelease = $false }
}
Write-Host "release id=$($rel.id) upload_url=$($rel.upload_url)"

$uploadBase = ($rel.upload_url -replace '\{\?name,label\}', '')
$assetName = [System.Uri]::EscapeDataString((Split-Path $Zip -Leaf))
$upUri = $uploadBase + '?name=' + $assetName
$upArgs = @{ Method = 'Post'; Uri = $upUri; Headers = $headers; InFile = $Zip; ContentType = 'application/octet-stream'; TimeoutSec = 1800 }
if ($Proxy) { $upArgs['Proxy'] = $Proxy }
Write-Host "uploading $(Split-Path $Zip -Leaf) ..."
$asset = Invoke-RestMethod @upArgs
Write-Host "asset uploaded: id=$($asset.id) size=$($asset.size) $($asset.browser_download_url)"