param(
  [Parameter(Mandatory = $true)][string]$Repo,           # 例如 owner/clash-verge-native
  [string]$Tag = 'v0.1.0',
  [string]$Zip = '',
  [string]$NotesFile = '',
  [string]$Token = $env:GITHUB_TOKEN,
  [string]$Proxy = '',                                   # 可选：http://127.0.0.1:7897
  [switch]$Draft
)
# 仅生成、不自动执行：本机 git 传输与 github.com 直连均不通，发布须走 GitHub REST API。
# 运行前请确认：用户已明确说“发布”，且已通过 build-release.cmd + stage-release.ps1 生成 release zip。
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $Zip) { $Zip = Join-Path $root "dist\clash-verge-native-$Tag-win64.zip" }
if (-not $NotesFile) { $NotesFile = Join-Path $root "docs\RELEASE_NOTES-$Tag.md" }
if (-not (Test-Path $Zip)) { throw "zip not found: $Zip" }
if (-not (Test-Path $NotesFile)) { throw "notes not found: $NotesFile" }
if (-not $Token) { throw "GITHUB_TOKEN (or -Token) is required" }

$headers = @{
  Authorization          = "Bearer $Token"
  Accept                 = 'application/vnd.github+json'
  'X-GitHub-Api-Version' = '2022-11-28'
  'User-Agent'           = 'clash-verge-native-release'
}
$notes = [System.IO.File]::ReadAllText($NotesFile, [System.Text.Encoding]::UTF8)
$body = @{
  tag_name   = $Tag
  name       = "Clash Verge Native $Tag"
  body       = $notes
  draft      = [bool]$Draft
  prerelease = $false
} | ConvertTo-Json -Depth 4

$api = 'https://api.github.com'
$args = @{ Method = 'Post'; Uri = "$api/repos/$Repo/releases"; Headers = $headers; Body = $body; ContentType = 'application/json; charset=utf-8' }
if ($Proxy) { $args['Proxy'] = $Proxy }
Write-Host "POST $api/repos/$Repo/releases (tag=$Tag)"
$rel = Invoke-RestMethod @args
Write-Host "release id=$($rel.id) upload_url=$($rel.upload_url)"

$uploadBase = ($rel.upload_url -replace '\{\?name,label\}', '')
$assetName = [System.Uri]::EscapeDataString((Split-Path $Zip -Leaf))
 = $uploadBase + '?name=' + $assetName
$upArgs = @{ Method = 'Post'; Uri = $upUri; Headers = $headers; InFile = $Zip; ContentType = 'application/octet-stream' }
if ($Proxy) { $upArgs['Proxy'] = $Proxy }
Write-Host "uploading $(Split-Path $Zip -Leaf) ..."
$asset = Invoke-RestMethod @upArgs
Write-Host "asset uploaded: $($asset.browser_download_url)"
