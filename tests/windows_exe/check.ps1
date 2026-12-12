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

Write-Host "launches:"; Launches | ForEach-Object { Write-Host "  $_" }
if ($fail) { throw "$fail check(s) failed" }
