# Kill the game, deploy the current build, relaunch (through Steam, or the exe directly with -Direct or env
# DBH_LAUNCH=direct: Steam busy on another machine), wait for the window, print the mod log tail.
param([int]$Wait = 25, [switch]$NoDeploy, [switch]$Direct)
Stop-Process -Name DetroitBecomeHuman -Force -ErrorAction SilentlyContinue
Start-Sleep 3
if (-not $NoDeploy) { & "$PSScriptRoot\..\..\mod\deploy.ps1" }
if ($Direct -or $env:DBH_LAUNCH -eq "direct") {
    $env:SteamAppId = "1222140"; $env:SteamGameId = "1222140"
    $dir = "S:\steam\steamapps\common\Detroit Become Human"
    Start-Process -FilePath "$dir\DetroitBecomeHuman.exe" -WorkingDirectory $dir
} else { Start-Process "steam://rungameid/1222140" }
$t = 0; while ($t -lt 90 -and -not (Get-Process DetroitBecomeHuman -ErrorAction SilentlyContinue)) { Start-Sleep 2; $t += 2 }
# One real click into the window while the logos play: without it the game gets no injected arrows / Enter.
$t = 0; while ($t -lt 60) { python "$PSScriptRoot\keys.py" focusclick 2>$null; if ($LASTEXITCODE -eq 0) { break }; Start-Sleep 2; $t += 2 }
Start-Sleep $Wait
Get-Content "S:\steam\steamapps\common\Detroit Become Human\dbh_access\DetroitAccess.log" | Select-Object -Skip 9
