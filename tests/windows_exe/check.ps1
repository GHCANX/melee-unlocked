# Runs the one-file exe's stand-ins (tests/windows_exe/make_fixtures.sh) on Windows against a scratch folder:
# first run, nothing to do, a newer fork release, an older one, a folder the updater moved on, --reinstall,
# and that the player's files and the arguments survive.   pwsh tests/windows_exe/check.ps1 <fixtures folder>
param([Parameter(Mandatory)][string]$Fixtures)
$ErrorActionPreference = 'Stop'
$data = Join-Path $env:RUNNER_TEMP 'mu-home'
if (Test-Path $data) { Remove-Item -Recurse -Force $data }
$env:MELEE_UNLOCKED_HOME = $data
$fail = 0

function Run($release, [string[]]$arguments = @()) {
  $exe = Join-Path $Fixtures "MeleeUnlocked-$release-win64.exe"
  $p = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru
  $null = $p.Handle  # keeps the exit code readable
  $p.WaitForExit()   # not -Wait: that also waits for the launcher it starts
  if ($p.ExitCode -ne 0) { throw "$exe exited with $($p.ExitCode)" }
  Start-Sleep -Seconds 3    # the launcher is started, not waited for
}
function Launches { if (Test-Path "$data\launched.txt") { @(Get-Content "$data\launched.txt") } else { @() } }
function Check($what, $ok) {
  if ($ok) { Write-Host "ok   $what" } else { Write-Host "FAIL $what"; $script:fail++ }
}

Run 1.0.78 @('--play', '--foo')
Check 'first run unpacks' ((Get-Content "$data\program-file.txt") -eq 'shipped')
Check 'first run writes the stamp' ((Get-Content "$data\.fork-release") -eq '1.0.78')
Check 'empty folders are made' (Test-Path "$data\Replays" -PathType Container)
Write-Host "launched.txt: $(@(Launches) -join ' | ')"
Check 'first run starts the launcher with the arguments' (@(Launches).Count -eq 1 -and @(Launches)[-1] -like '1.0.76 args=*--play --foo*')
Check 'Start menu shortcut' (Test-Path "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Melee Unlocked.lnk")

'mine' | Set-Content "$data\port-settings.ini"
'mine' | Set-Content "$data\Replays\Game_1.slp"
'changed' | Set-Content "$data\program-file.txt"
Run 1.0.78
Check 'same release: nothing unpacked' ((Get-Content "$data\program-file.txt") -eq 'changed')
Check 'same release: launcher started' (@(Launches).Count -eq 2)

Run 1.0.79
Check 'newer fork release: unpacked' ((Get-Content "$data\program-file.txt") -eq 'shipped')
Check 'newer fork release: stamp' ((Get-Content "$data\.fork-release") -eq '1.0.79')
Check "newer fork release: the player's files stay" (((Get-Content "$data\port-settings.ini") -eq 'mine') -and ((Get-Content "$data\Replays\Game_1.slp") -eq 'mine'))

'changed' | Set-Content "$data\program-file.txt"
Run 1.0.78
Check 'older fork release: nothing unpacked' ((Get-Content "$data\program-file.txt") -eq 'changed')

Copy-Item (Join-Path $Fixtures 'launcher-1.0.77.exe') "$data\MeleeUnlockedLauncher.exe" -Force
Run 1.0.79
Check 'folder moved past it by the updater: nothing unpacked' ((Get-Content "$data\program-file.txt") -eq 'changed')
Check 'folder moved past it by the updater: its launcher started' (@(Launches)[-1] -like '1.0.77 args=*')

Run 1.0.79 @('--reinstall')
Check '--reinstall unpacks' ((Get-Content "$data\program-file.txt") -eq 'shipped')
Check '--reinstall is not passed on' (@(Launches)[-1] -notlike '*reinstall*')

# Without MELEE_UNLOCKED_HOME: %LOCALAPPDATA%\MeleeUnlocked\Game, and 1.0.78's install in MeleeUnlocked itself moves there.
$local = Join-Path $env:RUNNER_TEMP 'mu-local'
if (Test-Path $local) { Remove-Item -Recurse -Force $local }
$top = "$local\MeleeUnlocked"
$env:MELEE_UNLOCKED_HOME = $top          # where 1.0.78's exe installed
Run 1.0.78
Remove-Item "$top\launched.txt"
'mine' | Set-Content "$top\port-settings.ini"
New-Item -ItemType Directory "$top\User\Card" | Out-Null; 'save' | Set-Content "$top\User\Card\a.gci"
New-Item -ItemType Directory "$top\downloads" | Out-Null
'iso=C:\melee.iso' | Set-Content "$top\launcher.ini"   # the shared file, as the game rewrites it
Remove-Item Env:MELEE_UNLOCKED_HOME
$env:LOCALAPPDATA = $local
$data = "$top\Game"
Run 1.0.79
Check 'moved: the release is in Game' ((Get-Content "$data\.fork-release") -eq '1.0.79' -and (Test-Path "$data\MeleeUnlockedLauncher.exe"))
Check "moved: the player's files came along" ((Get-Content "$data\port-settings.ini") -eq 'mine' -and (Get-Content "$data\User\Card\a.gci") -eq 'save')
Check 'moved: the shared launcher.ini and downloads stay, Game has no launcher.ini' ((Test-Path "$top\launcher.ini") -and (Test-Path "$top\downloads") -and -not (Test-Path "$data\launcher.ini"))
Check 'moved: nothing of the release left at the top' (-not (Test-Path "$top\MeleeUnlockedLauncher.exe") -and -not (Test-Path "$top\.fork-release") -and -not (Test-Path "$top\program-file.txt"))
Check 'moved: the launcher started from Game' (@(Launches).Count -eq 1)
Run 1.0.79
Check 'Game: second run has nothing to do' (@(Launches).Count -eq 2 -and (Get-Content "$data\.fork-release") -eq '1.0.79')

# A launcher still running: the exe asks to close it and unpacks nothing meanwhile.
'changed' | Set-Content "$data\program-file.txt"
$lock = [IO.File]::Open("$data\MeleeUnlockedLauncher.exe", 'Open', 'Read', 'Read')
$p = Start-Process (Join-Path $Fixtures 'MeleeUnlocked-1.0.79-win64.exe') -ArgumentList '--reinstall' -PassThru
Start-Sleep -Seconds 5
Check 'in use: waits for it to close, nothing unpacked' (-not $p.HasExited -and (Get-Content "$data\program-file.txt") -eq 'changed')
$p | Stop-Process -Force
$lock.Close()

Write-Host "launches:"; Launches | ForEach-Object { Write-Host "  $_" }
if ($fail) { throw "$fail check(s) failed" }
