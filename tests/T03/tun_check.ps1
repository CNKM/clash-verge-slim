param(
  [ValidateSet('precheck', 'install', 'uninstall', 'status', 'pipe', 'exitip', 'adapters', 'all')]
  [string]$Phase = 'precheck',
  [string]$Sandbox = 'F:\VAI\home\temp\clash-verge-plan\sandbox-A01'
)
# Clash Verge Native — Wave 3 TUN 真机检查脚本
# 用法：tests\T03\run_tun_check.cmd <precheck|install|status|pipe|uninstall|exitip|adapters|all>
#   precheck / status / pipe / exitip / adapters：只读，无需管理员
#   install / uninstall：需要管理员（会触发 UAC 或需在提升的 PowerShell 中运行）
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$svcExe = Join-Path $root 'build\verge-svc.exe'
$appExe = Join-Path $root 'build\ClashVergeNative.exe'
$coreExe = Join-Path $root 'build\verge-mihomo.exe'
$svcName = 'ClashVergeNativeSvc'
$pipeName = 'clash-verge-native-svc'

function Test-Admin {
  $id = [Security.Principal.WindowsIdentity]::GetCurrent()
  $p = New-Object Security.Principal.WindowsPrincipal($id)
  return $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Get-SvcState {
  $s = Get-Service -Name $svcName -ErrorAction SilentlyContinue
  if ($s) { return $s.Status.ToString() } else { return 'NotInstalled' }
}

function Invoke-SvcPipe([string]$json, [int]$timeoutMs = 3000) {
  $pipe = $null
  try {
    $pipe = New-Object System.IO.Pipes.NamedPipeClientStream('.', $pipeName, [System.IO.Pipes.PipeDirection]::InOut)
    $pipe.Connect($timeoutMs)
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($json)
    $len = [BitConverter]::GetBytes([int]$bytes.Length)
    $pipe.Write($len, 0, 4)
    $pipe.Write($bytes, 0, $bytes.Length)
    $pipe.Flush()
    $hdr = New-Object byte[] 4
    $got = 0
    while ($got -lt 4) {
      $n = $pipe.Read($hdr, $got, 4 - $got)
      if ($n -le 0) { return $null }
      $got += $n
    }
    $rlen = [BitConverter]::ToInt32($hdr, 0)
    $buf = New-Object byte[] $rlen
    $got = 0
    while ($got -lt $rlen) {
      $n = $pipe.Read($buf, $got, $rlen - $got)
      if ($n -le 0) { break }
      $got += $n
    }
    return [System.Text.Encoding]::UTF8.GetString($buf, 0, $got)
  } catch {
    return $null
  } finally {
    if ($pipe) { $pipe.Dispose() }
  }
}

function Show-ExitIp {
  foreach ($u in @('https://api.ipify.org?format=json', 'https://ifconfig.me/ip')) {
    try {
      $r = Invoke-RestMethod -Uri $u -TimeoutSec 6 -ErrorAction Stop
      if ($r -is [string]) { return $r.Trim() }
      if ($r.ip) { return $r.ip }
    } catch { }
  }
  return '(unavailable)'
}

function Show-Adaptors {
  $list = @(Get-NetAdapter -ErrorAction SilentlyContinue | Where-Object { ($_.Name + ' ' + $_.InterfaceDescription) -match 'mihomo|clash|tun|wintun|meta' })
  if ($list.Count -eq 0) { return 'none' }
  return ($list | ForEach-Object { "$($_.Name) | $($_.InterfaceDescription) | $($_.Status)" }) -join '; '
}

function Show-Precheck {
  "== TUN precheck =="
  "time            : $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
  "admin           : $(Test-Admin)"
  "files           : app=$(Test-Path $appExe) svc=$(Test-Path $svcExe) core=$(Test-Path $coreExe)"
  "service         : $(Get-SvcState)"
  $ping = Invoke-SvcPipe '{"cmd":"ping"}'
  if ($ping) { "pipe ping       : $ping" } else { "pipe ping       : (no response)" }
  $st = Invoke-SvcPipe '{"cmd":"status"}'
  if ($st) { "pipe status     : $st" } else { "pipe status     : (no response)" }
  $pe = (Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Internet Settings' -ErrorAction SilentlyContinue).ProxyEnable
  "system proxy    : ProxyEnable=$pe"
  "tun adapters    : $(Show-Adaptors)"
  "sandbox         : $(Test-Path $Sandbox) ($Sandbox)"
  foreach ($g in @('Country.mmdb', 'geoip.dat', 'geosite.dat')) {
    if (Test-Path $Sandbox) { "  geo $g : $(Test-Path (Join-Path $Sandbox $g))" }
  }
  "exit ip         : $(Show-ExitIp)"
  $procs = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^(ClashVergeNative|verge-mihomo|verge-svc)$' })
  "procs           : $($procs.Count)"
}

switch ($Phase) {
  'precheck' { Show-Precheck; exit 0 }
  'status' {
    "service=$(Get-SvcState)"
    $st = Invoke-SvcPipe '{"cmd":"status"}'
    if ($st) { "pipe status: $st" } else { "pipe status: (no response)" }
    exit 0
  }
  'pipe' {
    "ping  : $(Invoke-SvcPipe '{"cmd":"ping"}')"
    "status: $(Invoke-SvcPipe '{"cmd":"status"}')"
    exit 0
  }
  'exitip' { "exit ip: $(Show-ExitIp)"; exit 0 }
  'adapters' { "tun adapters: $(Show-Adaptors)"; exit 0 }
  'install' {
    if (-not (Test-Admin)) { "ERROR: install 需要管理员权限，请在提升的 PowerShell 中运行"; exit 1 }
    if (-not (Test-Path $svcExe)) { "ERROR: missing $svcExe"; exit 1 }
    "running: $svcExe --install"
    & $svcExe --install
    "install_exit=$LASTEXITCODE"
    Start-Sleep -Seconds 2
    "service=$(Get-SvcState)"
    "pipe ping: $(Invoke-SvcPipe '{"cmd":"ping"}')"
    exit 0
  }
  'uninstall' {
    if (-not (Test-Admin)) { "ERROR: uninstall 需要管理员权限，请在提升的 PowerShell 中运行"; exit 1 }
    if (-not (Test-Path $svcExe)) { "ERROR: missing $svcExe"; exit 1 }
    "running: $svcExe --uninstall"
    & $svcExe --uninstall
    "uninstall_exit=$LASTEXITCODE"
    Start-Sleep -Seconds 1
    "service=$(Get-SvcState)"
    exit 0
  }
  'all' {
    Show-Precheck
    "== done =="
    exit 0
  }
}
