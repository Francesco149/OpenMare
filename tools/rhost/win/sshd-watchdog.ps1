# sshd-watchdog: reap Win32-OpenSSH session processes that spin a CPU core after their client vanished.
# Installed on the Windows box as the SYSTEM task om-sshd-watchdog (every 10 min) by tools/rhost/win/install-sshd-watchdog.sh.
# 2026-11-17: >= 15 orphaned `sshd.exe -R` processes spun a core each for hours; new ssh handshakes timed out (kex reset)
# and rhost runs stalled for CPU. Built so it cannot disrupt a live session or a long-running job:
#   - acts only while there are MORE `-R` session processes than established connections on the sshd port
#     (each live client = one connection; the sockets are owned by the listener, so they can't be mapped per process),
#     and kills at most that surplus;
#   - a candidate must have used > 80 % of a core in each of 3 consecutive samples (>= 30 min of continuous spin);
#   - kills only the sshd processes (-R and its -z child), never the shell / job below them; logs their command lines.
$ErrorActionPreference = 'Continue'
$dir   = 'C:\om-rhost\watchdog'
$state = "$dir\sshd-state.json"
$log   = "$dir\sshd-watchdog.log"
$port  = 2222
$need  = 3
New-Item -ItemType Directory -Force -Path $dir | Out-Null
function Log($m) { "$(Get-Date -Format s) $m" | Out-File $log -Append -Encoding utf8 }

$now   = Get-Date
$procs = @(Get-CimInstance Win32_Process -Filter "Name='sshd.exe'")
$sess  = @($procs | Where-Object { $_.CommandLine -match '\s-R(\s|$)' })
$conns = @(Get-NetTCPConnection -LocalPort $port -State Established -ErrorAction SilentlyContinue).Count
$prev  = @{}
if (Test-Path $state) { try { (Get-Content $state -Raw | ConvertFrom-Json).PSObject.Properties | ForEach-Object { $prev[$_.Name] = $_.Value } } catch {} }

$cur = @{}; $cands = @()
foreach ($s in $sess) {
    $p = Get-Process -Id $s.ProcessId -ErrorAction SilentlyContinue
    if (-not $p) { continue }
    $kids = @($procs | Where-Object { $_.ParentProcessId -eq $s.ProcessId })
    $cpu  = $p.TotalProcessorTime.TotalSeconds + (($kids | ForEach-Object { (Get-Process -Id $_.ProcessId -EA SilentlyContinue).TotalProcessorTime.TotalSeconds }) | Measure-Object -Sum).Sum
    $key  = "$($s.ProcessId)@$($s.CreationDate.ToString('s'))"       # PID reuse safe
    $spin = 0
    if ($prev.ContainsKey($key)) {
        $o = $prev[$key]; $dt = ($now - [datetime]$o.t).TotalSeconds
        if ($dt -gt 60 -and ($cpu - $o.cpu) -gt 0.8 * $dt) { $spin = [int]$o.spin + 1 }
    }
    $cur[$key] = @{ t = $now.ToString('o'); cpu = $cpu; spin = $spin }
    if ($spin -ge $need) { $cands += [pscustomobject]@{ s = $s; kids = $kids; cpu = $cpu; key = $key } }
}
$cur | ConvertTo-Json | Set-Content $state -Encoding utf8

$surplus = $sess.Count - $conns
if ($cands.Count -and $surplus -gt 0) {
    foreach ($c in ($cands | Sort-Object cpu -Descending | Select-Object -First $surplus)) {
        $below = @(Get-CimInstance Win32_Process | Where-Object { $c.kids.ProcessId -contains $_.ParentProcessId } |
                   ForEach-Object { "$($_.ProcessId):$($_.CommandLine)" })
        Log "kill sshd -R $($c.s.ProcessId) (created $($c.s.CreationDate), cpu $([int]$c.cpu)s; sessions $($sess.Count) > connections $conns); below: $($below -join ' | ')"
        foreach ($k in $c.kids) { Stop-Process -Id $k.ProcessId -Force -ErrorAction SilentlyContinue }
        Stop-Process -Id $c.s.ProcessId -Force -ErrorAction SilentlyContinue
    }
} elseif ($cands.Count) {
    Log "spinning but no surplus (sessions $($sess.Count), connections $conns): left alone: $(($cands | ForEach-Object { $_.s.ProcessId }) -join ',')"
}
