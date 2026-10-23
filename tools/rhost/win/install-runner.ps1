# Register + start the om-rhost interactive runner (run once, as the desktop user; safe to re-run).
# conhost.exe --headless: the runner's console never gets a window (`powershell -WindowStyle Hidden`
# is not enough when Windows Terminal is the default terminal: it opens a visible tab anyway).
$u = "$env:COMPUTERNAME\$env:USERNAME"
$a = New-ScheduledTaskAction -Execute 'conhost.exe' -Argument '--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\om-rhost\runner.ps1'
$t = New-ScheduledTaskTrigger -AtLogOn -User $u
$p = New-ScheduledTaskPrincipal -UserId $u -LogonType Interactive -RunLevel Limited
$s = New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -MultipleInstances IgnoreNew
Stop-ScheduledTask -TaskName 'om-rhost-runner' -ErrorAction SilentlyContinue
Register-ScheduledTask -TaskName 'om-rhost-runner' -Action $a -Trigger $t -Principal $p -Settings $s -Force | Out-Null
Start-ScheduledTask -TaskName 'om-rhost-runner'
Start-Sleep 2
Get-ScheduledTask -TaskName 'om-rhost-runner' | ft TaskName,State
