param(
  [string]$SubPath = '',
  [switch]$Keep
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = Join-Path $root 'build\ClashVergeSlim.exe'
$sb = 'F:\VAI\home\temp\clash-verge-plan\sandbox-T01'
if (-not $SubPath) { $SubPath = 'F:\VAI\home\temp\clash-verge-plan\sandbox-sub\sub.yaml' }

$script:fails = New-Object System.Collections.Generic.List[string]
function Check([bool]$cond, [string]$name) {
  if ($cond) { Write-Host "PASS  $name" } else { Write-Host "FAIL  $name"; $script:fails.Add($name) }
}

Write-Host "== T01 端到端测试 =="
Write-Host "root=$root"
Check (Test-Path $exe) "exe exists: $exe"
Check (Test-Path $SubPath) "subscription sample exists: $SubPath"
if ($script:fails.Count -gt 0) { exit 1 }

# 1. 准备沙箱
if (Test-Path $sb) { Remove-Item $sb -Recurse -Force }
New-Item -ItemType Directory -Force -Path $sb, "$sb\profiles", "$sb\logs", "$sb\out" | Out-Null
Copy-Item (Join-Path $root 'data\language') (Join-Path $sb 'language') -Recurse -Force

$settings = @"
mixed_port: 17897
allow_lan: false
system_proxy: false
tun: false
tun_stack: system
auto_launch: false
silent_start: false
system_proxy_bypass: ""
controller_port: 19097
mode: rule
log_level: info
node_filters:
- kind: name_prefix
  value: 拉取于
- kind: server_equals
  value: 8.8.8.8
"@
$profiles = @"
current: testsuid01
items:
- uid: testsuid01
  type: remote
  name: 测试订阅
  file: testsuid01.yaml
  url: ""
  updated: 1766500000
  extra:
    upload: 590295619
    download: 20914170392
    total: 53687091200
    expire: 1805990400
"@
Set-Content -Path "$sb\settings.yaml" -Value $settings -Encoding UTF8
Set-Content -Path "$sb\profiles.yaml" -Value $profiles -Encoding UTF8
Copy-Item $SubPath "$sb\profiles\testsuid01.yaml" -Force

# 可选：拷贝本机已有的 geo 数据，避免核心首次启动去下载
$gv = Join-Path $env:APPDATA 'io.github.clash-verge-rev.clash-verge-rev'
foreach ($g in @('Country.mmdb', 'geoip.dat', 'geosite.dat', 'ASN.mmdb')) {
  $src = Join-Path $gv $g
  if (Test-Path $src) { Copy-Item $src (Join-Path $sb $g) -Force }
}

$env:CVS_APP_DIR = $sb

# 2. --uitest：三页截图（代理 / 订阅 / 设置）
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$p = Start-Process -FilePath $exe -ArgumentList '--uitest', '--out', "$sb\out" -PassThru -Wait
$uitestMs = [int]$sw.ElapsedMilliseconds
Check ($p.ExitCode -eq 0) "uitest exit=0 (actual $($p.ExitCode), ${uitestMs}ms)"
foreach ($n in 0..2) {
  $png = Join-Path "$sb\out" "uitest-$n.png"
  $ok = (Test-Path $png) -and ((Get-Item $png).Length -gt 20000)
  Check $ok "uitest-$n.png generated ($(if (Test-Path $png) { (Get-Item $png).Length } else { 0 }) bytes)"
}
Check (Test-Path "$sb\out\uitest.png") "uitest.png generated"
$ulog = Get-Content "$sb\out\uitest.log" -Raw -Encoding UTF8
Check (([regex]::Matches($ulog, 'capture=ok')).Count -eq 3) "uitest.log has 3 capture=ok"
Check ($ulog -match 'shutdown timing') "uitest shutdown timing logged"

# 3. 运行配置检查
$rtPath = Join-Path $sb 'runtime.yaml'
Check (Test-Path $rtPath) "runtime.yaml generated"
if (Test-Path $rtPath) {
  $rt = Get-Content $rtPath -Raw -Encoding UTF8
  Check ($rt -match '(?m)^mixed-port:\s*17897\s*$') "runtime mixed-port=17897"
  Check ($rt -match '(?m)^external-controller:\s*127\.0\.0\.1:19097\s*$') "runtime controller=127.0.0.1:19097"
  Check (-not ($rt -match '拉取于')) "fake node prefix 拉取于 filtered"
  Check (-not ($rt -match '8\.8\.8\.8')) "fake server 8.8.8.8 filtered"
  $m = [regex]::Match($rt, '(?ms)^proxies:\n(.*?)^proxy-groups:')
  $cnt = 0
  if ($m.Success) { $cnt = ([regex]::Matches($m.Groups[1].Value, '(?m)^\s{2}- ')).Count }
  Check ($cnt -ge 60) "runtime proxies filtered count=$cnt (>=60)"
}

# 4. --selftest
$sw.Restart()
$p2 = Start-Process -FilePath $exe -ArgumentList '--selftest', '--out', "$sb\out" -PassThru -Wait
$selfMs = [int]$sw.ElapsedMilliseconds
Check ($p2.ExitCode -eq 0) "selftest exit=0 (actual $($p2.ExitCode), ${selfMs}ms)"
$spng = Join-Path "$sb\out" 'selftest.png'
Check ((Test-Path $spng) -and ((Get-Item $spng).Length -gt 20000)) "selftest.png generated"
$slog = Get-Content "$sb\out\selftest.log" -Raw -Encoding UTF8
Check ($slog -match 'selftest capture=ok') "selftest.log capture=ok"

# 5. 清理检查：无残留进程、端口释放
Start-Sleep -Milliseconds 500
$left = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^(ClashVergeSlim|verge-mihomo|verge-svc)$' })
Check ($left.Count -eq 0) "no leftover ClashVergeSlim/verge-mihomo/verge-svc processes"
$ports = @(Get-NetTCPConnection -State Listen -ErrorAction SilentlyContinue | Where-Object { $_.LocalPort -in 17897, 19097 })
Check ($ports.Count -eq 0) "test ports 17897/19097 released"

Write-Host ""
if ($script:fails.Count -eq 0) {
  Write-Host "T01 RESULT: ALL PASS"
  exit 0
} else {
  Write-Host "T01 RESULT: FAIL ($($script:fails.Count))"
  $script:fails | ForEach-Object { Write-Host "  - $_" }
  exit 1
}
