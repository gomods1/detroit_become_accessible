# Kill the game, deploy the current build, relaunch through Steam, wait for the window, print the mod log tail.
param([int]$Wait = 25, [switch]$NoDeploy)
Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue
Start-Sleep 3
if (-not $NoDeploy) { & "$PSScriptRoot\..\..\mod\deploy.ps1" }
Start-Process "steam://rungameid/1222140"
$t = 0; while ($t -lt 90 -and -not (Get-Process DetroitBecomeHuman -ErrorAction SilentlyContinue)) { Start-Sleep 2; $t += 2 }
Start-Sleep $Wait
Get-Content "S:\steam\steamapps\common\Detroit Become Human\dbh_access\DetroitAccess.log" | Select-Object -Skip 9
