#!/bin/sh
# Install / update the sshd watchdog on the Windows box (SYSTEM task om-sshd-watchdog, every 10 min).
# Usage: tools/rhost/win/install-sshd-watchdog.sh [ssh-host]   (default: $RHOST_WIN or win)
set -e
H=${1:-${RHOST_WIN:-win}}
D=$(dirname "$0")
ssh -o BatchMode=yes "$H" 'New-Item -ItemType Directory -Force -Path C:\om-rhost\watchdog | Out-Null'
scp -q -o BatchMode=yes "$D/sshd-watchdog.ps1" "$H:C:/om-rhost/watchdog/sshd-watchdog.ps1"
ssh -o BatchMode=yes "$H" '$a = New-ScheduledTaskAction -Execute powershell.exe -Argument "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File C:\om-rhost\watchdog\sshd-watchdog.ps1"; $t = New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(1) -RepetitionInterval (New-TimeSpan -Minutes 10); $st = New-ScheduledTaskSettingsSet -ExecutionTimeLimit (New-TimeSpan -Minutes 5) -MultipleInstances IgnoreNew; Register-ScheduledTask -TaskName om-sshd-watchdog -Action $a -Trigger $t -Settings $st -User SYSTEM -RunLevel Highest -Force | Out-Null; Unregister-ScheduledTask -TaskName om-sshd-restart -Confirm:$false -ErrorAction SilentlyContinue; "installed"'
